#pragma once

#include "esp_err.h"
#include "freertos/idf_additions.h"
#include "protocol/protocol.hpp"
#include <cstdint>
#include <functional>
#include <span>

namespace network {

class UdpServer {
public:
    using FrameHandler = std::function<void(std::span<const uint8_t> rgb)>;
    using CommandHandler = std::function<void(const protocol::Command&)>;

    explicit UdpServer(uint16_t port);

    UdpServer(const UdpServer&) = delete;
    UdpServer& operator=(const UdpServer&) = delete;

    void set_frame_handler(FrameHandler handler);
    void set_command_handler(CommandHandler handler);

    esp_err_t start();

private:
    static void task_entry(void* arg);
    void run();
    void handle(std::span<const uint8_t> datagram);

    uint16_t port_;
    FrameHandler on_frame_;
    CommandHandler on_command_;
    std::array<uint8_t, protocol::kMAX_PACKET_SIZE + 1> buffer_{};
    TaskHandle_t task_{nullptr};
};

} // namespace network