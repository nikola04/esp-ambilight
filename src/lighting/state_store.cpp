#include "state_store.hpp"
#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include <cstring>

namespace lighting {

namespace {

constexpr const char* kTAG{"state_store"};
constexpr const char* kNAMESPACE{"ambilight"};
constexpr const char* kKEY{"light"};
constexpr uint8_t kVERSION{1};
constexpr uint32_t kDEBOUNCE_MS{3000};
constexpr uint32_t kTASK_STACK{3072};
constexpr UBaseType_t kTASK_PRIORITY{2};

} // namespace

esp_err_t StateStore::open() {
    if (esp_err_t err{nvs_flash_init()}; err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        return nvs_flash_init();
    }
    return ESP_OK;
}

std::optional<LightingState> StateStore::load() {
    nvs_handle_t handle;
    if (nvs_open(kNAMESPACE, NVS_READONLY, &handle) != ESP_OK)
        return std::nullopt; // first boot, namespace does not exist yet

    Blob blob{};
    size_t len{sizeof(blob)};
    const esp_err_t err{nvs_get_blob(handle, kKEY, &blob, &len)};
    nvs_close(handle);
    if (err != ESP_OK || len != sizeof(blob) || blob.version != kVERSION || blob.on > 1) {
        ESP_LOGW(kTAG, "No valid saved state (%s)", esp_err_to_name(err));
        return std::nullopt;
    }

    last_saved_ = blob;
    has_saved_ = true;

    LightingState state; // mode stays Static
    state.on = blob.on != 0;
    state.brightness = blob.brightness;
    state.static_color = {blob.r, blob.g, blob.b};
    ESP_LOGI(kTAG, "Restored: on=%d brightness=%u color=%u,%u,%u", state.on, state.brightness, blob.r, blob.g, blob.b);
    return state;
}

esp_err_t StateStore::start() {
    pending_ = to_blob(lighting_.state());

    if (xTaskCreate(task_entry, "state_store", kTASK_STACK, this, kTASK_PRIORITY, &task_) != pdPASS)
        return ESP_ERR_NO_MEM;

    lighting_.add_change_listener([this] { schedule(lighting_.state()); });
    return ESP_OK;
}

StateStore::Blob StateStore::to_blob(const LightingState& state) {
    return {kVERSION,
            static_cast<uint8_t>(state.on ? 1 : 0),
            state.brightness,
            state.static_color.r,
            state.static_color.g,
            state.static_color.b};
}

void StateStore::schedule(const LightingState& state) {
    {
        std::lock_guard lock{mutex_};
        pending_ = to_blob(state);
    }
    if (task_ != nullptr)
        xTaskNotifyGive(task_);
}

void StateStore::task_entry(void* arg) {
    static_cast<StateStore*>(arg)->run();
}

void StateStore::run() {
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // Debounce: wait until there were no changes for kDEBOUNCE_MS.
        while (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(kDEBOUNCE_MS)) > 0)
            ;

        Blob blob;
        {
            std::lock_guard lock{mutex_};
            blob = pending_;
        }

        if (has_saved_ && std::memcmp(&blob, &last_saved_, sizeof(Blob)) == 0)
            continue; // nothing relevant changed (notice, mode, repeated command)

        if (write(blob) == ESP_OK) {
            last_saved_ = blob;
            has_saved_ = true;
        }
    }
}

esp_err_t StateStore::write(const Blob& blob) {
    nvs_handle_t handle;
    if (esp_err_t err{nvs_open(kNAMESPACE, NVS_READWRITE, &handle)}; err != ESP_OK) {
        ESP_LOGW(kTAG, "nvs_open failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_err_t err{nvs_set_blob(handle, kKEY, &blob, sizeof(blob))};
    if (err == ESP_OK)
        err = nvs_commit(handle);
    nvs_close(handle);

    if (err != ESP_OK)
        ESP_LOGW(kTAG, "Save failed: %s", esp_err_to_name(err));
    else
        ESP_LOGI(kTAG, "Saved: on=%u brightness=%u color=%u,%u,%u", blob.on, blob.brightness, blob.r, blob.g, blob.b);
    return err;
}

} // namespace lighting