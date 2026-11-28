#pragma once

#include "esp_err.h"
#include "freertos/idf_additions.h"
#include "lwip/sockets.h"
#include "protocol/protocol.hpp"
#include <cstdint>
#include <functional>
#include <mutex>
#include <span>

namespace network {

struct UdpStats {
    uint32_t frames{0};
    uint32_t lost{0};
};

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

    bool has_subscriber() const;
    size_t send_to_subscribers(std::span<const uint8_t> datagram);
    UdpStats stats() const;

private:
    struct Subscriber {
        sockaddr_in addr{};
        TickType_t last_seen{0};
        bool used{false};
    };
    static constexpr size_t kMAX_SUBSCRIBERS{4};

    static void task_entry(void* arg);
    static bool is_active(const Subscriber& subscriber, TickType_t now);

    void run();
    void handle(std::span<const uint8_t> datagram, const sockaddr_in& source);
    void subscribe(const sockaddr_in& source);
    void track_sequence(const protocol::Message& message, const sockaddr_in& source);

    uint16_t port_;
    int sock_{-1};
    FrameHandler on_frame_;
    CommandHandler on_command_;
    std::array<uint8_t, protocol::kMAX_PACKET_SIZE + 1> buffer_{};
    TaskHandle_t task_{nullptr};

    sockaddr_in stream_source_{};
    bool has_stream_source_{false};
    uint16_t last_sequence_{0};

    mutable std::mutex mutex_;
    std::array<Subscriber, kMAX_SUBSCRIBERS> subscribers_{};
    UdpStats stats_{};
};

} // namespace network