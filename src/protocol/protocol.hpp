#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace protocol {

constexpr uint8_t kVERSION{2};
constexpr size_t kHEADER_SIZE{8};
constexpr size_t kMAX_LEDS{300};
constexpr size_t kMAX_PAYLOAD_SIZE{kMAX_LEDS * 3};
constexpr size_t kMAX_PACKET_SIZE{kHEADER_SIZE + kMAX_PAYLOAD_SIZE};
constexpr size_t kSTATUS_PAYLOAD_SIZE{22};

enum class MessageType : uint8_t {
    // Device -> ESP
    Frame = 0x01,
    Command = 0x02,
    Subscribe = 0x03,
    // ESP -> Device
    Status = 0x81
};

enum class CommandID : uint8_t {
    SetPower = 1,      // 0|1
    SetBrightness = 2, // 0-255
    SetMode = 3,       // Mode
    SetStaticColor = 4 // r,g,b
};

enum class Mode : uint8_t { Static = 0, Stream = 1 };

struct Message {
    MessageType type;
    uint16_t sequence;
    std::span<const uint8_t> payload;
};

struct FrameView {
    std::span<const uint8_t> rgb; // 3 bytes
};

struct Command {
    CommandID id;
    uint8_t value = 0;
    uint8_t r = 0, g = 0, b = 0;
};

struct Status {
    bool on = false;
    Mode mode = Mode::Static;
    uint8_t brightness = 0;
    bool powerValid = false; // false -> sensor not working
    uint16_t voltageMilliVolts = 0;
    int16_t currentMilliAmps = 0;
    uint16_t powerMilliWatts = 0;
    uint16_t fpsTenths = 0; // 600 = 60.0 FPS
    uint32_t lostFrames = 0;
    uint32_t freeHeap = 0;
    int8_t rssi = 0;
};

std::optional<Message> parse(std::span<const uint8_t> data);
std::optional<FrameView> parse_frame(const Message& msg);
std::optional<Command> parse_command(const Message& msg);
std::optional<Status> parse_status(const Message& msg);

size_t encode_frame(uint16_t seq, std::span<const uint8_t> rgb, std::span<uint8_t> out);
size_t encode_command(uint16_t seq, const Command& cmd, std::span<uint8_t> out);
size_t encode_subscribe(uint16_t seq, std::span<uint8_t> out);
size_t encode_status(uint16_t seq, const Status& status, std::span<uint8_t> out);

} // namespace protocol