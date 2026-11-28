#pragma once

#include "driver/i2c_types.h"
#include "esp_err.h"
#include "soc/gpio_num.h"
#include <cstdint>

namespace drivers {

struct PowerReading {
    float volts;
    float milliamps;
    float watts;
};

class Ina219 {
public:
    Ina219(gpio_num_t sda, gpio_num_t scl, float shunt_ohms, uint8_t address = 0x40);
    ~Ina219();

    Ina219(const Ina219&) = delete;
    Ina219& operator=(const Ina219&) = delete;

    esp_err_t init();
    esp_err_t read(PowerReading& out);

private:
    esp_err_t write_reg(uint8_t reg, uint16_t value);
    esp_err_t read_reg(uint8_t reg, uint16_t& value);

    gpio_num_t sda_;
    gpio_num_t scl_;
    float shunt_ohms_;
    uint8_t address_;
    i2c_master_bus_handle_t bus_{nullptr};
    i2c_master_dev_handle_t dev_{nullptr};
};

} // namespace drivers