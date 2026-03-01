#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "mcp23017.h"

// MCP23017 (BANK=0)
#define REG_IODIRA    0x00
#define REG_IODIRB    0x01
#define REG_GPPUA     0x0C
#define REG_GPPUB     0x0D
#define REG_GPIOA     0x12
#define REG_GPIOB     0x13
#define REG_OLATA     0x14
#define REG_OLATB     0x15

static inline uint8_t bit_u8(int pin)
{
    return (uint8_t)(1u << pin);
}

static esp_err_t mcp_get_port_registers(mcp_port_t port,
                                        uint8_t **iodir_cache,
                                        uint8_t **gppu_cache,
                                        uint8_t **olat_cache,
                                        uint8_t *reg_iodir,
                                        uint8_t *reg_gppu,
                                        uint8_t *reg_gpio,
                                        uint8_t *reg_olat,
                                        mcp23017_t *mcp)
{
    if (mcp == NULL || iodir_cache == NULL || gppu_cache == NULL || olat_cache == NULL ||
        reg_iodir == NULL || reg_gppu == NULL || reg_gpio == NULL || reg_olat == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (port == MCP_PORT_A) {
        *iodir_cache = &mcp->iodira;
        *gppu_cache = &mcp->gppua;
        *olat_cache = &mcp->olata;
        *reg_iodir = REG_IODIRA;
        *reg_gppu = REG_GPPUA;
        *reg_gpio = REG_GPIOA;
        *reg_olat = REG_OLATA;
        return ESP_OK;
    }

    if (port == MCP_PORT_B) {
        *iodir_cache = &mcp->iodirb;
        *gppu_cache = &mcp->gppub;
        *olat_cache = &mcp->olatb;
        *reg_iodir = REG_IODIRB;
        *reg_gppu = REG_GPPUB;
        *reg_gpio = REG_GPIOB;
        *reg_olat = REG_OLATB;
        return ESP_OK;
    }

    return ESP_ERR_INVALID_ARG;
}

static esp_err_t mcp_write_reg(mcp23017_t *mcp, uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(mcp->dev, buf, 2, pdMS_TO_TICKS(200));
}

static esp_err_t mcp_read_reg(mcp23017_t *mcp, uint8_t reg, uint8_t *val)
{
    return i2c_master_transmit_receive(mcp->dev, &reg, 1, val, 1, pdMS_TO_TICKS(200));
}

esp_err_t mcp23017_init(mcp23017_t *mcp, const mcp23017_config_t *config)
{
    if (mcp == NULL || config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = config->i2c_port,
        .sda_io_num = config->sda_gpio,
        .scl_io_num = config->scl_gpio,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = config->enable_internal_pullup,
    };

    esp_err_t err = i2c_new_master_bus(&bus_cfg, &mcp->bus);
    if (err != ESP_OK) {
        return err;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = config->address_7bit,
        .scl_speed_hz = config->i2c_freq_hz,
    };

    err = i2c_master_bus_add_device(mcp->bus, &dev_cfg, &mcp->dev);
    if (err != ESP_OK) {
        return err;
    }

    err = mcp_read_reg(mcp, REG_IODIRA, &mcp->iodira);
    if (err != ESP_OK) {
        return err;
    }

    err = mcp_read_reg(mcp, REG_GPPUA, &mcp->gppua);
    if (err != ESP_OK) {
        return err;
    }

    err = mcp_read_reg(mcp, REG_IODIRB, &mcp->iodirb);
    if (err != ESP_OK) {
        return err;
    }

    err = mcp_read_reg(mcp, REG_GPPUB, &mcp->gppub);
    if (err != ESP_OK) {
        return err;
    }

    err = mcp_read_reg(mcp, REG_OLATA, &mcp->olata);
    if (err != ESP_OK) {
        return err;
    }

    err = mcp_read_reg(mcp, REG_OLATB, &mcp->olatb);
    if (err != ESP_OK) {
        return err;
    }

    return ESP_OK;
}

esp_err_t mcp23017_pin_mode(mcp23017_t *mcp, mcp_port_t port, int pin, mcp_pin_mode_t mode)
{
    uint8_t *iodir_cache = NULL;
    uint8_t *gppu_cache = NULL;
    uint8_t *olat_cache = NULL;
    uint8_t reg_iodir = 0;
    uint8_t reg_gppu = 0;
    uint8_t reg_gpio = 0;
    uint8_t reg_olat = 0;
    esp_err_t err = mcp_get_port_registers(port,
                                           &iodir_cache,
                                           &gppu_cache,
                                           &olat_cache,
                                           &reg_iodir,
                                           &reg_gppu,
                                           &reg_gpio,
                                           &reg_olat,
                                           mcp);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t mask = bit_u8(pin);

    if (mode == MCP_INPUT) {
        *iodir_cache |= mask;
    } else {
        *iodir_cache &= (uint8_t)~mask;
    }

    return mcp_write_reg(mcp, reg_iodir, *iodir_cache);
}

esp_err_t mcp23017_pullup(mcp23017_t *mcp, mcp_port_t port, int pin, int enable)
{
    uint8_t *iodir_cache = NULL;
    uint8_t *gppu_cache = NULL;
    uint8_t *olat_cache = NULL;
    uint8_t reg_iodir = 0;
    uint8_t reg_gppu = 0;
    uint8_t reg_gpio = 0;
    uint8_t reg_olat = 0;
    esp_err_t err = mcp_get_port_registers(port,
                                           &iodir_cache,
                                           &gppu_cache,
                                           &olat_cache,
                                           &reg_iodir,
                                           &reg_gppu,
                                           &reg_gpio,
                                           &reg_olat,
                                           mcp);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t mask = bit_u8(pin);

    if (enable) {
        *gppu_cache |= mask;
    } else {
        *gppu_cache &= (uint8_t)~mask;
    }

    return mcp_write_reg(mcp, reg_gppu, *gppu_cache);
}

esp_err_t mcp23017_digital_write(mcp23017_t *mcp, mcp_port_t port, int pin, int level)
{
    uint8_t *iodir_cache = NULL;
    uint8_t *gppu_cache = NULL;
    uint8_t *olat_cache = NULL;
    uint8_t reg_iodir = 0;
    uint8_t reg_gppu = 0;
    uint8_t reg_gpio = 0;
    uint8_t reg_olat = 0;
    esp_err_t err = mcp_get_port_registers(port,
                                           &iodir_cache,
                                           &gppu_cache,
                                           &olat_cache,
                                           &reg_iodir,
                                           &reg_gppu,
                                           &reg_gpio,
                                           &reg_olat,
                                           mcp);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t mask = bit_u8(pin);

    if (level) {
        *olat_cache |= mask;
    } else {
        *olat_cache &= (uint8_t)~mask;
    }

    return mcp_write_reg(mcp, reg_olat, *olat_cache);
}

esp_err_t mcp23017_digital_read(mcp23017_t *mcp, mcp_port_t port, int pin, int *level_out)
{
    uint8_t *iodir_cache = NULL;
    uint8_t *gppu_cache = NULL;
    uint8_t *olat_cache = NULL;
    uint8_t reg_iodir = 0;
    uint8_t reg_gppu = 0;
    uint8_t reg_gpio = 0;
    uint8_t reg_olat = 0;
    esp_err_t err = mcp_get_port_registers(port,
                                           &iodir_cache,
                                           &gppu_cache,
                                           &olat_cache,
                                           &reg_iodir,
                                           &reg_gppu,
                                           &reg_gpio,
                                           &reg_olat,
                                           mcp);
    if (err != ESP_OK) {
        return err;
    }

    if (level_out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t gpio = 0;
    err = mcp_read_reg(mcp, reg_gpio, &gpio);
    if (err != ESP_OK) {
        return err;
    }

    *level_out = (gpio & bit_u8(pin)) ? 1 : 0;
    return ESP_OK;
}
