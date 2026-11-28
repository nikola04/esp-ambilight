#include "drivers/ina219.hpp"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_log.h"
#include <cstdint>
#include <string_view>

namespace drivers {

namespace {
constexpr std::string_view kTAG{"ina219"};
constexpr uint8_t kREG_CONFIG{0x00};
constexpr uint8_t kREG_SHUNT{0x01};
constexpr uint8_t kREG_BUS{0x02};
constexpr int kTIMEOUT_MS{100};

constexpr uint16_t kCONFIG_VALUE = 0x39FF;

} // namespace

Ina219::Ina219(gpio_num_t sda, gpio_num_t scl, float shunt_ohms, uint8_t address)
    : sda_(sda), scl_(scl), shunt_ohms_(shunt_ohms), address_(address) {};

Ina219::~Ina219() {
    if (dev_)
        i2c_master_bus_rm_device(dev_);
    if (bus_)
        i2c_del_master_bus(bus_);
}

esp_err_t Ina219::init() {
    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_0;
    bus_cfg.sda_io_num = sda_;
    bus_cfg.scl_io_num = scl_;
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;

    if (esp_err_t err{i2c_new_master_bus(&bus_cfg, &bus_)}; err != ESP_OK) {
        ESP_LOGE(kTAG.data(), "I2C bus init failed: %s", esp_err_to_name(err));
        return err;
    }

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = address_;
    dev_cfg.scl_speed_hz = 400000;

    if (esp_err_t err{i2c_master_bus_add_device(bus_, &dev_cfg, &dev_)}; err != ESP_OK) {
        ESP_LOGE(kTAG.data(), "Add device failed: %s", esp_err_to_name(err));
        return err;
    }

    if (esp_err_t err{write_reg(kREG_CONFIG, kCONFIG_VALUE)}; err != ESP_OK) {
        ESP_LOGE(kTAG.data(), "No response at 0x%02X, check wiring: %s", address_, esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}

esp_err_t Ina219::read(PowerReading& out) {
    uint16_t shunt_raw{0};
    uint16_t bus_raw{0};

    if (esp_err_t err{read_reg(kREG_SHUNT, shunt_raw)}; err != ESP_OK)
        return err;

    if (esp_err_t err{read_reg(kREG_BUS, bus_raw)}; err != ESP_OK)
        return err;

    const float shunt_milli_volts{static_cast<int16_t>(shunt_raw) * 0.01f};
    out.milliamps = shunt_milli_volts / shunt_ohms_;
    out.volts = (bus_raw >> 3) * 0.004f;
    out.watts = out.volts * out.milliamps / 1000.0f;

    return ESP_OK;
}

esp_err_t Ina219::write_reg(uint8_t reg, uint16_t value) {
    const uint8_t data[3]{reg, static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value & 0xFF)};
    return i2c_master_transmit(dev_, data, sizeof(data), kTIMEOUT_MS);
}
esp_err_t Ina219::read_reg(uint8_t reg, uint16_t& value) {
    uint8_t rx[2]{};
    esp_err_t err{i2c_master_transmit_receive(dev_, &reg, 1, rx, sizeof(rx), kTIMEOUT_MS)};

    if (err != ESP_OK)
        return err;

    value = static_cast<uint16_t>((rx[0] << 8) | rx[1]);
    return ESP_OK;
}

} // namespace drivers