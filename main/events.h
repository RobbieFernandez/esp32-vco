#ifndef EVENTS_H
#define EVENTS_H

#include <stdlib.h>
#include <stdint.h>

#include "inputs.h"

// Indicates the audio dma buffer is ready to be filled 
typedef struct {
    int16_t* dma_buf;
    size_t buf_size;
} AudioBufferReadyEvent;


// EventType is a tag indicating the type of event contained 
typedef enum {
    EV_AUDIO_BUF_READY,
} EventType;

// Tagged union of all event types 
typedef struct {
    EventType tag;
    union {
        AudioBufferReadyEvent audio_buf_ready;        
    };
} Event;

#endif 