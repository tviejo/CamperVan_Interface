#pragma once

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "app_state.h"
#include "mcp23017.h"

typedef struct {
    control_inputs_t inputs;
    control_outputs_t outputs;
    SemaphoreHandle_t inputs_mutex;
    SemaphoreHandle_t outputs_mutex;
} control_shared_state_t;

esp_err_t control_engine_start(void);
esp_err_t control_engine_write_inputs(const control_inputs_t *inputs, uint32_t field_mask);
esp_err_t control_engine_read_inputs(control_inputs_t *inputs_out);
esp_err_t control_engine_write_outputs(const control_outputs_t *outputs, uint32_t field_mask);
esp_err_t control_engine_read_outputs(control_outputs_t *outputs_out);

esp_err_t control_engine_pin_mode(mcp_port_t port, uint8_t pin, mcp_pin_mode_t mode);
esp_err_t control_engine_pullup(mcp_port_t port, uint8_t pin, int enable);
esp_err_t control_engine_digital_read(mcp_port_t port, uint8_t pin, int *value_out);
esp_err_t control_engine_digital_write(mcp_port_t port, uint8_t pin, int value);

const control_shared_state_t *control_engine_state(void);