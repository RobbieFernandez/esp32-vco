#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <driver/i2s_std.h>
#include <driver/i2s_common.h>

#include "pins.h"
#include "phase_accumulator.h"
#include "waves.h"

#define SAMPLE_RATE 44100 // Sample at 44.1Khz 

typedef struct AudioBufferEvent {
    uint16_t* dma_buf;
    size_t buf_size;
} AudioBufferEvent;

typedef struct AudioBufferTaskInput {
    QueueHandle_t task_queue;
} AudioBufferTaskInput;

typedef struct I2SHandlerContext {
    QueueHandle_t audio_buffer_task_queue;
} I2SHandlerContext;


void audio_buffer_task(void *vParameters) {
    printf("Start audio buffer task\n");
    AudioBufferTaskInput *input = (AudioBufferTaskInput*) vParameters;

    // Initialize the phase accumulator 
    PhaseAccumulator phase_acc;
    phase_accumulator_set_frequency(&phase_acc, 261.63, SAMPLE_RATE); // Hardcode middle C for now 

    // Wait on the queue to be informed that the task is ready
    // This will happen whenever a DMA buffer is ready to be filled
    AudioBufferEvent event;
    while (1) {
        // TODO - Read current input state to determine target freq, wave, bit depth, sample rate etc. 
        if (xQueueReceive(input->task_queue, &event, ( TickType_t ) 10) == pdPASS) {
            // Begin filling the DMA buffer.
            // TODO: Check these assumptions:
            //      - We are just writing raw samples and don't need to consider the actual i2s format 
            //      - The event.size property refers to the number of samples of the configured bit width
            size_t num_samples = event.buf_size / 2; // 1 16-bit sample for every 2 bytes
            uint16_t *dma_buf = event.dma_buf;
            for (int i=0; i<num_samples; i++) {
                // TODO - Apply bit-depth and sample-rate reduction first.
                dma_buf[i] = phase_accumulator_next_sample(&phase_acc, SINE_WAVE);
            }
        } else {
            printf("Error receiving from queue\n");
        }
    }
}


bool i2s_sent_handler(i2s_chan_handle_t handle, i2s_event_data_t *event, void *user_ctx) {
    I2SHandlerContext *context = (I2SHandlerContext*)user_ctx;

    // Send event on queue for the audio buffer task to process.
    AudioBufferEvent task_event = {
        .dma_buf=(uint16_t*)event->dma_buf,
        .buf_size=event->size
    };
    BaseType_t higher_pri_task_woken;
    xQueueSendToBackFromISR(context->audio_buffer_task_queue, &task_event, &higher_pri_task_woken);
    return higher_pri_task_woken == pdTRUE;
}

void app_main(void) {
    printf("Starting\n");
    // Create queue for communication between ISR and buffer task 
    QueueHandle_t buffer_event_queue = xQueueCreate(10 /* TODO - Consider this value */, sizeof(AudioBufferEvent));
    if (buffer_event_queue == NULL) {
        printf("Failed creating audio buffer event queue\n");
        return;
    }

    // Start up task to handle filling the audio buffer 
    AudioBufferTaskInput task_input = {.task_queue=buffer_event_queue};
    TaskHandle_t audio_buffer_task_handle;
    if (xTaskCreate(audio_buffer_task, "AUDIO_BUFFER", 10*configMINIMAL_STACK_SIZE, &task_input, 1, &audio_buffer_task_handle) != pdPASS) {
        printf("Failed creating audio buffer task\n");
        return;
    }

    // Setup the I2S peripheral 
    printf("Configuring I2S\n");
    i2s_chan_handle_t tx_handle;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    if (i2s_new_channel(&chan_cfg, &tx_handle, NULL) != ESP_OK) {
        printf("Error creating i2s channel\n");
        return;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO), // TODO - Use stereo mode to have 2 different wave shape outputs 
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
    printf("Register I2S callback\n");
    I2SHandlerContext handler_ctx = {.audio_buffer_task_queue=buffer_event_queue};
    i2s_event_callbacks_t cb = {.on_sent=i2s_sent_handler};
    if (i2s_channel_register_event_callback(tx_handle, &cb, &handler_ctx) != ESP_OK) {
        printf("Failed to register callback\n");
        return;
    };

    // Start I2S
    printf("Enable I2S\n");
    i2s_channel_init_std_mode(tx_handle, &std_cfg);
    i2s_channel_enable(tx_handle);

    // Loop while it runs :) 
    printf("Entering loop...\n");
    while (1) {
        vTaskDelay(500 / portTICK_PERIOD_MS);
    }
}
