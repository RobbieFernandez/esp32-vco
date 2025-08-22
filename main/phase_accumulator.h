#ifndef PHASE_ACCUMULATOR_H
#define PHASE_ACCUMULATOR_H

#include <stdint.h>

typedef struct PhaseAccumulator {
    uint32_t current;
    uint32_t tuning_word;
} PhaseAccumulator;

void phase_accumulator_set_frequency(PhaseAccumulator *pa, float freq_hz, float sample_hz);
int16_t phase_accumulator_next_sample(PhaseAccumulator *pa, const int16_t *wave_lut);

#endif