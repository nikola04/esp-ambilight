#include "config.hpp"
#include "drivers/ina219.hpp"
#include "drivers/led_strip_driver.hpp"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr const char* TAG = "main";
}

extern "C" void app_main() {
    drivers::LedStrip strip(config::kLED_DATA_PIN, config::kLED_COUNT);
    drivers::Ina219 ina(config::kINA_SDA_PIN, config::kINA_SCL_PIN, config::kINA_SHUNT_OHMS);

    if (strip.init() != ESP_OK || ina.init() != ESP_OK) {
        ESP_LOGE(TAG, "Init failed");
        return;
    }

    while (true) {
        for (int brightness : {0, 32, 64, 128, 192}) {
            strip.fill({0, 255, 0});
            strip.set_brightness(static_cast<uint8_t>(brightness));
            strip.show();
            vTaskDelay(pdMS_TO_TICKS(600)); // čekanje da se usrednjavanje stabilizuje

            drivers::PowerReading r{};
            if (ina.read(r) == ESP_OK) {
                ESP_LOGI(TAG, "brightness %3d: %5.2f V  %6.0f mA  %5.2f W", brightness, r.volts, r.milliamps, r.watts);
            } else {
                ESP_LOGE(TAG, "INA219 read failed");
            }
        }
        strip.clear();
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}