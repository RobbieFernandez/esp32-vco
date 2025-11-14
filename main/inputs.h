#ifndef INPUTS_H
#define INPUTS_H

#include <driver/i2c_master.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// How many samples to hold in the ring buffer for multisampling each input 
#define RING_BUFFER_SIZE 16 


// Sets the ADC into continuous mode 
#define ADC_MODE_CONTINUOUS (0) 

// Compare analog input 0 to ground
#define ADC_MUX_A0_TO_GND (0b100)

// Use full 6.11v range of input 
#define ADC_PGA_FULL (0)

// Read data at 560 samples / sec
#define ADC_DATA_RATE_860 (0b111)

// Set alert pin to active high 
#define ADC_COMPARATOR_ALERT_ACTIVE_HIGH (1)

// Trigger alert pin after a single sample 
#define ADC_COMPARATOR_QUEUE_1 (0)

// ADC Config register value 
typedef struct __attribute__((packed)) {
    int operational_status : 1;  // Unused for this module 
    int multiplexer : 3;  // Selects the mode of the input multiplexer
    int pga: 3; // Selects the setting for the programmable gain amplifier
    int mode : 1; // Selects either continuous or single-shot mode 
    int data_rate : 3; // Selects data rate of readings 
    int comparator_mode : 1;  // Unused for this module 
    int comparator_polarity : 1; // Selects if the ready pin is active high or low
    int comparator_latch : 1; // Unused for this module 
    int comparator_queue : 2; // Selects how many conversions are performed before asserting the ready pin 
} AdcConfig;

// Responsible for reading the module's inputs 
typedef struct InputProcessor {
    // Handle for the i2c bus for communicating with the ADC
    i2c_master_bus_handle_t bus_handle;
    // Handle to the i2d device for communicating with the ADC 
    i2c_master_dev_handle_t device_handle;
} InputProcessor;

// Circular buffer containing multisampled ADC inputs 
typedef struct RingBuffer {
    // Hold all samples 
    int16_t data[RING_BUFFER_SIZE];
    // Index where the next sample will be stored in the data array 
    size_t current_index;
} RingBuffer;


#define PARAMETER_COUNT 2
typedef enum Parameter {
    PARAM_FREQ_CV,
    PARAM_FREQ_OFFSET,
    // Make sure PARAMETER_COUNT is kept up to date when adding/removing variants for this enum
} Parameter;

// Holds the values of each of the module's inputs 
typedef struct {
    // The current voltage of the V/Oct CV input 
    float frequency_cv;
    // The current voltage of the frequency offset knob 
    float frequency_offset;
} InputState;

// Initialises the input processor and required peripherals 
esp_err_t init_input_processor(InputProcessor *out);

// Begins the input processor task 
void start_input_processing(QueueHandle_t event_queue, InputProcessor *input_processor);

// Writes current input state to pointer's data 
esp_err_t get_input_state(InputState *out);

#endif