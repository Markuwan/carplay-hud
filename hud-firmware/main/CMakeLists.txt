idf_component_register(SRCS "main.c" "ancs_client.c" "hud_link.c" "console.c" "dongle_link.c" "recorder.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES hudcore bt nvs_flash esp_timer esp_driver_uart
                                     esp_wifi esp_netif esp_event esp_partition)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wextra -Werror)
