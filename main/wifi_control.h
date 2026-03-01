#pragma once

#include "esp_err.h"
#include "app_state.h"

typedef esp_err_t (*wifi_control_write_inputs_cb_t)(const control_inputs_t *inputs, uint32_t field_mask);
typedef esp_err_t (*wifi_control_read_outputs_cb_t)(control_outputs_t *outputs);

typedef struct {
    const char *ssid;
    const char *password;
    uint8_t channel;
    uint8_t max_connection;
    wifi_control_write_inputs_cb_t write_inputs;
    wifi_control_read_outputs_cb_t read_outputs;
} wifi_control_config_t;

esp_err_t wifi_control_start(const wifi_control_config_t *config);