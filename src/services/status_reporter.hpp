#pragma once

#include <cstdint>
#include <functional>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "network/udp_server.hpp"
#include "protocol/protocol.hpp"

namespace services {

class StatusReporter {
public:
    using Collector = std::function<protocol::Status()>;

    StatusReporter(network::UdpServer& udp, Collector collector, uint32_t period_ms = 500);

    StatusReporter(const StatusReporter&) = delete;
    StatusReporter& operator=(const StatusReporter&) = delete;

    esp_err_t start();

private:
    static void task_entry(void* arg);
    void run();

    network::UdpServer& udp_;
    Collector collect_;
    uint32_t period_ms_;
    uint16_t sequence_{0};
    TaskHandle_t task_{nullptr};
};

} // namespace services