#include "app.hpp"

#include "config/config.hpp"
#include "esp_log.h"
#include "freertos/task.h"
#include "network/wifi.hpp"

namespace {
constexpr const char* kTAG{"app"};

lighting::LightingState initial_state() {
    lighting::LightingState state;
    state.brightness = config::kDEFAULT_BRIGHTNESS;
    return state;
}
} // namespace

App::App() : lighting_(config::kLED_DATA_PIN, config::kLED_COUNT, initial_state()), udp_(config::kUDP_PORT) {
}

esp_err_t App::start() {
    if (esp_err_t err = lighting_.start(); err != ESP_OK) {
        ESP_LOGE(kTAG, "Lighting start failed: %s", esp_err_to_name(err));
        return err;
    }
    lighting_.set_static_color({0, 0, 255});

    network::wifi_start(CONFIG_AMBILIGHT_WIFI_SSID, CONFIG_AMBILIGHT_WIFI_PASSWORD, CONFIG_AMBILIGHT_HOSTNAME);
    if (!network::wifi_wait_connected(30000)) {
        ESP_LOGE(kTAG, "Wi-Fi timeout");
        lighting_.set_static_color({255, 0, 0});
        return ESP_ERR_TIMEOUT;
    }

    network::start_discovery(CONFIG_AMBILIGHT_HOSTNAME, config::kUDP_PORT);

    udp_.set_frame_handler([this](std::span<const uint8_t> rgb) { lighting_.submit_frame(rgb); });
    udp_.set_command_handler([this](const protocol::Command& command) { handle_command(command); });
    if (esp_err_t err = udp_.start(); err != ESP_OK) {
        return err;
    }

    lighting_.set_static_color({0, 255, 0});
    vTaskDelay(pdMS_TO_TICKS(1000));
    lighting_.set_static_color({0, 0, 0});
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