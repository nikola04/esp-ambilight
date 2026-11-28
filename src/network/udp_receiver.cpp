#include "network/udp_receiver.hpp"
#include "cc.h"
#include "drivers/led_strip_driver.hpp"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/projdefs.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "portmacro.h"
#include <cerrno>
#include <cstdint>
#include <string_view>
namespace network {

namespace {
constexpr std::string_view kTAG{"udp"};
constexpr size_t HEADER_SIZE{8};
constexpr uint8_t PROTOCOL_VERSION{1};
constexpr TickType_t SIGNAL_TIMEOUT{pdMS_TO_TICKS(2000)};

struct Context {
    drivers::LedStrip* strip;
    uint16_t port;
};

void receiver_task(void* arg) {
    auto* ctx{static_cast<Context*>(arg)};
    drivers::LedStrip& strip{*ctx->strip};

    int sock{socket(AF_INET, SOCK_DGRAM, IPPROTO_IP)};
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(ctx->port);

    if (sock < 0 || bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ESP_LOGE(kTAG.data(), "Socket setup failed (errno %d)", errno);
        vTaskDelete(nullptr);
        return;
    }

    timeval tv{0, 500 * 1000};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ESP_LOGI(kTAG.data(), "Listening on UDP %u", ctx->port);

    uint8_t buf[1024];
    TickType_t last_packet{xTaskGetTickCount()};
    bool active{false};

    while (true) {
        int n{recv(sock, buf, sizeof(buf), 0)};

        if (n < 0) {
            if (active && xTaskGetTickCount() - last_packet > SIGNAL_TIMEOUT) {
                strip.clear();
                active = false;
                ESP_LOGW(kTAG.data(), "No signal, strip cleared");
            }
            continue;
        }

        if (static_cast<size_t>(n) < HEADER_SIZE || buf[0] != 'A' || buf[1] != 'L' || buf[2] != PROTOCOL_VERSION) {
            continue;
        }

        const uint8_t brightness{buf[3]};
        const uint16_t count{static_cast<uint16_t>(buf[6] | (buf[7] << 8))};

        if (static_cast<size_t>(n) != HEADER_SIZE + count * 3u)
            continue;

        const size_t limit{std::min<size_t>(count, strip.count())};
        for (size_t i = 0; i < limit; ++i) {
            const uint8_t* p{buf + HEADER_SIZE + i * 3};
            strip.set_pixel(i, {p[0], p[1], p[2]});
        }
        strip.set_brightness(brightness);
        strip.show();

        last_packet = xTaskGetTickCount();
        active = true;
    }
}

} // namespace

esp_err_t udp_receiver_start(drivers::LedStrip& strip, uint16_t port) {
    static Context ctx{&strip, port};

    return xTaskCreate(receiver_task, "udp_rx", 4096, &ctx, 5, nullptr) == pdPASS ? ESP_OK : ESP_FAIL;
}

} // namespace network