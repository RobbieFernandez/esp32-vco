#include <stdio.h>
#include <limits.h>
#include <math.h>

#include "phase_accumulator.h"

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

