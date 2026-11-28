#include "protocol.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace protocol {

namespace {
constexpr uint8_t kMAGIC0 = 'A';
constexpr uint8_t kMAGIC1 = 'L';
constexpr uint8_t kFLAG_POWER_VALID = 0x01;

inline uint16_t read_u16(std::span<const uint8_t> p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
inline uint32_t read_u32(std::span<const uint8_t> p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline void write_u16(std::span<uint8_t> p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>(v >> 8);
}
inline void write_u32(std::span<uint8_t> p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>(v >> 24);
}

bool is_known_type(uint8_t t) {
    switch (static_cast<MessageType>(t)) {

    case MessageType::Frame:
    case MessageType::Command:
    case MessageType::Subscribe:
    case MessageType::Status:
        return true;
    }
    return false;
}

size_t write_header(std::span<uint8_t> out, MessageType type, uint16_t seq, size_t payload_size) {
    if (payload_size > kMAX_PAYLOAD_SIZE || out.size() < kHEADER_SIZE + payload_size)
        return 0;

    out[0] = kMAGIC0;
    out[1] = kMAGIC1;
    out[2] = kVERSION;
    out[3] = static_cast<uint8_t>(type);

    write_u16(out.subspan(4, 2), seq);
    write_u16(out.subspan(6, 2), static_cast<uint16_t>(payload_size));
    return kHEADER_SIZE;
}
} // namespace

std::optional<Message> parse(std::span<const uint8_t> data) {
    if (data.size() < kHEADER_SIZE)
        return std::nullopt;

    if (data[0] != kMAGIC0 || data[1] != kMAGIC1 || data[2] != kVERSION || !is_known_type(data[3]))
        return std::nullopt;

    const size_t payload_size{read_u16(data.subspan(6, 2))};
    if (payload_size > kMAX_PAYLOAD_SIZE || data.size() != kHEADER_SIZE + payload_size)
        return std::nullopt;

    return Message{static_cast<MessageType>(data[3]), read_u16(data.subspan(4, 2)),
                   data.subspan(kHEADER_SIZE, payload_size)};
}

std::optional<FrameView> parse_frame(const Message& msg) {
    if (msg.type != MessageType::Frame || msg.payload.empty() || msg.payload.size() % 3 != 0)
        return std::nullopt;
    return FrameView{msg.payload};
}

std::optional<Command> parse_command(const Message& msg) {
    if (msg.type != MessageType::Command || msg.payload.empty()) {
        return std::nullopt;
    }

    auto p{msg.payload};
    Command cmd{};
    cmd.id = static_cast<CommandID>(p[0]);

    switch (cmd.id) {
    case CommandID::SetPower:
        if (p.size() != 2 || p[1] > 1)
            return std::nullopt;
        cmd.value = p[1];
        return cmd;
    case CommandID::SetBrightness:
        if (p.size() != 2)
            return std::nullopt;
        cmd.value = p[1];
        return cmd;
    case CommandID::SetMode:
        if (p.size() != 2 || p[1] > static_cast<uint8_t>(Mode::Stream))
            return std::nullopt;
        cmd.value = p[1];
        return cmd;
    case CommandID::SetStaticColor:
        if (p.size() != 4)
            return std::nullopt;
        cmd.r = p[1];
        cmd.g = p[2];
        cmd.b = p[3];
        return cmd;
    }
    return std::nullopt;
}

std::optional<Status> parse_status(const Message& msg) {
    if (msg.type != MessageType::Status || msg.payload.size() != kSTATUS_PAYLOAD_SIZE || msg.payload[0] > 1 ||
        msg.payload[1] > static_cast<uint8_t>(Mode::Stream)) {
        return std::nullopt;
    }

    auto p{msg.payload};

    Status s;
    s.on = p[0] != 0;
    s.mode = static_cast<Mode>(p[1]);
    s.brightness = p[2];
    s.powerValid = (p[3] & kFLAG_POWER_VALID) != 0;
    s.voltageMilliVolts = read_u16(p.subspan(4));
    s.currentMilliAmps = static_cast<int16_t>(read_u16(p.subspan(6)));
    s.powerMilliWatts = read_u16(p.subspan(8));
    s.fpsTenths = read_u16(p.subspan(10));
    s.lostFrames = read_u32(p.subspan(12));
    s.freeHeap = read_u32(p.subspan(16));
    s.rssi = static_cast<int8_t>(p[20]);
    return s;
}

size_t encode_frame(uint16_t seq, std::span<const uint8_t> rgb, std::span<uint8_t> out) {
    if (rgb.empty() || rgb.size() % 3 != 0 || rgb.size() > kMAX_PAYLOAD_SIZE)
        return 0;

    if (write_header(out, MessageType::Frame, seq, rgb.size()) == 0) {
        return 0;
    }
    std::memcpy(out.data() + kHEADER_SIZE, rgb.data(), rgb.size());
    return kHEADER_SIZE + rgb.size();
}

size_t encode_command(uint16_t seq, const Command& cmd, std::span<uint8_t> out) {
    const size_t payload_size = cmd.id == CommandID::SetStaticColor ? 4 : 2;
    if (write_header(out, MessageType::Command, seq, payload_size) == 0)
        return 0;

    std::span<uint8_t> p = out.subspan(kHEADER_SIZE);
    p[0] = static_cast<uint8_t>(cmd.id);
    if (cmd.id == CommandID::SetStaticColor) {
        p[1] = cmd.r;
        p[2] = cmd.g;
        p[3] = cmd.b;
    } else
        p[1] = cmd.value;

    return kHEADER_SIZE + payload_size;
}

size_t encode_subscribe(uint16_t seq, std::span<uint8_t> out) {
    return write_header(out, MessageType::Subscribe, seq, 0);
}

size_t encode_status(uint16_t seq, const Status& s, std::span<uint8_t> out) {
    if (write_header(out, MessageType::Status, seq, kSTATUS_PAYLOAD_SIZE) == 0)
        return 0;

    std::span<uint8_t> p = out.subspan(kHEADER_SIZE);
    p[0] = s.on ? 1 : 0;
    p[1] = static_cast<uint8_t>(s.mode);
    p[2] = s.brightness;
    p[3] = s.powerValid ? kFLAG_POWER_VALID : 0;
    write_u16(p.subspan(4), s.voltageMilliVolts);
    write_u16(p.subspan(6), static_cast<uint16_t>(s.currentMilliAmps));
    write_u16(p.subspan(8), s.powerMilliWatts);
    write_u16(p.subspan(10), s.fpsTenths);
    write_u32(p.subspan(12), s.lostFrames);
    write_u32(p.subspan(16), s.freeHeap);
    p[20] = static_cast<uint8_t>(s.rssi);
    p[21] = 0; // reserved

    return kHEADER_SIZE + kSTATUS_PAYLOAD_SIZE;
}

} // namespace protocol