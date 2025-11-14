#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include <stddef.h>
#include <esp_err.h>

#include "inputs.h"

typedef struct PhaseAccumulator {
    uint32_t current;
    uint32_t tuning_word;
} PhaseAccumulator;

void phase_accumulator_set_frequency(PhaseAccumulator *pa, float freq_hz, float sample_hz);
int16_t phase_accumulator_next_sample(PhaseAccumulator *pa, const int16_t *wave_lut);

typedef struct AudioController {
    int16_t* buffer;
    size_t buffer_size;
    float sample_rate;
    PhaseAccumulator pa;
} AudioController;

esp_err_t audio_controller_init(AudioController *out, size_t buffer_size, float sample_rate);
void audio_controller_destroy(AudioController *a);
void audio_controller_update_dma(AudioController *a, int16_t* dma_buf, size_t buf_size);

#endif 