"""夜の村の影の獣。python3 doc/onitaiji/art/build_shadow_beast.py"""
from math import cos, pi, sin
from character_rig import Rig

rig = Rig(dict(ink='161326', fur='32254d', mane='503862', ember='ff452c', fang='ffe9b2'))
ball, sweep = rig.ball, rig.sweep
rig.joint('Root', (0, 0, 0))
rig.joint('Chest', (0, 1.26, 0), 'Root')
rig.bone = 'Chest'
ball('ink', 0, 1.26, 0, .67, .64, 1.37, 18)
ball('fur', 0, 1.52, .58, .79, .81, .77)
for i in range(5):
    z = .8 - .33*i
    h = 2.15 - .12*i
    sweep('mane', [(0,h-.38,z,.36), (0,h,z-.18,.24), (0,h+.41,z-.72,.012)], 7)
rig.joint('Head', (0, 1.86, .96), 'Chest')
rig.bone = 'Head'
ball('ink', 0, 1.91, 1.15, .68, .65, .73, 16)
ball('fur', 0, 1.72, 1.74, .42, .29, .46)
ball('ink', 0, 1.82, 2.13, .24, .15, .12)
for s in (-1, 1):
    sweep('fur', [(s*.41,2.21,1.09,.29), (s*.53,2.56,1,.2), (s*.74,3.09,.65,.008)], 8)
    sweep('ember', [(s*.14,1.99,1.86,.024), (s*.34,2.06,1.76,.089), (s*.58,2.19,1.52,.012)], 9)
    sweep('fang', [(s*.27,1.65,1.98,.074), (s*.26,1.35,1.97,.009)], 7)
    for i in range(3):
        y = 1.68+i*.18
        sweep('mane', [(s*.42,y,1.22,.19), (s*.68,y,.87,.16), (s*1.04,y+.15,.33,.01)], 7)
rig.joint('Tail', (0, 1.45, -1), 'Chest')
rig.bone = 'Tail'
sweep('fur', [(0,1.45,-1,.21),(0,1.45,-1.62,.35),(0,1.91,-2.23,.25),(0,2.4,-2.78,.01)])
for s in (-1, 1):
    for front in (-1, 1):
        x,z = .45*s,.8*front
        leg = f'Leg{s}_{front}'
        rig.joint(leg, (x,1.3,z), 'Chest')
        rig.bone = leg
        sweep('ink', [(x,1.49,z,.29),(x,.78,z-.17,.22),(x,.18,z,.14)])
        ball('fur', x,.17,z+.12,.25,.17,.34)
        for j in (-1,0,1):
            sweep('mane', [(x+.13*j,.16,z+.3,.08),(x+.13*j,.055,z+.55,.006)], 6)

def pose(clip,t,key,turn,move):
    a = t*2*pi
    run = clip == 'Run'
    bite = sin(pi*t)**4 if clip == 'Bite' else 0
    hurt = sin(pi*t) if clip == 'Hit' else 0
    fall = (1-cos(pi*t))/2 if clip == 'Fall' else 0
    move('Chest', 0, (.13 if run else .035)*(1-cos(2*a))-.57*fall, .63*bite-.3*hurt)
    turn('Chest', 8*bite-12*hurt, 0, 85*fall)
    turn('Head', 3*sin(a)+27*bite-18*hurt, 4*sin(a))
    turn('Tail', 9*sin(a), 19*cos(a))
    for s in (-1,1):
        for front in (-1,1):
            phase = a if s == front else a+pi
            leg = f'Leg{s}_{front}'
            turn(leg, 34*sin(phase) if run else -12*bite)
            move(leg, 0, .22*max(0,cos(phase)) if run else 0, 0)

rig.export('ShadowBeast', [('Idle',2.4),('Run',.54),('Bite',.86),('Hit',.42),('Fall',.9)], pose)
