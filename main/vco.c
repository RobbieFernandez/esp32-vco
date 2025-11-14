#include <stdio.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <driver/i2s_std.h>
#include <driver/i2s_common.h>
#include <esp_log.h>

#include "pins.h"
#include "audio.h"
#include "waves.h"
#include "inputs.h"
#include "events.h"

#define SAMPLE_RATE 44100 // Sample at 44.1Khz 
#define QUEUE_SIZE 10 
#define MIDDLE_C 261.63

#define LOG_TAG "vco"

typedef struct {
    QueueHandle_t event_queue;
} I2SHandlerContext;

bool i2s_sent_handler(i2s_chan_handle_t handle, i2s_event_data_t *event, void *user_ctx) {
    I2SHandlerContext *context = (I2SHandlerContext*)user_ctx;

    // Send event on queue for the audio buffer task to process.
    Event buf_ready_ev = {
        .tag=EV_AUDIO_BUF_READY,
        .audio_buf_ready={
            .buf_size=event->size,
            .dma_buf=(int16_t*)event->dma_buf,
        }
    };
    BaseType_t higher_pri_task_woken;
    xQueueSendToBackFromISR(context->event_queue, &buf_ready_ev, &higher_pri_task_woken);
    return higher_pri_task_woken == pdTRUE;
}

void app_main(void) {
    ESP_LOGI(LOG_TAG, "Starting\n");
    // Create queue for tasks to pass events back  
    QueueHandle_t event_queue = xQueueCreate(QUEUE_SIZE, sizeof(Event));
    if (event_queue == NULL) {
        ESP_LOGE(LOG_TAG, "Failed creating audio buffer event queue\n");
        return;
    }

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
    I2SHandlerContext handler_ctx = {.event_queue=event_queue};
    i2s_event_callbacks_t cb = {.on_sent=i2s_sent_handler};
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(tx_handle, &cb, &handler_ctx));

    // Start I2S
    ESP_LOGI(LOG_TAG, "Enable I2S\n");
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_handle, &std_cfg));

    // Start input processing task
    InputProcessor input_processor;
    start_input_processing(event_queue, &input_processor);

    // Begin event processing 
    // Initialize the phase accumulator 
    ESP_LOGI(LOG_TAG, "Begin event processing\n");

    AudioController audio_controller;
    size_t dma_buffer_size = chan_cfg.dma_frame_num * std_cfg.slot_cfg.slot_mode * std_cfg.slot_cfg.slot_bit_width / 8;
    ESP_ERROR_CHECK(audio_controller_init(&audio_controller, dma_buffer_size, SAMPLE_RATE));

    Event event;
    while (1) {
        // TODO - Read current input state to determine target freq, wave, bit depth, sample rate etc. 
        if (xQueueReceive(event_queue, &event, ( TickType_t ) 10) == pdPASS) {
            switch (event.tag) {
                case EV_AUDIO_BUF_READY:
                    audio_controller_update_dma(&audio_controller, event.audio_buf_ready.dma_buf, event.audio_buf_ready.buf_size);
                    break;
            }
        } else {
            ESP_LOGE(LOG_TAG, "Error receiving from queue\n");
        }
    }
}
