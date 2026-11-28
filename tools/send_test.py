#!/usr/bin/env python3
import argparse
import colorsys
import socket
import struct
import time

PORT = 4210
MAGIC, VERSION = b"AL", 2
FRAME, COMMAND, SUBSCRIBE, STATUS = 0x01, 0x02, 0x03, 0x81
SET_POWER, SET_BRIGHTNESS, SET_MODE, SET_COLOR = 1, 2, 3, 4
MODE_STATIC, MODE_STREAM = 0, 1


class Link:
    def __init__(self, host):
        self.addr = (socket.gethostbyname(host), PORT)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.seq = 0

    def send(self, msg_type, payload=b""):
        header = struct.pack("<2sBBHH", MAGIC, VERSION, msg_type, self.seq & 0xFFFF, len(payload))
        self.sock.sendto(header + payload, self.addr)
        self.seq += 1

    def command(self, cmd_id, *args):
        self.send(COMMAND, bytes((cmd_id, *args)))


def parse_status(data):
    magic, version, msg_type, _seq, length = struct.unpack_from("<2sBBHH", data)
    if magic != MAGIC or version != VERSION or msg_type != STATUS or length != 22 or len(data) != 8 + 22:
        return None
    (on, mode, brightness, flags, mv, ma, mw, fps10, lost, heap, rssi) = struct.unpack_from(
        "<BBBBHhHHIIb", data, 8
    )
    return dict(on=on, mode=mode, brightness=brightness, power_valid=bool(flags & 1),
                volts=mv / 1000, amps=ma / 1000, watts=mw / 1000, fps=fps10 / 10,
                lost=lost, heap=heap, rssi=rssi)


def rainbow(link, leds, fps):
    link.command(SET_MODE, MODE_STREAM)
    try:
        while True:
            t = time.time()
            rgb = bytearray()
            for i in range(leds):
                r, g, b = colorsys.hsv_to_rgb((i / leds + t * 0.2) % 1, 1, 1)
                rgb += bytes((int(r * 255), int(g * 255), int(b * 255)))
            link.send(FRAME, bytes(rgb))
            time.sleep(1 / fps)
    finally:
        link.command(SET_MODE, MODE_STATIC)


def watch_status(link):
    link.sock.settimeout(0.2)
    last_subscribe = 0.0
    while True:
        if time.time() - last_subscribe > 2:
            link.send(SUBSCRIBE)
            last_subscribe = time.time()
        try:
            data, _ = link.sock.recvfrom(2048)
        except socket.timeout:
            continue
        s = parse_status(data)
        if s:
            print(f"{'ON ' if s['on'] else 'OFF'} mode={s['mode']} br={s['brightness']:3d} "
                  f"{s['volts']:.2f} V {s['amps']:.3f} A {s['watts']:.2f} W "
                  f"fps={s['fps']:.1f} lost={s['lost']} heap={s['heap']} rssi={s['rssi']}")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--host", default="ambilight.local")
    p.add_argument("--leds", type=int, default=80)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("rainbow")
    sub.add_parser("status")
    sub.add_parser("on")
    sub.add_parser("off")
    sub.add_parser("static").add_argument("rgb", type=int, nargs=3, metavar=("R", "G", "B"))
    sub.add_parser("brightness").add_argument("value", type=int)
    args = p.parse_args()

    link = Link(args.host)
    if args.cmd == "rainbow":
        rainbow(link, args.leds, 60)
    elif args.cmd == "status":
        watch_status(link)
    elif args.cmd == "on":
        link.command(SET_POWER, 1)
    elif args.cmd == "off":
        link.command(SET_POWER, 0)
    elif args.cmd == "static":
        link.command(SET_COLOR, *args.rgb)
    elif args.cmd == "brightness":
        link.command(SET_BRIGHTNESS, args.value)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass