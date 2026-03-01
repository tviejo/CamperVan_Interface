#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "wifi_control.h"
#include "control_engine.h"

#define MCP_LED_PIN   0
#define MCP_BTN_PIN   2

static const char *TAG = "main";

static esp_err_t state_inputs_write(const control_inputs_t *inputs, uint32_t field_mask)
{
    return control_engine_write_inputs(inputs, field_mask);
}

static esp_err_t state_outputs_read(control_outputs_t *outputs)
{
    return control_engine_read_outputs(outputs);
}

void app_main(void)
{
    wifi_control_config_t wifi_cfg = {
        .ssid = "ESP32-CONTROL",
        .password = "12345678",
        .channel = 1,
        .max_connection = 4,
        .write_inputs = state_inputs_write,
        .read_outputs = state_outputs_read,
    };

    ESP_ERROR_CHECK(control_engine_start());

    control_outputs_t outputs_init = {0};
    ESP_ERROR_CHECK(control_engine_read_outputs(&outputs_init));
    if (outputs_init.mcp_ready) {
        ESP_ERROR_CHECK(control_engine_pin_mode(MCP_PORT_A, MCP_LED_PIN, MCP_OUTPUT));
        ESP_ERROR_CHECK(control_engine_pin_mode(MCP_PORT_A, MCP_BTN_PIN, MCP_INPUT));
        ESP_ERROR_CHECK(control_engine_pullup(MCP_PORT_A, MCP_BTN_PIN, 1));
        ESP_ERROR_CHECK(control_engine_digital_write(MCP_PORT_A, MCP_LED_PIN, 0));
    }

    ESP_ERROR_CHECK(wifi_control_start(&wifi_cfg));

    int last_button_pressed = 0;
    int last_led_written = 0;

    while (1) {
        control_inputs_t inputs = {0};
        control_outputs_t outputs = {0};

        if (control_engine_read_outputs(&outputs) != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        if (outputs.mcp_ready) {
            int button_level = 1;
            esp_err_t read_err = control_engine_digital_read(MCP_PORT_A, MCP_BTN_PIN, &button_level);
            if (read_err == ESP_OK) {
                int pressed = (button_level == 0);
                control_inputs_t patch = {.button_pressed = (pressed != 0)};
                (void)control_engine_write_inputs(&patch, CONTROL_INPUT_FIELD_BUTTON_PRESSED);

                if (pressed && !last_button_pressed) {
                    control_inputs_t event_patch = {.web_toggle_request = true};
                    (void)control_engine_write_inputs(&event_patch, CONTROL_INPUT_FIELD_WEB_TOGGLE_REQUEST);
                }
                last_button_pressed = pressed;
            } else {
                ESP_LOGW(TAG, "Button read warning: %s", esp_err_to_name(read_err));
            }
        }

        if (control_engine_read_inputs(&inputs) == ESP_OK && inputs.web_toggle_request) {
            control_outputs_t out_patch = {.led_on = !outputs.led_on};
            (void)control_engine_write_outputs(&out_patch, CONTROL_OUTPUT_FIELD_LED_ON);

            control_inputs_t clear_patch = +web_toggle_request = false};
            (void)control_engine_write_inputs(&clear_patch, CONTROL_INPUT_FIELD_WEB_TOGGLE_REQUEST);
        }

        if (control_engine_read_outputs(&outputs) == ESP_OK && outputs.mcp_ready && ((int)outputs.led_on != last_led_written)) {
            esp_err_t write_err = control_engine_digital_write(MCP_PORT_A, MCP_LED_PIN, outputs.led_on ? 1 : 0);
            if (write_err != ESP_OK) {
                ESP_LOGW(TAG, "Actuator write warning: %s", esp_err_to_name(write_err));
            } else {
                last_led_written = outputs.led_on ? 1 : 0;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(40));
    }
}
