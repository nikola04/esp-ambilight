#pragma once

#include "esp_err.h"
#include "homekit/homekit_bridge.hpp"
#include "lighting/lighting_manager.hpp"
#include "lighting/state_store.hpp"
#include "network/ota_server.hpp"
#include "network/udp_server.hpp"
#include "power/monitor.hpp"
#include "protocol/protocol.hpp"
#include "services/status_reporter.hpp"

static_assert(lighting::kMAX_FRAME_LEDS == protocol::kMAX_LEDS);

class App {
public:
    App();

    esp_err_t start();

private:
    void handle_command(const protocol::Command& command);
    protocol::Status collect_status();

    lighting::LightingManager lighting_;
    lighting::StateStore store_;
    homekit::HomeKitBridge homekit_;
    network::UdpServer udp_;
    network::OtaServer ota_;
    power::PowerMonitor power_;
    services::StatusReporter reporter_;

    uint32_t last_frames_{0};
    TickType_t last_sample_tick_{0};
};