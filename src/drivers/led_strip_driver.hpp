#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "esp_err.h"
#include "led_strip_types.h"

namespace drivers {

struct RGB {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

class LedStrip {
public:
    LedStrip(gpio_num_t data_pin, size_t led_count);
    ~LedStrip();

    LedStrip(const LedStrip&) = delete;
    LedStrip& operator=(const LedStrip&) = delete;

    esp_err_t init();
    esp_err_t clear();
    esp_err_t show();

    void set_pixel(size_t index, RGB color);
    void fill(RGB color);
    void set_brightness(uint8_t brightness);

    size_t count() const {
        return count_;
    };

private:
    gpio_num_t pin_;
    size_t count_;
    uint8_t brightness_{255};
    led_strip_handle_t handle_{nullptr};
    std::vector<RGB> frame_;
};

} // namespace drivers