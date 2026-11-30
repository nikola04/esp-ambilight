#pragma once

#include "esp_err.h"
#include "freertos/idf_additions.h"
#include "lighting/lighting_manager.hpp"
#include <cstdint>
#include <mutex>
#include <optional>
namespace lighting {

class StateStore {
public:
    explicit StateStore(LightingManager& lighting) : lighting_(lighting) {};

    StateStore(const StateStore&) = delete;
    StateStore& operator=(const StateStore&) = delete;

    esp_err_t open();
    std::optional<LightingState> load();

    esp_err_t start();

private:
    struct Blob {
        uint8_t version;
        uint8_t on;
        uint8_t brightness;
        uint8_t r, g, b;
    };

    static Blob to_blob(const LightingState& state);
    static void task_entry(void* arg);

    void run();
    void schedule(const LightingState& state);
    esp_err_t write(const Blob& blob);

    LightingManager& lighting_;
    TaskHandle_t task_{nullptr};

    std::mutex mutex_;
    Blob pending_;

    Blob last_saved_;
    bool has_saved_{false};
};

} // namespace lighting