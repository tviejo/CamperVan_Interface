#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool button_pressed;
    bool web_toggle_request;
} control_inputs_t;

typedef struct {
    bool led_on;
    bool mcp_ready;
} control_outputs_t;

#define CONTROL_INPUT_FIELD_BUTTON_PRESSED      (1u << 0)
#define CONTROL_INPUT_FIELD_WEB_TOGGLE_REQUEST  (1u << 1)

#define CONTROL_OUTPUT_FIELD_LED_ON             (1u << 0)
#define CONTROL_OUTPUT_FIELD_MCP_READY          (1u << 1)