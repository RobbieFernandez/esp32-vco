#include "audio.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "waves.h"
#include "inputs.h"

#define MIDDLE_C 261.63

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

void audio_controller_fill_next_buffer(AudioController *a) {
    InputState inputs;
    get_input_state(&inputs);

    // Generate next block of samples.
    float pitch_cv = inputs.frequency_cv + inputs.frequency_offset;
    float freq = map_voltage_to_freq(pitch_cv);
    phase_accumulator_set_frequency(&a->pa, freq, a->sample_rate);

    size_t num_samples = a->buffer_size / 2;
    for (int i=0; i<num_samples; i++) {
        // TODO - Apply bit-depth and sample-rate reduction first (based on input)
        a->buffer[i] = phase_accumulator_next_sample(&a->pa, SINE_WAVE);
    }
}

esp_err_t audio_controller_init(AudioController *out, size_t buffer_size, float sample_rate) {
    int16_t *buf = malloc(buffer_size); 
    if (buf == NULL) {
        return ESP_FAIL;
    }

    out->buffer = buf;
    out->buffer_size = buffer_size;
    out->sample_rate = sample_rate;

    audio_controller_fill_next_buffer(out);
    return ESP_OK;
};

void audio_controller_destroy(AudioController *buf) {
    free(buf->buffer);
}

void audio_controller_update_dma(AudioController *a, int16_t* dma_buf, size_t buf_size) {
    // num_samples should always be equal to the DMA buffer size 
    // If it isn't then something is misconfigured. 
    assert(buf_size == a->buffer_size); 

    // Memcpy current sample data to DMA buffer.
    memcpy(dma_buf, a->buffer, a->buffer_size);

    // Fill next buffer in preparation for next DMA transfer
    audio_controller_fill_next_buffer(a);
}