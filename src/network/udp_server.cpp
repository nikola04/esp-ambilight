#include "network/udp_server.hpp"
#include "esp_log.h"
#include "lwip/sockets.h"
#include <cerrno>
#include <cstdint>

namespace network {

namespace {
constexpr const char* kTAG{"udp"};
constexpr uint32_t kTASK_STACK{4096};
constexpr UBaseType_t kTASK_PRIORITY{5};
constexpr uint32_t kSUBSCRIPTION_TIMEOUT_MS{5000};
constexpr uint16_t kMAX_PLAUSIBLE_GAP{1000};

bool same_endpoint(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}
} // namespace

UdpServer::UdpServer(uint16_t port) : port_(port) {};

void UdpServer::set_frame_handler(FrameHandler handler) {
    on_frame_ = std::move(handler);
}
void UdpServer::set_command_handler(CommandHandler handler) {
    on_command_ = std::move(handler);
}

esp_err_t UdpServer::start() {
    sock_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock_ < 0) {
        ESP_LOGE(kTAG, "socket() failed (errno %d)", errno);
        return ESP_FAIL;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);
    if (bind(sock_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ESP_LOGE(kTAG, "bind() failed (errno %d)", errno);
        lwip_close(sock_);
        sock_ = -1;
        return ESP_FAIL;
    }

    if (xTaskCreate(task_entry, "udp_server", kTASK_STACK, this, kTASK_PRIORITY, &task_) != pdPASS)
        return ESP_ERR_NO_MEM;

    ESP_LOGI(kTAG, "Listening on UDP %u", port_);
    return ESP_OK;
}

void UdpServer::task_entry(void* arg) {
    static_cast<UdpServer*>(arg)->run();
}

bool UdpServer::is_active(const Subscriber& subscriber, TickType_t now) {
    return subscriber.used && (now - subscriber.last_seen) < pdMS_TO_TICKS(kSUBSCRIPTION_TIMEOUT_MS);
}

bool UdpServer::has_subscriber() const {
    std::lock_guard lock{mutex_};
    const TickType_t now = xTaskGetTickCount();
    for (const auto& subscriber : subscribers_) {
        if (is_active(subscriber, now))
            return true;
    }
    return false;
}

size_t UdpServer::send_to_subscribers(std::span<const uint8_t> datagram) {
    std::array<sockaddr_in, kMAX_SUBSCRIBERS> targets{};
    size_t count{0};
    {
        std::lock_guard lock{mutex_};
        const TickType_t now = xTaskGetTickCount();
        for (auto& subscriber : subscribers_) {
            if (is_active(subscriber, now)) {
                targets[count++] = subscriber.addr;
            } else {
                subscriber.used = false;
            }
        }
    }

    for (size_t i = 0; i < count; ++i) {
        sendto(sock_, datagram.data(), datagram.size(), 0, reinterpret_cast<const sockaddr*>(&targets[i]),
               sizeof(sockaddr_in));
    }
    return count;
}

UdpStats UdpServer::stats() const {
    std::lock_guard lock{mutex_};
    return stats_;
}

void UdpServer::run() {
    while (true) {
        sockaddr_in source{};
        socklen_t source_length = sizeof(source);
        const int n =
            recvfrom(sock_, buffer_.data(), buffer_.size(), 0, reinterpret_cast<sockaddr*>(&source), &source_length);
        if (n < 0) {
            ESP_LOGW(kTAG, "recvfrom failed (errno %d)", errno);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (static_cast<size_t>(n) > protocol::kMAX_PACKET_SIZE) {
            continue;
        }
        handle(std::span<const uint8_t>{buffer_.data(), static_cast<size_t>(n)}, source);
    }
}

void UdpServer::handle(std::span<const uint8_t> datagram, const sockaddr_in& source) {
    const auto message = protocol::parse(datagram);
    if (!message) {
        return;
    }

    track_sequence(*message, source);

    switch (message->type) {
    case protocol::MessageType::Frame:
        if (const auto frame = protocol::parse_frame(*message); frame && on_frame_) {
            on_frame_(frame->rgb);
        }
        break;
    case protocol::MessageType::Command:
        if (const auto command = protocol::parse_command(*message); command && on_command_) {
            on_command_(*command);
        }
        break;
    case protocol::MessageType::Subscribe:
        subscribe(source);
        break;
    case protocol::MessageType::Status:
        break;
    }
}

void UdpServer::subscribe(const sockaddr_in& source) {
    std::lock_guard lock{mutex_};
    const TickType_t now = xTaskGetTickCount();

    Subscriber* slot{nullptr};
    for (auto& subscriber : subscribers_) {
        if (subscriber.used && same_endpoint(subscriber.addr, source)) {
            slot = &subscriber;
            break;
        }
    }
    if (slot == nullptr) {
        for (auto& subscriber : subscribers_) {
            if (!is_active(subscriber, now)) {
                slot = &subscriber;
                break;
            }
        }
        if (slot == nullptr) {
            slot = &subscribers_[0];
        }
        ESP_LOGI(kTAG, "New status subscriber");
    }

    slot->addr = source;
    slot->last_seen = now;
    slot->used = true;
}

void UdpServer::track_sequence(const protocol::Message& message, const sockaddr_in& source) {
    const bool from_stream_source = has_stream_source_ && same_endpoint(stream_source_, source);
    if (!from_stream_source) {
        if (message.type == protocol::MessageType::Frame) {
            stream_source_ = source;
            has_stream_source_ = true;
            last_sequence_ = message.sequence;
        }
        return;
    }

    const auto delta = static_cast<uint16_t>(message.sequence - last_sequence_);
    last_sequence_ = message.sequence;
    if (delta > 1 && delta <= kMAX_PLAUSIBLE_GAP) {
        std::lock_guard lock{mutex_};
        stats_.lost += delta - 1u;
    }
}

} // namespace network