"""景観と足音で共有するローカル座標。変更後はこのスクリプトと該当する景観生成を実行する。"""
from math import sin
from pathlib import Path
import sys

# 長方形は中心 X/Z と全幅・全奥行き、円と楕円は中心と半径。
village_roads = [(0, 3, 5.7, 48), (0, 4, 34, 4.72), (-10, -1, 3.8, 10), (10, -1, 3.8, 10)]
plazas = [(0, z, 5.48) for z in (4, -17, 19)]
shrine = [(side*x, z, 1.32, 1.36) for side in (-1, 1)
          for x, z in [(2.6,-16), (3.7,-17.1), (4.2,-18.5), (4.2,-20), (4.2,-21.5),
                       (4.2,-23), (3.7,-24), (2.5,-24.6), (1.2,-25)]]
trail = [(.24*sin(i), -25-i*1.2, 1.75, 1.6) for i in range(9)]
river_road = [(.68*sin(i*.24), 1.6+i*.87, 2.26, 1.6) for i in range(29)]
bank = (0, -1.6, 39, 4.92)


def header():
    lines = ['// doc/onitaiji/art/ground_paths.py から生成。', '#pragma once',
             '#include "KitCharacter/FootstepSurface.h"', '', 'namespace onitaiji::sound', '{']

    def area(surface, x, z, w, d, ellipse=False):
        values = ', '.join(f'{float(v):.6f}f' for v in (x, z, w, d))
        lines.append(f'    {{"{surface}", {values}, {str(ellipse).lower()}}},')

    lines.append('inline constexpr toy::kit::FootstepArea kVillagePaths[] =')
    lines.append('{')
    for x, z, w, d in village_roads:
        area('Soil', x, z, w/2, d/2)
    for x, z, r in plazas:
        area('Soil', x, z, r, r, True)
    for patch in shrine + trail:
        area('Soil', *patch, True)
    lines.extend(['};', '', 'inline constexpr toy::kit::FootstepArea kRiverPaths[] =', '{'])
    x, z, w, d = bank
    area('Gravel', x, z, w/2, d/2)
    for patch in river_road:
        area('Soil', *patch, True)
    return '\n'.join(lines + ['};', '}', ''])


if __name__ == '__main__':
    path = Path(__file__).resolve().parents[3] / 'Game/OniTaiji/src/Audio/GroundAreas.h'
    if '--check' in sys.argv:
        if header() != path.read_text():
            raise SystemExit('Regenerate GroundAreas.h')
    else:
        path.write_text(header())
