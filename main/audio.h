#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include <stddef.h>
#include <esp_err.h>

#include "inputs.h"

// Holds state for sampling from wave data at specified frequency 
typedef struct PhaseAccumulator {
    uint32_t current;
    uint32_t tuning_word;
} PhaseAccumulator;

// Set the desired frequency of the output wave 
void phase_accumulator_set_frequency(PhaseAccumulator *pa, float freq_hz, float sample_hz);

// Returns the next sample of the wave data 
int16_t phase_accumulator_next_sample(PhaseAccumulator *pa, const int16_t *wave_lut);

// Indicates the audio dma buffer is ready to be filled 
typedef struct {
    int16_t* dma_buf;
    size_t buf_size;
} AudioBufferReadyEvent;

// Context passed to I2S on_sent interrupt handler 
typedef struct {
    QueueHandle_t event_queue;
} I2SHandlerContext;

// Parameters for audio processor task 
typedef struct {
    size_t buffer_size;
    PhaseAccumulator pa;
    QueueHandle_t dma_queue;
} AudioProcessorParameters;

// Start the audio processor task 
void audio_processor_start();

#endif 