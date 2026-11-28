#include <cstring>
#include <string_view>

#include "esp_bit_defs.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_types_generic.h"
#include "freertos/event_groups.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include "mdns.h"
#include "wifi.hpp"

namespace network {

namespace {
constexpr std::string_view kTAG{"wifi"};
constexpr EventBits_t kCONNECTED_BIT{BIT0};
EventGroupHandle_t events{nullptr};

volatile int last_reason = 0;

void on_event(void*, esp_event_base_t base, int32_t id, void* data) noexcept {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(events, kCONNECTED_BIT);
        last_reason = static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
        ESP_LOGW(kTAG.data(), "Disconnected, retrying");
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(events, kCONNECTED_BIT);
        ESP_LOGI(kTAG.data(), "Got IP");
    }
}

} // namespace

int wifi_last_disconnect_reason() {
    return last_reason;
}

esp_err_t wifi_start(std::string_view ssid, std::string_view password, std::string_view hostname) {
    events = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t* netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(netif, hostname.data());

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr));

    wifi_config_t cfg = {};
    std::strncpy(reinterpret_cast<char*>(cfg.sta.ssid), ssid.data(), sizeof(cfg.sta.ssid) - 1);
    std::strncpy(reinterpret_cast<char*>(cfg.sta.password), password.data(), sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = password.length() ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_max_tx_power(34);
    esp_wifi_set_ps(WIFI_PS_NONE); // without power save for less utp jitter
    return ESP_OK;
}

bool wifi_wait_connected(uint32_t timeout_ms) {
    EventBits_t bits{xEventGroupWaitBits(events, kCONNECTED_BIT, pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms))};

    return (bits & kCONNECTED_BIT) != 0;
}

esp_err_t start_discovery(std::string_view hostname, uint16_t udp_port) {
    ESP_ERROR_CHECK(mdns_init());
    ESP_ERROR_CHECK(mdns_hostname_set(hostname.data()));
    ESP_ERROR_CHECK(mdns_instance_name_set("Ambilight"));
    return mdns_service_add(nullptr, "_ambilight", "_udp", udp_port, nullptr, 0);
}

int8_t wifi_rssi() {
    wifi_ap_record_t ap{};
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

} // namespace network