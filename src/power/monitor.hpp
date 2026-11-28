#pragma once

#include "drivers/ina219.hpp"
#include "esp_err.h"
#include "freertos/idf_additions.h"
#include "portmacro.h"
#include "soc/gpio_num.h"
#include <mutex>
namespace power {

struct PowerSample {
    bool valid{false}; // false -> bad reading, sensor not working
    float volts{0};
    float milliamps{0};
    float watts{0};
};

class PowerMonitor {
public:
    PowerMonitor(gpio_num_t sda, gpio_num_t scl, float shunt_ohms);

    PowerMonitor(const PowerMonitor&) = delete;
    PowerMonitor& operator=(const PowerMonitor&) = delete;

    esp_err_t start();

    PowerSample latest() const;

private:
    static void task_entry(void* arg);
    void run();

    drivers::Ina219 ina_;
    mutable std::mutex mutex_;
    PowerSample sample_;
    TickType_t sample_tick_{0};
    TaskHandle_t task_{nullptr};
};

} // namespace power