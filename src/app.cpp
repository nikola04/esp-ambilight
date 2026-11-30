#include "app.hpp"

#include "config/config.hpp"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/task.h"
#include "lighting/state_store.hpp"
#include "network/ota_server.hpp"
#include "network/wifi.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr const char* kTAG{"app"};

lighting::LightingState initial_state() {
    lighting::LightingState state;
    state.brightness = config::kDEFAULT_BRIGHTNESS;
    return state;
}

template <typename T> T saturate(float value) {
    constexpr float lo = static_cast<float>(std::numeric_limits<T>::min());
    constexpr float hi = static_cast<float>(std::numeric_limits<T>::max());
    return static_cast<T>(std::lround(std::clamp(value, lo, hi)));
}
} // namespace

App::App()
    : lighting_(config::kLED_DATA_PIN, config::kLED_COUNT, initial_state()), store_(lighting_), homekit_(lighting_),
      udp_(config::kUDP_PORT), ota_(config::kOTA_PORT, CONFIG_AMBILIGHT_OTA_TOKEN),
      power_(config::kINA_SDA_PIN, config::kINA_SCL_PIN, config::kINA_SHUNT_OHMS),
      reporter_(udp_, [this] { return collect_status(); }) {};

esp_err_t App::start() {
    if (esp_err_t err{store_.open()}; err != ESP_OK)
        ESP_LOGW(kTAG, "NVS unavailable, state will not be persisted: %s", esp_err_to_name(err));
    else if (const auto saved{store_.load()})
        lighting_.restore(*saved);

    if (esp_err_t err = store_.start(); err != ESP_OK)
        ESP_LOGW(kTAG, "State store failed to start: %s", esp_err_to_name(err));

    if (esp_err_t err = lighting_.start(); err != ESP_OK) {
        ESP_LOGE(kTAG, "Lighting start failed: %s", esp_err_to_name(err));
        return err;
    }
    if (power_.start() != ESP_OK)
        ESP_LOGW(kTAG, "INA219 unavailable, status will report no power data");

    // blue -> connecting
    lighting_.set_notice({0, 0, 255});

    network::wifi_start(CONFIG_AMBILIGHT_WIFI_SSID, CONFIG_AMBILIGHT_WIFI_PASSWORD, CONFIG_AMBILIGHT_HOSTNAME);
    if (!network::wifi_wait_connected(30000)) {
        ESP_LOGE(kTAG, "Wi-Fi timeout");
        lighting_.set_notice({255, 0, 0}); // red -> failed to connect
        vTaskDelay(pdMS_TO_TICKS(3000));
        lighting_.clear_notice();
        return ESP_ERR_TIMEOUT;
    }

    udp_.set_frame_handler([this](std::span<const uint8_t> rgb) { lighting_.submit_frame(rgb); });
    udp_.set_command_handler([this](const protocol::Command& command) { handle_command(command); });
    if (esp_err_t err = udp_.start(); err != ESP_OK)
        return err;

    // green -> ready
    lighting_.set_notice({0, 255, 0});
    vTaskDelay(pdMS_TO_TICKS(1500));
    lighting_.clear_notice();

    if (esp_err_t err{reporter_.start()}; err != ESP_OK)
        return err;

    if (esp_err_t err = homekit_.start(); err != ESP_OK)
        ESP_LOGW(kTAG, "HomeKit unavailable: %s", esp_err_to_name(err));

    network::start_discovery(CONFIG_AMBILIGHT_HOSTNAME, config::kUDP_PORT);

    ota_.set_activity_handler([this](bool active) {
        if (active)
            lighting_.set_notice({255, 0, 255}); // purple -> update in progress
        else
            lighting_.clear_notice();
    });
    if (ota_.start() == ESP_OK)
        esp_ota_mark_app_valid_cancel_rollback();

    return ESP_OK;
}

void App::handle_command(const protocol::Command& command) {
    switch (command.id) {
    case protocol::CommandID::SetPower:
        lighting_.set_power(command.value != 0);
        break;
    case protocol::CommandID::SetBrightness:
        lighting_.set_brightness(command.value);
        break;
    case protocol::CommandID::SetMode:
        lighting_.set_mode(command.value == static_cast<uint8_t>(protocol::Mode::Stream) ? lighting::Mode::Stream
                                                                                         : lighting::Mode::Static);
        break;
    case protocol::CommandID::SetStaticColor:
        lighting_.set_static_color({command.r, command.g, command.b});
        break;
    }
}

protocol::Status App::collect_status() {
    protocol::Status status;

    const lighting::LightingState state = lighting_.state();
    status.on = state.on;
    status.mode = state.mode == lighting::Mode::Stream ? protocol::Mode::Stream : protocol::Mode::Static;
    status.brightness = state.brightness;

    const power::PowerSample sample = power_.latest();
    status.powerValid = sample.valid;
    if (sample.valid) {
        status.voltageMilliVolts = saturate<uint16_t>(sample.volts * 1000.0f);
        status.currentMilliAmps = saturate<int16_t>(sample.milliamps);
        status.powerMilliWatts = saturate<uint16_t>(sample.watts * 1000.0f);
    }

    const network::UdpStats stats = udp_.stats();
    const TickType_t now = xTaskGetTickCount();
    const uint32_t elapsed_ms = (now - last_sample_tick_) * portTICK_PERIOD_MS;
    if (elapsed_ms > 0) {
        status.fpsTenths = saturate<uint16_t>((stats.frames - last_frames_) * 10000.0f / elapsed_ms);
    }
    last_frames_ = stats.frames;
    last_sample_tick_ = now;

    status.lostFrames = stats.lost;
    status.freeHeap = esp_get_free_heap_size();
    status.rssi = network::wifi_rssi();
    return status;
}