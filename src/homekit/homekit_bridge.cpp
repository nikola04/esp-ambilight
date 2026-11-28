#include "homekit/homekit_bridge.hpp"

#include <algorithm>
#include <cstring>

#include "esp_log.h"
#include "hap_apple_chars.h"
#include "hap_apple_servs.h"
#include "lighting/color.hpp"
#include "sdkconfig.h"

namespace homekit {

namespace {
constexpr const char* kTAG{"homekit"};
constexpr uint32_t kTASK_STACK{4096};
constexpr UBaseType_t kTASK_PRIORITY{3};

uint8_t from_homekit_brightness(int percent) {
    return static_cast<uint8_t>((std::clamp(percent, 0, 100) * 255 + 50) / 100);
}

int to_homekit_brightness(uint8_t value) {
    return (value * 100 + 127) / 255;
}

bool same_color(drivers::RGB a, drivers::RGB b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

int identify(hap_acc_t*) {
    ESP_LOGI(kTAG, "Identify");
    return HAP_SUCCESS;
}
} // namespace

HomeKitBridge::HomeKitBridge(lighting::LightingManager& lighting) : lighting_(lighting) {
    lighting_.set_change_callback([this] {
        if (task_ != nullptr) {
            xTaskNotifyGive(task_);
        }
    });
}

esp_err_t HomeKitBridge::start() {
    if (hap_init(HAP_TRANSPORT_WIFI) != HAP_SUCCESS) {
        ESP_LOGE(kTAG, "hap_init failed");
        return ESP_FAIL;
    }

    hap_acc_cfg_t cfg{};
    cfg.name = const_cast<char*>("Ambilight");
    cfg.manufacturer = const_cast<char*>("DIY");
    cfg.model = const_cast<char*>("Ambilight1");
    cfg.serial_num = const_cast<char*>("000001");
    cfg.fw_rev = const_cast<char*>("0.1.0");
    cfg.hw_rev = nullptr;
    cfg.pv = const_cast<char*>("1.1.0");
    cfg.identify_routine = identify;
    cfg.cid = HAP_CID_LIGHTING;

    hap_acc_t* accessory = hap_acc_create(&cfg);
    if (accessory == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    hap_serv_t* service = hap_serv_lightbulb_create(false);
    if (service == nullptr || hap_serv_add_char(service, hap_char_brightness_create(100)) != HAP_SUCCESS ||
        hap_serv_add_char(service, hap_char_hue_create(0.0f)) != HAP_SUCCESS ||
        hap_serv_add_char(service, hap_char_saturation_create(0.0f)) != HAP_SUCCESS) {
        return ESP_ERR_NO_MEM;
    }

    on_char_ = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_ON);
    brightness_char_ = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_BRIGHTNESS);
    hue_char_ = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_HUE);
    saturation_char_ = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_SATURATION);

    hap_serv_set_priv(service, this);
    hap_serv_set_write_cb(service, write_cb);
    hap_acc_add_serv(accessory, service);
    hap_add_accessory(accessory);

    hap_set_setup_code(CONFIG_AMBILIGHT_HOMEKIT_SETUP_CODE);
    hap_set_setup_id(CONFIG_AMBILIGHT_HOMEKIT_SETUP_ID);

    if (xTaskCreate(task_entry, "homekit_sync", kTASK_STACK, this, kTASK_PRIORITY, &task_) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    if (hap_start() != HAP_SUCCESS) {
        ESP_LOGE(kTAG, "hap_start failed");
        return ESP_FAIL;
    }
    ESP_LOGI(kTAG, "HomeKit started, free heap %lu", static_cast<unsigned long>(esp_get_free_heap_size()));
    return ESP_OK;
}

int HomeKitBridge::write_cb(hap_write_data_t write_data[], int count, void* serv_priv, void*) {
    return static_cast<HomeKitBridge*>(serv_priv)->handle_write(write_data, count);
}

int HomeKitBridge::handle_write(hap_write_data_t write_data[], int count) {
    int result = HAP_SUCCESS;
    bool color_changed = false;
    float hue, saturation;
    {
        std::lock_guard lock{mutex_};
        hue = hue_;
        saturation = saturation_;
    }

    for (int i = 0; i < count; ++i) {
        hap_write_data_t* write = &write_data[i];
        const char* uuid = hap_char_get_type_uuid(write->hc);

        if (std::strcmp(uuid, HAP_CHAR_UUID_ON) == 0) {
            lighting_.set_power(write->val.b);
        } else if (std::strcmp(uuid, HAP_CHAR_UUID_BRIGHTNESS) == 0) {
            lighting_.set_brightness(from_homekit_brightness(write->val.i));
        } else if (std::strcmp(uuid, HAP_CHAR_UUID_HUE) == 0) {
            hue = write->val.f;
            color_changed = true;
        } else if (std::strcmp(uuid, HAP_CHAR_UUID_SATURATION) == 0) {
            saturation = write->val.f;
            color_changed = true;
        } else {
            *(write->status) = HAP_STATUS_RES_ABSENT;
            result = HAP_FAIL;
            continue;
        }

        hap_char_update_val(write->hc, &write->val);
        *(write->status) = HAP_STATUS_SUCCESS;
    }

    if (color_changed) {
        {
            std::lock_guard lock{mutex_};
            hue_ = hue;
            saturation_ = saturation;
        }
        lighting_.set_static_color(lighting::hs_to_rgb(hue, saturation));
    }
    return result;
}

void HomeKitBridge::task_entry(void* arg) {
    static_cast<HomeKitBridge*>(arg)->run();
}

void HomeKitBridge::run() {
    sync_to_homekit();
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        sync_to_homekit();
    }
}

void HomeKitBridge::sync_to_homekit() {
    const lighting::LightingState state = lighting_.state();
    hap_val_t value{};

    value.b = state.on;
    hap_char_update_val(on_char_, &value);

    value.i = to_homekit_brightness(state.brightness);
    hap_char_update_val(brightness_char_, &value);

    std::lock_guard lock{mutex_};
    if (!same_color(lighting::hs_to_rgb(hue_, saturation_), state.static_color)) {
        const lighting::Hs hs = lighting::rgb_to_hs(state.static_color);
        hue_ = hs.hue;
        saturation_ = hs.saturation;

        value.f = hue_;
        hap_char_update_val(hue_char_, &value);
        value.f = saturation_;
        hap_char_update_val(saturation_char_, &value);
    }
}

} // namespace homekit