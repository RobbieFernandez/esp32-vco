#ifndef INPUTS_H
#define INPUTS_H

#include <driver/i2c_master.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#define RING_BUFFER_SIZE 256 

typedef struct InputProcessor {
    i2c_master_bus_handle_t bus_handle;
    i2c_master_dev_handle_t device_handle;
} InputProcessor;

typedef struct RingBuffer {
    int16_t data[RING_BUFFER_SIZE];
    size_t current_index;
} RingBuffer;

#define PARAMETER_COUNT 2 
typedef enum Parameter {
    PARAM_FREQ_CV,
    PARAM_FREQ_OFFSET,
    // Make sure PARAMETER_COUNT is kept up to date when adding/removing variants for this enum
} Parameter;

typedef struct {
    float frequency_cv;
    float frequency_offset;
} InputState;

esp_err_t init_input_processor(InputProcessor *out);

void start_input_processing(QueueHandle_t event_queue, InputProcessor *input_processor);

void apply_parameter(InputState  *state, Parameter param, float value);

#endif