#pragma once

#include "drivers/led_strip_driver.hpp"
#include "esp_err.h"
#include "freertos/idf_additions.h"
#include "portmacro.h"
#include "soc/gpio_num.h"
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>

namespace lighting {

constexpr size_t kMAX_FRAME_LEDS{300};
enum class Mode : uint8_t { Static = 0, Stream = 1 };

struct LightingState {
    bool on{true};
    uint8_t brightness{255};
    Mode mode{Mode::Static};
    drivers::RGB static_color{0, 0, 0};
};

class LightingManager {
public:
    using ChangeCallback = std::function<void()>;

    LightingManager(gpio_num_t data_pin, size_t led_count, LightingState initial = {});

    LightingManager(const LightingManager&) = delete;
    LightingManager& operator=(const LightingManager&) = delete;

    void add_change_listener(ChangeCallback callback);
    esp_err_t start();
    // Overwrites the initial state. Must be called before start().
    void restore(const LightingState& state);

    void set_power(bool on);
    void set_brightness(uint8_t brightness);
    void set_mode(Mode mode);
    void set_static_color(drivers::RGB color);
    void submit_frame(std::span<const uint8_t> rgb);

    void set_notice(drivers::RGB color);
    void clear_notice();

    LightingState state() const;

private:
    enum class Source : uint8_t { Static, Stream };

    struct Request {
        enum class Type : uint8_t { SetPower, SetBrightness, SetMode, SetStaticColor, SetNotice, ClearNotice };
        Type type;
        uint8_t value;
        drivers::RGB color;
    };

    struct FrameItem {
        uint16_t led_count;
        std::array<uint8_t, kMAX_FRAME_LEDS * 3> rgb;
    };

    static void task_entry(void* arg);
    void run();
    bool apply(const Request& request);
    void render();
    void publish();
    void send(const Request& request);
    void notify();

    drivers::LedStrip strip_;

    Source source_{Source::Static};
    LightingState state_;
    FrameItem frame_;
    bool has_frame_{false};
    bool signal_{true};
    TickType_t last_frame_tick_{0};
    int32_t fade_{0};

    std::vector<ChangeCallback> listeners_;
    bool notice_active_{false};
    drivers::RGB notice_color_{0, 0, 0};

    mutable std::mutex published_mutex_;
    LightingState published_;

    QueueHandle_t requests_{nullptr};
    QueueHandle_t frames_{nullptr};
    TaskHandle_t task_{nullptr};
};

} // namespace lighting