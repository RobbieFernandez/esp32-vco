#include <esp_log.h>

#include "audio.h"
#include "inputs.h"

#define LOG_TAG "vco"

void app_main(void) {
    ESP_LOGI(LOG_TAG, "Starting\n");

    input_processor_start();
    audio_processor_start();
}
