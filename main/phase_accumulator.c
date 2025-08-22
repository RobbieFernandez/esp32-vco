#include<stdio.h>
#include <limits.h>

#include "phase_accumulator.h"

void phase_accumulator_set_frequency(PhaseAccumulator *pa, float freq_hz, float sample_hz) {
    pa->tuning_word = freq_hz * UINT32_MAX / sample_hz;
    printf("Tuning word: %ld\n", pa->tuning_word);
}
 
int16_t phase_accumulator_next_sample(PhaseAccumulator *pa, const int16_t *wave_lut) {
    // No need for modulo here as we're using the full 32-bit range of the int 
    pa->current += pa->tuning_word;

    // Map 32-bit to 16-bit.   
    uint32_t index = pa->current / 65536;
    return wave_lut[index];
}

