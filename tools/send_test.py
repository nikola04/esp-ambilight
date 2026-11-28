import colorsys, socket, struct, sys, time

HOST = sys.argv[1] if len(sys.argv) > 1 else "ambilight.local"
PORT, COUNT = 4210, 80

addr = (socket.gethostbyname(HOST), PORT)
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
seq = 0

while True:
    t = time.time()
    rgb = bytearray()
    for i in range(COUNT):
        r, g, b = colorsys.hsv_to_rgb((i / COUNT + t * 0.2) % 1, 1, 1)
        rgb += bytes((int(r * 255), int(g * 255), int(b * 255)))
    header = struct.pack("<2sBBHH", b"AL", 1, 60, seq & 0xFFFF, COUNT)
    sock.sendto(header + rgb, addr)
    seq += 1
    time.sleep(1 / 60)