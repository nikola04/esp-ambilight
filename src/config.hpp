#pragma once

#include "soc/gpio_num.h"
#include <cstddef>

namespace config {

constexpr gpio_num_t kLED_DATA_PIN{GPIO_NUM_4};
constexpr std::size_t kLED_COUNT{75};

constexpr gpio_num_t kINA_SDA_PIN{GPIO_NUM_5};
constexpr gpio_num_t kINA_SCL_PIN{GPIO_NUM_6};
constexpr float kINA_SHUNT_OHMS{0.1f};

} // namespace config