#pragma once

#include "esp_err.h"
#include <cstdint>
#include <string_view>
namespace network {

esp_err_t wifi_start(std::string_view ssid, std::string_view password, std::string_view hostname);
bool wifi_wait_connected(uint32_t timeout_ms);
esp_err_t start_discovery(std::string_view hostname, uint16_t udp_port);
int wifi_last_disconnect_reason();

int8_t wifi_rssi();

} // namespace network