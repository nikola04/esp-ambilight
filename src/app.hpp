#pragma once

#include "esp_err.h"
#include "lighting/lighting_manager.hpp"
#include "network/udp_server.hpp"
#include "protocol/protocol.hpp"

static_assert(lighting::kMAX_FRAME_LEDS == protocol::kMAX_LEDS);

class App {
public:
    App();

    esp_err_t start();

private:
    void handle_command(const protocol::Command& command);

    lighting::LightingManager lighting_;
    network::UdpServer udp_;
};