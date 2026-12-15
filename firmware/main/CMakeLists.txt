# Explicit native IDF dependencies; managed WebSocket version is in idf_component.yml.
idf_component_register(SRCS "main.cpp" "audio.cpp" "controls.cpp" "network.cpp"
 INCLUDE_DIRS "."
 REQUIRES esp_driver_gpio esp_driver_i2s esp_adc esp_wifi esp_event esp_netif nvs_flash esp_http_server esp_timer esp_websocket_client json mbedtls lwip)
