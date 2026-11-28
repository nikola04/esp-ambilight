#include "power/monitor.hpp"

#include "esp_log.h"
#include "freertos/idf_additions.h"

namespace power {

namespace {
constexpr const char* kTAG{"power"};
constexpr uint32_t kSAMPLE_PERIOD_MS{250};
constexpr uint32_t kMAX_AGE_MS{2000};
constexpr uint32_t kTASK_STACK{4096};
constexpr UBaseType_t kTASK_PRIORITY{3};
} // namespace

PowerMonitor::PowerMonitor(gpio_num_t sda, gpio_num_t scl, float shunt_ohms) : ina_(sda, scl, shunt_ohms) {
}

esp_err_t PowerMonitor::start() {
    if (esp_err_t err = ina_.init(); err != ESP_OK) {
        return err;
    }
    return xTaskCreate(task_entry, "power", kTASK_STACK, this, kTASK_PRIORITY, &task_) == pdPASS ? ESP_OK
                                                                                                 : ESP_ERR_NO_MEM;
}

PowerSample PowerMonitor::latest() const {
    std::lock_guard lock{mutex_};

    PowerSample sample = sample_;
    if (sample.valid && (xTaskGetTickCount() - sample_tick_) > pdMS_TO_TICKS(kMAX_AGE_MS))
        sample.valid = false;

    return sample;
}

void PowerMonitor::task_entry(void* arg) {
    static_cast<PowerMonitor*>(arg)->run();
}

void PowerMonitor::run() {
    bool was_ok{true};
    while (true) {
        drivers::PowerReading reading{};
        const esp_err_t err = ina_.read(reading);

        {
            std::lock_guard lock{mutex_};
            if (err == ESP_OK) {
                sample_ = {true, reading.volts, reading.milliamps, reading.watts};
                sample_tick_ = xTaskGetTickCount();
            } else
                sample_.valid = false;
        }

        if (err != ESP_OK && was_ok)
            ESP_LOGW(kTAG, "INA219 read failed: %s", esp_err_to_name(err));
        else if (err == ESP_OK && !was_ok)
            ESP_LOGI(kTAG, "INA219 recovered");

        was_ok = err == ESP_OK;

        vTaskDelay(pdMS_TO_TICKS(kSAMPLE_PERIOD_MS));
    }
}

} // namespace power