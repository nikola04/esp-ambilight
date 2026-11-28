#include "led_strip_driver.hpp"
#include "esp_err.h"
#include "led_strip.h"
#include "led_strip_rmt.h"
#include "led_strip_types.h"
#include "soc/gpio_num.h"
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "esp_log.h"

namespace drivers {

namespace {
constexpr std::string_view kTAG{"led_strip"};
constexpr uint32_t kRMT_RESOLUTION_HZ{10 * 1000 * 1000}; // 10MHz

inline uint8_t scale(uint8_t value, uint8_t brightness) {
    return static_cast<uint8_t>((static_cast<uint16_t>(value) * brightness) / 255);
}
} // namespace

LedStrip::LedStrip(gpio_num_t data_pin, size_t led_count) : pin_(data_pin), count_(led_count) {};

LedStrip::~LedStrip() {
    if (handle_)
        led_strip_del(handle_);
}

esp_err_t LedStrip::init() {
    led_strip_config_t strip_config{};
    strip_config.strip_gpio_num = pin_;
    strip_config.max_leds = count_;
    strip_config.led_model = LED_MODEL_WS2812; // same as 2815
    strip_config.color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_RGB;
    strip_config.flags.invert_out = false;

    led_strip_spi_config_t spi_config = {};
    spi_config.clk_src = SPI_CLK_SRC_DEFAULT;
    spi_config.spi_bus = SPI2_HOST;
    spi_config.flags.with_dma = true;

    if (esp_err_t err{led_strip_new_spi_device(&strip_config, &spi_config, &handle_)}; err != ESP_OK) {
        ESP_LOGE(kTAG.data(), "RMT init failed: %s", esp_err_to_name(err));
        return err;
    }

    return clear();
}

esp_err_t LedStrip::clear() {
    frame_.assign(count_, RGB{0, 0, 0});
    return led_strip_clear(handle_);
}

esp_err_t LedStrip::show() {
    for (size_t i{0}; i < count_; ++i) {
        const RGB& c{frame_[i]};
        led_strip_set_pixel(handle_, i, scale(c.r, brightness_), scale(c.g, brightness_), scale(c.b, brightness_));
    }
    return led_strip_refresh(handle_);
}

void LedStrip::set_pixel(size_t index, RGB color) {
    if (index < frame_.size())
        frame_[index] = color;
}

void LedStrip::set_brightness(uint8_t brightness) {
    brightness_ = brightness;
}

void LedStrip::fill(RGB color) {
    frame_.assign(count_, color);
}

} // namespace drivers