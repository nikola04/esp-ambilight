#include "app.hpp"
#include "esp_log.h"
#include "nvs_flash.h"

extern "C" void app_main() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    static App app;
    if (app.start() != ESP_OK) {
        ESP_LOGE("main", "App start failed");
    }
}