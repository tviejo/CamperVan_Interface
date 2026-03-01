#include "control_engine.h"

#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#define I2C_PORT      I2C_NUM_0
#define SDA_GPIO      8
#define SCL_GPIO      9
#define I2C_FREQ_HZ   100000

#define MCP_ADDR      0x27

static const char *TAG = "control_engine";

typedef struct {
    control_shared_state_t shared;
    SemaphoreHandle_t io_mutex;
    mcp23017_t mcp;
    bool started;
} control_engine_ctx_t;

static control_engine_ctx_t s_ctx = {0};

static void apply_input_patch(control_inputs_t *dst, const control_inputs_t *src, uint32_t mask)
{
    if ((mask & CONTROL_INPUT_FIELD_BUTTON_PRESSED) != 0u) {
        dst->button_pressed = src->button_pressed;
    }
    if ((mask & CONTROL_INPUT_FIELD_WEB_TOGGLE_REQUEST) != 0u) {
        dst->web_toggle_request = src->web_toggle_request;
    }
}

static void apply_output_patch(control_outputs_t *dst, const control_outputs_t *src, uint32_t mask)
{
    if ((mask & CONTROL_OUTPUT_FIELD_LED_ON) != 0u) {
        dst->led_on = src->led_on;
    }
    if ((mask & CONTROL_OUTPUT_FIELD_MCP_READY) != 0u) {
        dst->mcp_ready = src->mcp_ready;
    }
}

esp_err_t control_engine_write_inputs(const control_inputs_t *inputs, uint32_t field_mask)
{
    if (!s_ctx.started || inputs == NULL || field_mask == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_ctx.shared.inputs_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    apply_input_patch(&s_ctx.shared.inputs, inputs, field_mask);
    xSemaphoreGive(s_ctx.shared.inputs_mutex);
    return ESP_OK;
}

esp_err_t control_engine_read_inputs(control_inputs_t *inputs_out)
{
    if (!s_ctx.started || inputs_out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_ctx.shared.inputs_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    *inputs_out = s_ctx.shared.inputs;
    xSemaphoreGive(s_ctx.shared.inputs_mutex);
    return ESP_OK;
}

esp_err_t control_engine_write_outputs(const control_outputs_t *outputs, uint32_t field_mask)
{
    if (!s_ctx.started || outputs == NULL || field_mask == 0u) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_ctx.shared.outputs_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    apply_output_patch(&s_ctx.shared.outputs, outputs, field_mask);
    xSemaphoreGive(s_ctx.shared.outputs_mutex);
    return ESP_OK;
}

esp_err_t control_engine_read_outputs(control_outputs_t *outputs_out)
{
    if (!s_ctx.started || outputs_out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_ctx.shared.outputs_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    *outputs_out = s_ctx.shared.outputs;
    xSemaphoreGive(s_ctx.shared.outputs_mutex);
    return ESP_OK;
}

esp_err_t control_engine_start(void)
{
    if (s_ctx.started) {
        return ESP_OK;
    }

    s_ctx.shared.inputs_mutex = xSemaphoreCreateMutex();
    s_ctx.shared.outputs_mutex = xSemaphoreCreateMutex();
    s_ctx.io_mutex = xSemaphoreCreateMutex();
    if (s_ctx.shared.inputs_mutex == NULL || s_ctx.shared.outputs_mutex == NULL || s_ctx.io_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_ctx.shared.inputs.button_pressed = false;
    s_ctx.shared.inputs.web_toggle_request = false;
    s_ctx.shared.outputs.led_on = false;
    s_ctx.shared.outputs.mcp_ready = false;

    s_ctx.started = true;

    mcp23017_config_t mcp_config = {
        .i2c_port = I2C_PORT,
        .sda_gpio = SDA_GPIO,
        .scl_gpio = SCL_GPIO,
        .i2c_freq_hz = I2C_FREQ_HZ,
        .address_7bit = MCP_ADDR,
        .enable_internal_pullup = false,
    };

    esp_err_t err = ESP_OK;
    if (xSemaphoreTake(s_ctx.io_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        err = mcp23017_init(&s_ctx.mcp, &mcp_config);
        xSemaphoreGive(s_ctx.io_mutex);
    } else {
        err = ESP_ERR_TIMEOUT;
    }

    control_outputs_t init_outputs = {.mcp_ready = (err == ESP_OK), .led_on = false};
    control_engine_write_outputs(&init_outputs, CONTROL_OUTPUT_FIELD_MCP_READY | CONTROL_OUTPUT_FIELD_LED_ON);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "MCP23017 init failed: %s (state layer remains available)", esp_err_to_name(err));
    }

    ESP_LOGI(TAG, "Control engine started");
    return ESP_OK;
}

esp_err_t control_engine_pin_mode(mcp_port_t port, uint8_t pin, mcp_pin_mode_t mode)
{
    if (!s_ctx.started) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_ctx.io_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = mcp23017_pin_mode(&s_ctx.mcp, port, pin, mode);
    xSemaphoreGive(s_ctx.io_mutex);
    return err;
}

esp_err_t control_engine_pullup(mcp_port_t port, uint8_t pin, int enable)
{
    if (!s_ctx.started) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_ctx.io_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = mcp23017_pullup(&s_ctx.mcp, port, pin, enable);
    xSemaphoreGive(s_ctx.io_mutex);
    return err;
}

esp_err_t control_engine_digital_read(mcp_port_t port, uint8_t pin, int *value_out)
{
    if (!s_ctx.started || value_out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_ctx.io_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = mcp23017_digital_read(&s_ctx.mcp, port, pin, value_out);
    xSemaphoreGive(s_ctx.io_mutex);
    return err;
}

esp_err_t control_engine_digital_write(mcp_port_t port, uint8_t pin, int value)
{
    if (!s_ctx.started) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_ctx.io_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = mcp23017_digital_write(&s_ctx.mcp, port, pin, value);
    xSemaphoreGive(s_ctx.io_mutex);
    return err;
}

const control_shared_state_t *control_engine_state(void)
{
    return &s_ctx.shared;
}
