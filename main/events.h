#ifndef EVENTS_H
#define EVENTS_H

#include <stdlib.h>
#include <stdint.h>

#include "inputs.h"

// Indicates the audio dma buffer is ready to be filled 
typedef struct {
    int16_t* dma_buf;
    size_t num_samples;
} AudioBufferReadyEvent;

// ParameterReadEvent contains value of an input parameter that was just read 
typedef struct {
    Parameter param;
    float voltage;
} ParameterReadEvent;

// EventType is a tag indicating the type of event contained 
typedef enum {
    EV_AUDIO_BUF_READY,
    EV_PARAM_READ,
} EventType;

// Tagged union of all event types 
typedef struct {
    EventType tag;
    union {
        AudioBufferReadyEvent audio_buf_ready;
        ParameterReadEvent param_read;
        
    };
} Event;

#endif 