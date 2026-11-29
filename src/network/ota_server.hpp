#pragma once

#include "esp_err.h"
#include "esp_http_server.h"
#include <cstdint>
#include <functional>
#include <string>

namespace network {

class OtaServer {
public:
    using ActivityHandler = std::function<void(bool active)>;

    OtaServer(uint16_t port, std::string token);

    OtaServer(const OtaServer&) = delete;
    OtaServer& operator=(const OtaServer&) = delete;

    void set_activity_handler(ActivityHandler handler);

    esp_err_t start();

private:
    static esp_err_t handler_entry(httpd_req_t* req);

    esp_err_t handle(httpd_req_t* req);
    bool authorized(httpd_req_t* req) const;

    uint16_t port_;
    std::string token_;
    ActivityHandler on_activity_;
    httpd_handle_t server_{nullptr};
};

} // namespace network