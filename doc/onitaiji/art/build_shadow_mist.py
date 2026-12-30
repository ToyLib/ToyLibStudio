"""影の霧のビルボード用テクスチャを生成。Python 3、外部依存なし。"""
from math import cos, exp, hypot, sin
from pathlib import Path
from struct import pack
from zlib import compress, crc32


def chunk(tag, data):
    return pack('>I', len(data)) + tag + data + pack('>I', crc32(tag + data))


def cloud(x, y):
    # 大きくうねる輪郭に細かい筋を重ね、中心は墨色、薄い縁だけを藤色にする。
    y *= 1.26
    u = x + .085*sin(6*y + 2*x) + .034*sin(15*y - 3*x)
    v = y + .092*cos(7*x - y) + .035*cos(17*x + 5*y)
    r = hypot(u, v) + .04*sin(20*u + 6*v)*cos(13*v) + .018*sin(41*v - 8*u)
    a = min(1, max(0, (.86-r)/.45))
    rim = exp(-((r-.61)/.19)**2) * (.78 + .22*cos(7*u + 5*v))
    return bytes((int(16+113*rim), int(10+89*rim), int(32+172*rim), int(231*a*a*(3-2*a))))


size = 256
rows = bytearray()
for j in range(size):
    rows.append(0)
    for i in range(size):
        rows.extend(cloud((2*i+1)/size-1, (2*j+1)/size-1))
path = Path(__file__).resolve().parents[3]/'Game/OniTaiji/KitGear/Textures/Field/ShadowMist.png'
path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0))
                 + chunk(b'IDAT', compress(rows, 9)) + chunk(b'IEND', b''))
