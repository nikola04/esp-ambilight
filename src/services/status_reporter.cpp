#include "services/status_reporter.hpp"

#include <array>
#include <utility>

namespace services {

namespace {
constexpr uint32_t kTASK_STACK{4096};
constexpr UBaseType_t kTASK_PRIORITY{3};
} // namespace

StatusReporter::StatusReporter(network::UdpServer& udp, Collector collector, uint32_t period_ms)
    : udp_(udp), collect_(std::move(collector)), period_ms_(period_ms) {
}

esp_err_t StatusReporter::start() {
    return xTaskCreate(task_entry, "status", kTASK_STACK, this, kTASK_PRIORITY, &task_) == pdPASS ? ESP_OK
                                                                                                  : ESP_ERR_NO_MEM;
}

void StatusReporter::task_entry(void* arg) {
    static_cast<StatusReporter*>(arg)->run();
}

void StatusReporter::run() {
    std::array<uint8_t, protocol::kHEADER_SIZE + protocol::kSTATUS_PAYLOAD_SIZE> packet{};
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(period_ms_));

        const protocol::Status status = collect_();
        if (!udp_.has_subscriber())
            continue;

        if (const size_t n = protocol::encode_status(sequence_++, status, packet); n > 0)
            udp_.send_to_subscribers(std::span<const uint8_t>{packet.data(), n});
    }
}

} // namespace services