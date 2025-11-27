#include "audio.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <driver/i2s_std.h>
#include <driver/i2s_common.h>
#include <esp_log.h>

#include "waves.h"
#include "inputs.h"
#include "pins.h"

#define MIDDLE_C 261.63
#define SAMPLE_RATE 44100 // Sample at 44.1Khz 
#define QUEUE_SIZE 10 

#define LOG_TAG "audio"

static AudioProcessorParameters task_params;
static I2SHandlerContext i2s_ctx;

bool i2s_sent_handler(i2s_chan_handle_t handle, i2s_event_data_t *event, void *user_ctx) {
    I2SHandlerContext *context = (I2SHandlerContext*)user_ctx;

    // Send event on queue for the audio buffer task to process.
    AudioBufferReadyEvent ev = {
        .buf_size=event->size,
        .dma_buf=(int16_t*)event->dma_buf,
    };

    BaseType_t higher_pri_task_woken;
    xQueueSendToBackFromISR(context->event_queue, &ev, &higher_pri_task_woken);
    return higher_pri_task_woken == pdTRUE;
}

float map_voltage_to_freq(float voltage) {
    float multiplier = powf(2, voltage);
    return MIDDLE_C * multiplier;
}

void phase_accumulator_set_frequency(PhaseAccumulator *pa, float freq_hz, float sample_hz) {
    pa->tuning_word = freq_hz * (UINT32_MAX / sample_hz);
}
 
int16_t phase_accumulator_next_sample(PhaseAccumulator *pa, const int16_t *wave_lut) {
    // No need for modulo here as we're using the full 32-bit range of the int 
    pa->current += pa->tuning_word;

    // Map 32-bit to 16-bit.   
    float converted = ((float)pa->current / UINT32_MAX) * UINT16_MAX;
    float floor = floorf(converted);
    float ceil = ceilf(converted);
    float delta = converted - floor;

    int16_t prev = wave_lut[(uint16_t)floor];
    int16_t next = wave_lut[(uint16_t)ceil];

    // Lerp the value and convert to int 
    float interpolated = prev + ((next - prev) * delta);
    return (int16_t)interpolated;
}

void fill_next_buffer(PhaseAccumulator *pa, int16_t *buffer, size_t buffer_size) {
    InputState inputs;
    get_input_state(&inputs);

    // Generate next block of samples.
    float pitch_cv = inputs.frequency_cv + inputs.frequency_offset;
    float freq = map_voltage_to_freq(pitch_cv);
    phase_accumulator_set_frequency(pa, freq, SAMPLE_RATE);

    size_t num_samples = buffer_size / 2;
    for (int i=0; i<num_samples; i++) {
        // TODO - Apply bit-depth and sample-rate reduction first (based on input)
        buffer[i] = phase_accumulator_next_sample(pa, SINE_WAVE);
    }
}


size_t i2s_start(QueueHandle_t dma_ready_queue) {
    // Setup the I2S peripheral 
    ESP_LOGI(LOG_TAG, "Configuring I2S\n");
    i2s_chan_handle_t tx_handle;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_handle, NULL));

    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO), // TODO - Use stereo mode to have 2 different wave shape outputs 
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED, 
            .bclk = I2S_PIN_BCLK,
            .ws   = I2S_PIN_WS,
            .dout = I2S_PIN_DOUT,
            .din  = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    // Setup I2S callback 
    ESP_LOGI(LOG_TAG, "Register I2S callback\n");
    i2s_ctx.event_queue=dma_ready_queue;
    i2s_event_callbacks_t cb = {.on_sent=i2s_sent_handler};
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(tx_handle, &cb, &i2s_ctx));

    // Start I2S
    ESP_LOGI(LOG_TAG, "Enable I2S\n");
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_handle, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx_handle));

    // Return buffer size 
    return chan_cfg.dma_frame_num * std_cfg.slot_cfg.slot_mode * std_cfg.slot_cfg.data_bit_width / 8;
}

void audio_processor_task(void *params) {
    ESP_LOGI(LOG_TAG, "Begin audio processing");
    AudioProcessorParameters *input = (AudioProcessorParameters *)params;

    // Buffer for next samples to send 
    int16_t *sample_buffer = pvPortMalloc(input->buffer_size);

    while (true) {
        // Generate next buffer
        fill_next_buffer(&input->pa, sample_buffer, input->buffer_size);

        // Wait for next DMA buffer to be ready.
        bool buf_filled = false;
        AudioBufferReadyEvent event;
        while (!buf_filled) {
            if (xQueueReceive(input->dma_queue, &event, ( TickType_t ) 10) == pdTRUE) {
                // Sample buffer should always match DMA buffer size. 
                // Otherwise something is misconfigured. 
                assert(event.buf_size == input->buffer_size);
                memcpy(event.dma_buf, sample_buffer, input->buffer_size);
                buf_filled = true;
                ESP_LOGI(LOG_TAG, "DMA transfer completed");
            }
        }
    }
}

void audio_processor_start() {
    // Create queue for ISR to communicate back to task once the next DMA buffer is ready to be filled. 
    QueueHandle_t dma_ready_queue = xQueueCreate(QUEUE_SIZE, sizeof(AudioBufferReadyEvent));
    if (dma_ready_queue == NULL) {
        ESP_LOGE(LOG_TAG, "Failed creating audio buffer event queue");
        return;
    }

    // Set up task params 
    task_params.dma_queue=dma_ready_queue;

    // Init I2S and calculate buffer size 
    task_params.buffer_size = i2s_start(dma_ready_queue);

    // Start task 
    xTaskCreate(audio_processor_task, "AUDIO_PROCESSOR", 10*configMINIMAL_STACK_SIZE, &task_params, 1, NULL);
}