#pragma once

#include <mutex>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lighting/lighting_manager.hpp"

extern "C" {
#include <hap.h>
}

namespace homekit {

class HomeKitBridge {
public:
    explicit HomeKitBridge(lighting::LightingManager& lighting);

    HomeKitBridge(const HomeKitBridge&) = delete;
    HomeKitBridge& operator=(const HomeKitBridge&) = delete;

    esp_err_t start();

private:
    static int write_cb(hap_write_data_t write_data[], int count, void* serv_priv, void* write_priv);
    static void task_entry(void* arg);

    int handle_write(hap_write_data_t write_data[], int count);
    void run();
    void sync_to_homekit();

    lighting::LightingManager& lighting_;
    TaskHandle_t task_{nullptr};

    hap_char_t* on_char_{nullptr};
    hap_char_t* brightness_char_{nullptr};
    hap_char_t* hue_char_{nullptr};
    hap_char_t* saturation_char_{nullptr};

    std::mutex mutex_;
    float hue_{0};
    float saturation_{0};
};

} // namespace homekit