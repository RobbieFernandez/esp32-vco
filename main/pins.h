#include "sdkconfig.h"

// Pins for I2S DAC 
#define I2S_PIN_BCLK GPIO_NUM_2 // Pin for I2S bit clock signal 
#define I2S_PIN_WS   GPIO_NUM_3 // Pin for I2S word select signal
#define I2S_PIN_DOUT GPIO_NUM_4 // Pin for I2S data out signal  

// Pins for I2C ADC
#define I2C_PIN_SCL GPIO_NUM_7
#define I2C_PIN_SDA GPIO_NUM_8
#define ADC_READY GPIO_NUM_9