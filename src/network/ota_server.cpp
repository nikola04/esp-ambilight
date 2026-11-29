#include "network/ota_server.hpp"
#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include "http_parser.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <sys/_types.h>

namespace network {

namespace {
constexpr const char* kTAG{"ota"};
constexpr uint16_t kCTRL_PORT{32769};
constexpr size_t kMAX_OPEN_SOCKETS{2};
constexpr size_t kSTACK_SIZE{8192};
constexpr int kMAX_RECV_TIMEOUTS{3};
} // namespace

OtaServer::OtaServer(uint16_t port, std::string token) : port_(port), token_(std::move(token)) {};

void OtaServer::set_activity_handler(ActivityHandler handler) {
    on_activity_ = handler;
}

esp_err_t OtaServer::start() {
    if (token_.empty()) {
        ESP_LOGW(kTAG, "OTA token not set, OTA server disabled");
        return ESP_ERR_INVALID_STATE;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = port_;
    config.ctrl_port = kCTRL_PORT;
    config.max_open_sockets = kMAX_OPEN_SOCKETS;
    config.stack_size = kSTACK_SIZE;
    config.recv_wait_timeout = 10;

    if (auto err{httpd_start(&server_, &config)}; err != ESP_OK) {
        ESP_LOGE(kTAG, "httpd_start failed: %s", esp_err_to_name(err));
        return err;
    }

    httpd_uri_t uri{};
    uri.uri = "/ota";
    uri.method = HTTP_POST;
    uri.handler = handler_entry;
    uri.user_ctx = this;
    if (auto err{httpd_register_uri_handler(server_, &uri)}; err != ESP_OK)
        return err;

    ESP_LOGI(kTAG, "OTA server on port %u", port_);
    return ESP_OK;
}

esp_err_t OtaServer::handler_entry(httpd_req_t* req) {
    return static_cast<OtaServer*>(req->user_ctx)->handle(req);
};

esp_err_t OtaServer::handle(httpd_req_t* req) {
    if (!authorized(req)) {
        httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized");
        return ESP_FAIL;
    }

    const esp_partition_t* target{esp_ota_get_next_update_partition(nullptr)};
    if (target == nullptr || req->content_len == 0 || req->content_len > target->size) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bad image size");
        return ESP_FAIL;
    }

    esp_ota_handle_t handle{0};
    if (auto err{esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle)}; err != ESP_OK) {
        ESP_LOGE(kTAG, "esp_ota_begin: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA begin failed");
        return err;
    }

    ESP_LOGI(kTAG, "Receiving %d bytes into %s", static_cast<int>(req->content_len), target->label);
    if (on_activity_)
        on_activity_(true);

    const auto fail{[&](httpd_err_code_t code, const std::string message) {
        esp_ota_abort(handle);
        if (on_activity_)
            on_activity_(false);
        httpd_resp_send_err(req, code, message.c_str());
        return ESP_FAIL;
    }};

    std::array<char, 1024> buffer;
    size_t remaining{req->content_len};
    int timeouts{0};

    while (remaining > 0) {
        const int n{httpd_req_recv(req, buffer.data(), std::min(remaining, buffer.size()))};
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            if (++timeouts > kMAX_RECV_TIMEOUTS)
                return fail(HTTPD_408_REQ_TIMEOUT, "Upload timed out");
            continue;
        }
        timeouts = 0;
        if (n <= 0)
            return fail(HTTPD_500_INTERNAL_SERVER_ERROR, "Receive failed");
        if (esp_ota_write(handle, buffer.data(), n) != ESP_OK)
            return fail(HTTPD_500_INTERNAL_SERVER_ERROR, "Write failed");
        remaining -= n;
    }

    // check integrity
    if (esp_ota_end(handle) != ESP_OK) {
        if (on_activity_)
            on_activity_(false);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid image");
        return ESP_FAIL;
    }
    if (esp_ota_set_boot_partition(target) != ESP_OK) {
        if (on_activity_)
            on_activity_(false);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Boot partition failed");
        return ESP_FAIL;
    }

    ESP_LOGI(kTAG, "Update written, restarting");
    httpd_resp_sendstr(req, "OK, restarting\n");
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
}

bool OtaServer::authorized(httpd_req_t* req) const {
    const size_t length{httpd_req_get_hdr_value_len(req, "X-Ota-Token")};
    if (length == 0 || length > 128)
        return false;

    std::string received(length + 1, '\0');
    if (httpd_req_get_hdr_value_str(req, "X-Ota-Token", received.data(), received.size()) != ESP_OK)
        return false;

    received.resize(length);
    return received == token_;
}

} // namespace network