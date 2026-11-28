#include "config/config.hpp"
#include "drivers/ina219.hpp"
#include "drivers/led_strip_driver.hpp"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "network/udp_receiver.hpp"
#include "network/wifi.hpp"
#include "nvs_flash.h"

namespace {
constexpr const char* TAG = "main";
}

extern "C" void app_main() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    static drivers::LedStrip strip(config::kLED_DATA_PIN, config::kLED_COUNT);
    static drivers::Ina219 ina(config::kINA_SDA_PIN, config::kINA_SCL_PIN, config::kINA_SHUNT_OHMS);

    if (strip.init() != ESP_OK || ina.init() != ESP_OK) {
        ESP_LOGE(TAG, "Init failed");
        return;
    }

    strip.set_brightness(255);

    strip.set_pixel(0, {0, 0, 255}); // blue connecting
    strip.show();

    network::wifi_start(CONFIG_AMBILIGHT_WIFI_SSID, CONFIG_AMBILIGHT_WIFI_PASSWORD, CONFIG_AMBILIGHT_HOSTNAME);

    if (!network::wifi_wait_connected(30000)) {
        ESP_LOGE(TAG, "Wi-Fi timeout");
        strip.set_pixel(0, {255, 0, 0}); // red error

        const int reason = network::wifi_last_disconnect_reason();
        if (reason == 201)
            strip.set_pixel(1, {255, 255, 0}); // yellow: signal
        else if (reason == 0)
            strip.set_pixel(1, {255, 255, 255}); // white: no interrupt
        else
            strip.set_pixel(1, {255, 0, 255}); // purple: auth/handshake
        strip.show();
        return;
    }

    network::start_discovery(CONFIG_AMBILIGHT_HOSTNAME, config::kUDP_PORT);
    network::udp_receiver_start(strip, config::kUDP_PORT);

    strip.set_pixel(0, {0, 255, 0}); // zelena: spremno, prvi paket je prepisuje
    strip.show();
}