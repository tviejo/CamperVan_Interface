#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

typedef enum {
    MCP_INPUT = 1,
    MCP_OUTPUT = 0,
} mcp_pin_mode_t;

typedef enum {
    MCP_PORT_A = 0,
    MCP_PORT_B = 1,
} mcp_port_t;

typedef struct {
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;

    uint8_t iodira;
    uint8_t iodirb;
    uint8_t gppua;
    uint8_t gppub;
    uint8_t olata;
    uint8_t olatb;
} mcp23017_t;

typedef struct {
    i2c_port_num_t i2c_port;
    int sda_gpio;
    int scl_gpio;
    uint32_t i2c_freq_hz;
    uint8_t address_7bit;
    bool enable_internal_pullup;
} mcp23017_config_t;

esp_err_t mcp23017_init(mcp23017_t *mcp, const mcp23017_config_t *config);
esp_err_t mcp23017_pin_mode(mcp23017_t *mcp, mcp_port_t port, int pin, mcp_pin_mode_t mode);
esp_err_t mcp23017_pullup(mcp23017_t *mcp, mcp_port_t port, int pin, int enable);
esp_err_t mcp23017_digital_write(mcp23017_t *mcp, mcp_port_t port, int pin, int level);
esp_err_t mcp23017_digital_read(mcp23017_t *mcp, mcp_port_t port, int pin, int *level_out);