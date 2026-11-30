#include "lighting/lighting_manager.hpp"
#include "esp_log.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include "portmacro.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace lighting {

namespace {

constexpr std::string_view kTAG{"lighting"};
constexpr int32_t kFADE_MAX{255};
constexpr uint32_t kFADE_MS{300};
constexpr size_t kNOTICE_LEDS{3};
constexpr int32_t kNOTICE_MIN_BRIGHTNESS{32};
constexpr uint32_t kSIGNAL_TIMEOUT_MS{2000};
constexpr uint32_t kIDLE_WAKE_MS{20};
constexpr size_t kREQUEST_QUEUE_LENGTH{8};
constexpr uint32_t kTASK_STACK{4096};
constexpr UBaseType_t kTASK_PRIORITY{5};

} // namespace

LightingManager::LightingManager(gpio_num_t data_pin, size_t led_count, LightingState initial)
    : strip_(data_pin, led_count), state_(initial), published_(initial) {};

void LightingManager::add_change_listener(ChangeCallback callback) {
    listeners_.push_back(std::move(callback));
}

esp_err_t LightingManager::start() {
    if (esp_err_t err = strip_.init(); err != ESP_OK) {
        return err;
    }

    requests_ = xQueueCreate(kREQUEST_QUEUE_LENGTH, sizeof(Request));
    frames_ = xQueueCreate(1, sizeof(FrameItem));
    if (requests_ == nullptr || frames_ == nullptr)
        return ESP_ERR_NO_MEM;

    if (xTaskCreate(task_entry, "lighting", kTASK_STACK, this, kTASK_PRIORITY, &task_) != pdPASS)
        return ESP_ERR_NO_MEM;

    return ESP_OK;
}

void LightingManager::restore(const LightingState& state) {
    state_ = state;
    published_ = state;
}

void LightingManager::set_power(bool on) {
    send({Request::Type::SetPower, static_cast<uint8_t>(on ? 1 : 0), {}});
}
void LightingManager::set_brightness(uint8_t brightness) {
    send({Request::Type::SetBrightness, brightness, {}});
}
void LightingManager::set_mode(Mode mode) {
    send({Request::Type::SetMode, static_cast<uint8_t>(mode), {}});
}
void LightingManager::set_static_color(drivers::RGB color) {
    send({Request::Type::SetStaticColor, 0, color});
}
void LightingManager::set_notice(drivers::RGB color) {
    send({Request::Type::SetNotice, 0, color});
}
void LightingManager::clear_notice() {
    send({Request::Type::ClearNotice, 0, {}});
}

void LightingManager::submit_frame(std::span<const uint8_t> rgb) {
    if (frames_ == nullptr) {
        return;
    }
    FrameItem item;
    item.led_count = static_cast<uint16_t>(std::min(rgb.size() / 3, kMAX_FRAME_LEDS));
    std::memcpy(item.rgb.data(), rgb.data(), item.led_count * 3u);

    xQueueOverwrite(frames_, &item); // drop old frame
    notify();
}

LightingState LightingManager::state() const {
    std::lock_guard lock{published_mutex_};
    return published_;
}

void LightingManager::send(const Request& request) {
    if (requests_ == nullptr)
        return;

    if (xQueueSend(requests_, &request, 0) != pdTRUE) {
        ESP_LOGW(kTAG.data(), "Request queue full, request dropped");
        return;
    }

    notify();
}

void LightingManager::notify() {
    if (task_ != nullptr)
        xTaskNotifyGive(task_);
}

void LightingManager::task_entry(void* arg) {
    static_cast<LightingManager*>(arg)->run();
}

