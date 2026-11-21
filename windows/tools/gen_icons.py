#!/usr/bin/env python3
# gen_icons.py — генерирует простые иконки (ico) без внешних библиотек
import struct, sys, os

def make_ico(path, draw):
    # 32x32, 32bpp BGRA
    W = H = 32
    px = [[(0, 0, 0, 0)] * W for _ in range(H)]
    draw(px, W, H)
    # BMP INFO
    hdr = struct.pack('<IiiHHIIiiII', 40, W, H * 2, 1, 32, 0, W * H * 4 + (W // 8) * H, 0, 0, 0, 0)
    xor = b''
    for y in range(H - 1, -1, -1):
        for x in range(W):
            b, g, r, a = px[y][x]
            xor += struct.pack('<BBBB', b, g, r, a)
    andmask = b'\x00' * (((W + 31) // 32) * 4 * H)
    img = hdr + xor + andmask
    icondir = struct.pack('<HHH', 0, 1, 1)
    entry = struct.pack('<BBBBHHII', W, H, 0, 0, 1, 32, len(img), 6 + 16)
    with open(path, 'wb') as f:
        f.write(icondir + entry + img)
    print('written', path)

def installer_icon(px, W, H):
    # синий скруглённый квадрат + белая стрелка вниз
    blue = (37, 99, 235, 255)
    white = (255, 255, 255, 255)
    for y in range(H):
        for x in range(W):
            if 2 <= y < H - 2 and 2 <= x < W - 2:
                corner = (x < 8 and y < 8 and (x - 8) ** 2 + (y - 8) ** 2 > 36) or \
                         (x >= W - 8 and y < 8 and (x - (W - 9)) ** 2 + (y - 8) ** 2 > 36) or \
                         (x < 8 and y >= H - 8 and (x - 8) ** 2 + (y - (H - 9)) ** 2 > 36) or \
                         (x >= W - 8 and y >= H - 8 and (x - (W - 9)) ** 2 + (y - (H - 9)) ** 2 > 36)
                if not corner:
                    px[y][x] = blue
    # стрелка: вертикальная часть
    for y in range(8, 20):
        for x in range(14, 18):
            px[y][x] = white
    # треугольник
    for dy in range(7):
        yy = 19 + dy
        half = dy + 4
        for x in range(16 - half, 16 + half):
            if 0 <= x < W:
                px[yy][x] = white
    # полочка
    for x in range(8, 24):
        px[25][x] = white
        px[26][x] = white

def manager_icon(px, W, H):
    # оранжевый квадрат + белые строки списка
    orange = (234, 88, 12, 255)
    white = (255, 255, 255, 255)
    for y in range(H):
        for x in range(W):
            if 2 <= y < H - 2 and 2 <= x < W - 2:
                corner = (x < 8 and y < 8 and (x - 8) ** 2 + (y - 8) ** 2 > 36) or \
                         (x >= W - 8 and y < 8 and (x - (W - 9)) ** 2 + (y - 8) ** 2 > 36) or \
                         (x < 8 and y >= H - 8 and (x - 8) ** 2 + (y - (H - 9)) ** 2 > 36) or \
                         (x >= W - 8 and y >= H - 8 and (x - (W - 9)) ** 2 + (y - (H - 9)) ** 2 > 36)
                if not corner:
                    px[y][x] = orange
    rows = [(9, 22), (14, 22), (19, 22)]
    for (y, xend) in rows:
        for x in range(9, xend + 1):
            px[y][x] = white
    # квадратик-буллет
    for y in range(8, 11):
        for x in range(5, 8):
            px[y][x] = white
    for y in range(13, 16):
        for x in range(5, 8):
            px[y][x] = white
    for y in range(18, 21):
        for x in range(5, 8):
            px[y][x] = white

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'res'
    os.makedirs(out, exist_ok=True)
    make_ico(os.path.join(out, 'installer.ico'), installer_icon)
    make_ico(os.path.join(out, 'manager.ico'), manager_icon)
    make_ico(os.path.join(out, 'demo.ico'), installer_icon)
