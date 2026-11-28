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
} // namespace

UdpServer::UdpServer(uint16_t port) : port_(port) {};

void UdpServer::set_frame_handler(FrameHandler handler) {
    on_frame_ = std::move(handler);
}
void UdpServer::set_command_handler(CommandHandler handler) {
    on_command_ = std::move(handler);
}

esp_err_t UdpServer::start() {
    return xTaskCreate(task_entry, "udp_server", kTASK_STACK, this, kTASK_PRIORITY, &task_) == pdPASS ? ESP_OK
                                                                                                      : ESP_ERR_NO_MEM;
}

void UdpServer::task_entry(void* arg) {
    static_cast<UdpServer*>(arg)->run();
}

void UdpServer::run() {
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    if (sock < 0 || bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ESP_LOGE(kTAG, "Socket setup failed (errno %d)", errno);
        vTaskDelete(nullptr);
        return;
    }
    ESP_LOGI(kTAG, "Listening on UDP %u", port_);

    while (true) {
        const int n = recv(sock, buffer_.data(), buffer_.size(), 0);
        if (n < 0) {
            ESP_LOGW(kTAG, "recv failed (errno %d)", errno);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (static_cast<size_t>(n) > protocol::kMAX_PACKET_SIZE) {
            continue;
        }
        handle(std::span<const uint8_t>{buffer_.data(), static_cast<size_t>(n)});
    }
}

void UdpServer::handle(std::span<const uint8_t> datagram) {
    const auto message = protocol::parse(datagram);
    if (!message) {
        return;
    }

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
    case protocol::MessageType::Status:
        break;
    }
}

} // namespace network