bool LightingManager::apply(const Request& request) {
    switch (request.type) {
    case Request::Type::SetPower:
        state_.on = request.value != 0;
        return true;
    case Request::Type::SetBrightness:
        state_.brightness = request.value;
        return true;
    case Request::Type::SetMode: {
        const Mode mode = request.value == static_cast<uint8_t>(Mode::Stream) ? Mode::Stream : Mode::Static;
        if (mode != state_.mode) {
            state_.mode = mode;
            if (mode == Mode::Stream) {
                has_frame_ = false; // drop old frames on new session
                xQueueReset(frames_);
            }
        }
        return true;
    }
    case Request::Type::SetStaticColor:
        state_.static_color = request.color;
        return true;
    case Request::Type::SetNotice:
        notice_color_ = request.color;
        notice_active_ = true;
        return false;
    case Request::Type::ClearNotice:
        notice_active_ = false;
        fade_ = 0; // prava boja se pali iz tame, ne skače
        return false;
    }
    return false;
}

void LightingManager::publish() {
    std::lock_guard lock{published_mutex_};
    published_ = state_;
}

void LightingManager::run() {
    TickType_t last_tick{xTaskGetTickCount()};
    bool dirty{true};

    while (true) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(kIDLE_WAKE_MS));
        const TickType_t now{xTaskGetTickCount()};

        Request request;
        bool state_changed{false};
        while (xQueueReceive(requests_, &request, 0) == pdTRUE) {
            apply(request);
            state_changed = true;
            dirty = true;
        }
        if (state_changed) {
            publish();
            for (const auto& listener : listeners_)
                listener();
        }

        if (state_.mode == Mode::Stream) {
            if (xQueueReceive(frames_, &frame_, 0) == pdTRUE && state_.mode == Mode::Stream) {
                has_frame_ = true;
                last_frame_tick_ = now;
                dirty = true;
            }
        } else
            xQueueReset(frames_);

        const bool streaming{state_.mode == Mode::Stream && has_frame_ &&
                             (now - last_frame_tick_) < pdMS_TO_TICKS(kSIGNAL_TIMEOUT_MS)};
        if (streaming != signal_) {
            signal_ = streaming;
            ESP_LOGI(kTAG.data(), "%s", streaming ? "Stream active" : "Stream inactive, using static color");
        }
        const Source wanted = streaming ? Source::Stream : Source::Static;

        if (!notice_active_ && wanted != source_ && fade_ == 0) {
            source_ = wanted;
            dirty = true;
        }
        const bool switching = wanted != source_;

        const int32_t target = (notice_active_ || (state_.on && !switching)) ? kFADE_MAX : 0;
        const int32_t step = static_cast<int32_t>(kFADE_MAX * ((now - last_tick) * portTICK_PERIOD_MS) / kFADE_MS);
        last_tick = now;

        const int32_t before = fade_;
        if (fade_ < target) {
            fade_ = std::min(target, fade_ + step);
        } else if (fade_ > target) {
            fade_ = std::max(target, fade_ - step);
        }
        if (fade_ != before) {
            dirty = true;
        }

        if (dirty) {
            render();
            dirty = false;
        }
    }
}

void LightingManager::render() {
    const size_t count = strip_.count();

    if (notice_active_) {
        strip_.fill({0, 0, 0});
        for (size_t i = 0; i < std::min(kNOTICE_LEDS, count); ++i)
            strip_.set_pixel(i, notice_color_);

        strip_.set_brightness(
            static_cast<uint8_t>(std::max<int32_t>(state_.brightness, kNOTICE_MIN_BRIGHTNESS) * fade_ / kFADE_MAX));
        strip_.show();
        return;
    }

    if (source_ == Source::Stream) {
        const size_t available = has_frame_ ? std::min<size_t>(count, frame_.led_count) : 0;
        for (size_t i = 0; i < count; ++i) {
            if (i < available) {
                const uint8_t* p = frame_.rgb.data() + i * 3;
                strip_.set_pixel(i, {p[0], p[1], p[2]});
                continue;
            }

            strip_.set_pixel(i, {0, 0, 0});
        }
    } else
        strip_.fill(state_.static_color);

    strip_.set_brightness(static_cast<uint8_t>(state_.brightness * fade_ / kFADE_MAX));
    strip_.show();
}

} // namespace lighting