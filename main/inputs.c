#include <stdint.h>
#include <assert.h>
#include <driver/i2c_master.h>
#include <driver/gpio.h>
#include <esp_log.h>

#include "inputs.h"
#include "pins.h"
#include "events.h"

#define ADC_ADDR 0b1001000

#define REG_CONV 0 // Conversion register. Contains conversion data as 16-bit int
#define REG_CONF 1 // Config register. Contains bit flags for configurating device
#define REG_LO 2   // Low threshold register
#define REG_HI 3  // High threshold register 

#define TX_TIMEOUT_MS 20

#define ADC_MAX_VOLTAGE (6.144)

#define LOG_TAG "input"

// Global input state that the task will update 
static SemaphoreHandle_t input_mutex = NULL;
static InputState input_state;
static InputProcessorParameters task_params;

void ring_buffer_push(RingBuffer *ring_buf, int16_t data) {
    ring_buf->data[ring_buf->current_index] = data;
    ring_buf->current_index = (ring_buf->current_index + 1) % RING_BUFFER_SIZE;
}

void write_to_register(i2c_master_dev_handle_t device_handle, uint8_t reg, uint8_t msb, uint8_t lsb) {
    uint8_t msg_buf[3] = {reg, msb, lsb};
    ESP_ERROR_CHECK(i2c_master_transmit(device_handle, msg_buf, 3, TX_TIMEOUT_MS));
}

uint16_t read_from_register(i2c_master_dev_handle_t device_handle, uint8_t reg) {
    uint8_t send = reg;
    uint8_t recv[2] = {0};

    ESP_ERROR_CHECK(i2c_master_transmit_receive(device_handle, &send, 1, recv, 2, TX_TIMEOUT_MS));

    // Combine bytes 
    return (uint16_t)recv[0] << 8 | recv[1];
}

void configure_adc(i2c_master_dev_handle_t device_handle) {
    ESP_LOGI(LOG_TAG, "Configure ADC\n");
    // Set high threshold negative and low threshold positive to enable ready pin 
    write_to_register(device_handle, REG_HI, -1, 0);
    write_to_register(device_handle, REG_LO, 0, 0);

    // Struct holding the ADC config 
    AdcConfig adc_conf = {
        .cfg={
            .multiplexer=ADC_MUX_A0_TO_GND,
            .pga=ADC_PGA_FULL,
            .mode=ADC_MODE_CONTINUOUS,
            .data_rate=ADC_DATA_RATE_860,
            .comparator_polarity=ADC_COMPARATOR_ALERT_ACTIVE_HIGH,
            .comparator_queue=ADC_COMPARATOR_QUEUE_1,
        }
    };

    // Ensure union is correctly sized 
    static_assert(sizeof(AdcConfig) == 2);

    // Setup config
    write_to_register(device_handle, REG_CONF, adc_conf.bytes[0], adc_conf.bytes[1]);
}

int16_t read_adc_sample(i2c_master_dev_handle_t device_handle) {
    return (int16_t)read_from_register(device_handle, REG_CONV);
}

esp_err_t init_input_processor_params(InputProcessorParameters *params_out) {
    // Get I2C bus 
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port=1, // Auto choose available port 
        .clk_source=I2C_CLK_SRC_DEFAULT,
        .sda_io_num=I2C_PIN_SDA,
        .scl_io_num=I2C_PIN_SCL,
        .glitch_ignore_cnt=7, // Given as standard value in SDK docs
    };

    i2c_master_bus_handle_t bus_handle;
    esp_err_t bus_status = i2c_new_master_bus(&bus_cfg, &bus_handle);
    if (bus_status != ESP_OK) {
        return bus_status;
    }

    // Get I2C device 
    i2c_device_config_t dev_cfg = { 
        .dev_addr_length=I2C_ADDR_BIT_LEN_7,
        .device_address=ADC_ADDR,
        .scl_speed_hz=400000, // 400 KHz 
    };

    i2c_master_dev_handle_t dev_handle;
    esp_err_t add_dev_status = i2c_master_bus_add_device(bus_handle, &dev_cfg, &dev_handle);
    if (add_dev_status != ESP_OK) {
        i2c_del_master_bus(bus_handle);
        return add_dev_status;
    }

    // Populate output 
    params_out->bus_handle = bus_handle;
    params_out->device_handle = dev_handle;

    return ESP_OK; 
}

