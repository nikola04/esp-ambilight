# Ambilight protocol v2

Specification of the packet format and device behavior. Reference implementation:
`esp32/src/protocol/protocol.{hpp,cpp}` (format) and
`esp32/src/lighting/lighting_manager.cpp` (behavior).

- **Transport:** UDP, port `4210`
- **Discovery:** mDNS service `_ambilight._udp` (read the IP and port from the service)
- **Byte order:** all multi-byte fields are little-endian
- **Security:** the protocol is unauthenticated and intended for a local network.
  Overcurrent protection lives on the ESP, not on the sender.

HomeKit (`_hap._tcp`) is a separate channel and is not part of this protocol.
`ambilight.local` is only a convenience for scripts; clients should browse for the service.

---

## 1. Header (8 bytes)

| Bytes | Field | Description |
|---|---|---|
| 0–1 | magic | ASCII `AL` (`0x41 0x4C`) |
| 2 | version | `2` |
| 3 | type | see the message types table |
| 4–5 | sequence | u16; the sender increments it for every message sent, wraps from 65535 to 0 |
| 6–7 | payload length | u16; must match the rest of the datagram exactly |

A datagram is valid only if **all** of the following hold:

1. its size is at least 8 bytes,
2. the magic is `AL`,
3. the version is `2` (protocol v1 packets are dropped),
4. the type is known,
5. `payload length <= 900`,
6. `datagram size == 8 + payload length`.

Invalid datagrams are silently dropped. The largest datagram is **908 bytes**
(300 LEDs), which stays below the typical MTU of 1500 bytes, so there is no fragmentation.

## 2. Message types

| Type | Value | Direction |
|---|---|---|
| Frame | `0x01` | client → ESP |
| Command | `0x02` | client → ESP |
| Subscribe | `0x03` | client → ESP |
| Status | `0x81` | ESP → client |

---

## 3. Frame

The colors of all LEDs for one frame.

**Payload:** `N × 3` bytes (R, G, B per LED), `N ≥ 1`, length divisible by 3.
The LED count is derived from the payload length and is not stored separately.

- If `N` is greater than the number of LEDs on the strip, the excess is ignored.
- If `N` is smaller, the remaining LEDs are black.
- Brightness is not part of the frame. The ESP holds it (see `SetBrightness`).
- Frames are accepted only in **Stream** mode and are dropped otherwise.
- The ESP keeps only the newest frame. If frames arrive faster than they can be
  displayed, older ones are discarded. Frames are never retransmitted or acknowledged.

## 4. Command

**Payload** starts with the command byte:

| ID | Command | Arguments | Payload length |
|---|---|---|---|
| 1 | SetPower | `0` or `1` | 2 |
| 2 | SetBrightness | `0–255` | 2 |
| 3 | SetMode | `0` = Static, `1` = Stream | 2 |
| 4 | SetStaticColor | R, G, B | 4 |

Commands with an unknown ID, a wrong length, or an invalid value
(for example `SetPower` with `2`) are dropped.

- **SetPower:** turns the strip on or off (with a fade). It applies to both sources,
  so the strip can be off while a stream is still arriving.
- **SetBrightness:** global brightness, applies to both sources.
- **SetMode:** selects whether frames are accepted. Switching to Stream discards
  earlier frames and starts a new session.
- **SetStaticColor:** sets the static color. It **does not change the mode** and
  does not interrupt a stream in progress. The color is remembered and shown as
  soon as the stream is not active.

Commands are not acknowledged. Verify state through Status messages.

## 5. Subscribe

**Payload:** empty.

Subscribes to Status messages. The ESP sends Status to the sender's address and
port **twice per second** (every 500 ms).

- A subscription expires after **5 s** without a new Subscribe, so send one
  roughly every 2 s.
- At most **4** subscribers can be active at once. When all slots are taken,
  a new subscriber replaces the first one.
- A subscription does not depend on a stream being sent, so power consumption
  can be monitored while the strip is in static mode.

## 6. Status (ESP → client)

**Payload:** 22 bytes.

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | power (`0` or `1`) |
| 1 | u8 | mode (`0` Static, `1` Stream) |
| 2 | u8 | brightness |
| 3 | u8 | flags: bit 0 = the power reading is valid |
| 4 | u16 | voltage, mV |
| 6 | i16 | current, mA |
| 8 | u16 | power, mW |
| 10 | u16 | FPS × 10 (`600` = 60.0) |
| 12 | u32 | total lost frames |
| 16 | u32 | free heap, bytes |
| 20 | i8 | RSSI, dBm (`0` if not connected) |
| 21 | u8 | reserved (sent as `0`, ignored by receivers) |

Notes:

- **Power:** if bit 0 of `flags` is not set (the INA219 is unavailable or the
  reading is older than 2 s), ignore the voltage, current and power fields.
  Current can be negative.
- **FPS:** the rate of valid frames received during the last interval.
- **Lost frames:** computed from gaps in the sequence of the sender that is
  streaming frames. Since every message consumes a sequence number, commands and
  Subscribe messages from the same sender do not create false gaps. A gap larger
  than 1000 is treated as a sender restart and is not counted.
- The `mode` field shows the requested mode, not whether a stream is currently arriving.

---

## 7. Device behavior

### Image source

The strip shows one of two sources:

- **Stream** — when the mode is Stream and frames are arriving (the latest one is under 2 s old).
- **Static color** — in every other case: Static mode, Stream mode before the
  first frame, or a stream that stopped arriving.

When a stream ends (`SetMode(Static)` or 2 s without frames), the strip switches to
the last static color. If frames start arriving again while the mode is Stream,
the stream resumes by itself, with no new command.

Switching between sources goes through black: about 300 ms of fade-out, then about
300 ms of fade-in. Turning on and off (`SetPower`) also uses a fade of about 300 ms.

### State after boot

Static mode, strip on, static color black (the strip is dark), brightness from the
firmware configuration. State is currently not stored in persistent memory.

### Protection

Current limiting lives on the ESP and applies regardless of what the sender transmits.

---

## 8. Recommended client behavior

1. Find the device through `_ambilight._udp` (IP and port come from the service).
2. Send `Subscribe` roughly every 2 s if you display status.
3. Send `SetMode(Stream)` before the first frame.
4. Send frames at the desired rate (60 FPS is enough). Stopping the stream is fine,
   the device falls back to the static color by itself after 2 s.
5. When you stop, send `SetMode(Static)` so the switch happens immediately instead
   of after the timeout.
6. Increment `sequence` for every message, without skipping.

---

## 9. Examples (hexadecimal)

Frame, one LED (`AA BB CC`), sequence `0x0102`:

    41 4C 02 01 02 01 03 00 AA BB CC

Command SetPower(1), sequence 5:

    41 4C 02 02 05 00 02 00 01 01

Command SetStaticColor(255, 105, 15), sequence 6:

    41 4C 02 02 06 00 04 00 04 FF 69 0F

Subscribe, sequence 1:

    41 4C 02 03 01 00 00 00

---

## 10. Versioning

Any change to the format or to the meaning of a field bumps `version`. The device
drops packets of a version it does not know. New message types and new commands do
not require a new version as long as older clients can ignore them, because the
device drops unknown types and commands. `tests/protocol_test.cpp` pins the exact
byte layout on the wire and should be updated together with this document.
