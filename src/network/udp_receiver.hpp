#pragma once

#include "drivers/led_strip_driver.hpp"
#include "esp_err.h"
#include <cstdint>

namespace network {

esp_err_t udp_receiver_start(drivers::LedStrip& strip, uint16_t port);

}