void conversion_ready_isr(void *args) {
    TaskHandle_t input_task = (TaskHandle_t) args;
    BaseType_t higher_pri_task_woken;
    vTaskNotifyGiveFromISR(input_task, &higher_pri_task_woken);
    portYIELD_FROM_ISR(higher_pri_task_woken);
}

void input_processing_task(void *parameters) {
    ESP_LOGI(LOG_TAG, "Begin input processing\n");
    InputProcessorParameters *input = (InputProcessorParameters*)parameters;

    // Set up GPIO alert pin 
    ESP_ERROR_CHECK(gpio_input_enable(ADC_READY));
    ESP_ERROR_CHECK(gpio_set_pull_mode(ADC_READY, GPIO_PULLDOWN_ONLY));
    ESP_ERROR_CHECK(gpio_set_intr_type(ADC_READY, GPIO_INTR_POSEDGE));

    // Install ISR service for per-pin interrupt 
    ESP_ERROR_CHECK(gpio_install_isr_service(0));

    // Configure interrupt for ready pin going high 
    TaskHandle_t cur_task =  xTaskGetCurrentTaskHandle();
    ESP_ERROR_CHECK(gpio_isr_handler_add(ADC_READY, conversion_ready_isr, cur_task));

    RingBuffer ring_buf = {
        .current_index=0,
    };
    
    // TODO - Multiplex all parameters 

    while (true) {
        // Block until ISR notifies conversion is ready 
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // Read conversion from peripheral
        int16_t sample = read_adc_sample(input->device_handle);

        ring_buffer_push(&ring_buf, sample);
        
        uint32_t smooth = 0;
        for (int i=0; i<RING_BUFFER_SIZE; i++) {
            smooth += ring_buf.data[i];
        }
        smooth = smooth / RING_BUFFER_SIZE;

        // Convert to Voltage
        float normalized = (float)smooth / INT16_MAX;
        float voltage = normalized * ADC_MAX_VOLTAGE - (ADC_MAX_VOLTAGE / 2); 

        // Print for debugging for now 
        ESP_LOGD(LOG_TAG, "Read sample: %f V\n", voltage);

        // Get the mutex to update global variable 
        if (xSemaphoreTake(input_mutex, portMAX_DELAY) == pdTRUE) {
            input_state.frequency_cv = voltage;
            xSemaphoreGive(input_mutex);
        } else {
            ESP_LOGE(LOG_TAG, "failed to take global input mutex while updating parameters\n");
        }
    }
}

void input_processor_start() {
    input_mutex = xSemaphoreCreateMutex();

    if (input_mutex == NULL) {
        ESP_LOGE(LOG_TAG, "error creating input mutex");
    }

    // Configure I2C peripheral
    ESP_ERROR_CHECK(init_input_processor_params(&task_params));

    // Probe for device presence 
    ESP_ERROR_CHECK(i2c_master_probe(task_params.bus_handle, ADC_ADDR, 5000));

    // Send config to ADC device 
    configure_adc(task_params.device_handle);

    // Launch task  
    xTaskCreate(input_processing_task, "INPUT_PROCESSOR", 10*configMINIMAL_STACK_SIZE, &task_params, 1, NULL);
}

esp_err_t get_input_state(InputState *out) {
    if (xSemaphoreTake(input_mutex, portMAX_DELAY) == pdTRUE) {
        memcpy(out, &input_state, sizeof(InputState));
        xSemaphoreGive(input_mutex);
        return true;
    }
    
    ESP_LOGE(LOG_TAG, "failed to take global input mutex while reading parameters");
    return false;
}