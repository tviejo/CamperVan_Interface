idf_component_register(SRCS "control_engine.c" "blink_example_main.c" "wifi_control.c" "mcp23017.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_i2c esp_driver_gpio esp_wifi esp_event esp_netif esp_http_server nvs_flash)