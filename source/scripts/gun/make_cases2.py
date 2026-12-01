"""Writes scripts/gun/cases2.txt: the second round of the mounted guns' tests (tools/matrix.ps1): the first round's
cases whose button came before the test had put Player 1 at the gun, Player 2 alone at a gun, the fixed guns of the
truck level on foot after the ride, the ride's dead end without a push, a level's exit from a gun.
usage: python scripts/gun/make_cases2.py"""
import os

here = os.path.dirname(os.path.abspath(__file__))
L = {'01b': '01_Harbor/01b_Harbor_Return', '02c': '02_Streets_North/02c_Tunnels_to_Harbor', '03c': '03_Streets_South/03c_Streets',
     '07b': '07_Prison_Industry/07b_Industry', '09A': '09_Slums_Grouphome/09A_Slums_Grouphome', '04a': '04_Streets_East/04a_Truck_Chase'}
out = ['# second round of the mounted guns\' tests (tools/matrix.ps1)']


def c(name, lv, sec, s1, s2, vars_, save=''):
    f = [name, L[lv], str(sec), ('scripts/' + s1) if s1 else '', ('scripts/' + s2) if s2 else '', vars_, save]
    out.append(' | '.join(f).replace('/', '\\'))


def shifted(src, dst, by, head=None):
    """a pad script with every time moved by so many seconds"""
    lines = []
    for line in open(os.path.join(here, '..', src)):
        p = line.split()
        if not p or line.startswith('#'): continue
        lines.append(' '.join(['%.2f' % (float(p[0]) + by)] + p[1:]))
    open(os.path.join(here, dst), 'w').write('\n'.join((head or []) + lines) + '\n')


shifted('gun/p1_hold.txt', 'p1_hold_late.txt', 6)
shifted('gun/p1_pause.txt', 'p1_pause_late.txt', 6)
shifted('gun/p2_pause.txt', 'p2_pause_late.txt', 6)
open(os.path.join(here, 'p2_x_at_gun.txt'), 'w').write('\n'.join(['# Player 2, put at a gun, tries it', '46 X 0.3', '48 X 0.3', '50 X 0.8', '52 RT 1', '54 X 0.3', '56 LS 1', '58 X 0.3']) + '\n')
# the ride's gun, then on foot: X at the gun the test puts Player 1 at
ride = [l.rstrip('\n') for l in open(os.path.join(here, '..', 'cab_gun_p1.txt')) if l[0] != '#' and float(l.split()[0]) < 215]
open(os.path.join(here, 'p1_ride_then_gun.txt'), 'w').write('\n'.join(ride + ['272 X 0.3', '275 RT 3', '279 RSR 1', '281 RT 3', '286 X 0.3', '288 LS 2', '291 X 0.3', '293 RT 3']) + '\n')
open(os.path.join(here, 'p2_after_ride.txt'), 'w').write('\n'.join(['30 RSR 2', '60 RSL 3', '255 LS 2', '258 RT 1', '274 LS 2', '277 RSR 1', '279 RT 2', '283 LSD 2', '287 X 0.3', '290 LS 2']) + '\n')

late = lambda n, extra='': 'S2_COOP=1;S2_TEST_FLAGS=1;S2_TEST_SPOT=1500,C0DCDE7E,%d' % n + (';' + extra if extra else '')
c('r01_01b_gun0', '01b', 78, 'gun/p1_hold_late.txt', 'gun_p2_walk.txt', late(0))
c('r02_01b_gun1', '01b', 78, 'gun/p1_hold_late.txt', 'gun_p2_walk.txt', late(1))
c('r03_02c_gun0', '02c', 78, 'gun/p1_hold_late.txt', 'gun_p2_walk.txt', late(0))
c('r04_03c_gun0', '03c', 78, 'gun/p1_hold_late.txt', 'gun_p2_walk.txt', late(0))
c('r05_03c_gun1', '03c', 78, 'gun/p1_hold_late.txt', 'gun_p2_walk.txt', late(1))
c('r06_01b_p1pause', '01b', 78, 'gun/p1_pause_late.txt', 'gun_p2_walk.txt', late(0))
c('r07_01b_p2pause', '01b', 78, 'gun/p1_hold_late.txt', 'gun/p2_pause_late.txt', late(0))
c('r08_01b_p2monkey', '01b', 100, 'gun/p1_hold_late.txt', 'gun/p2_monkey.txt', late(0))
# Player 2 alone at a gun
for i, (lv, n) in enumerate([('03c', 1), ('01b', 0), ('02c', 0), ('07b', 0), ('09A', 0)]):
    c('p%02d_%s_p2_alone' % (i + 1, lv), lv, 66, '', 'gun/p2_x_at_gun.txt', 'S2_COOP=1;S2_TEST_FLAGS=1;S2_TEST_SPOT=1500,C0DCDE7E,%d,2' % n)
# the truck level's other guns, on foot after the ride
push = 'S2_TEST_SEND=6700,5DE4C0AE,20,190~10800,5DE4C0AE,0,1'
t = 'S2_COOP=1;S2_TEST_FLAGS=1'
for n in (1, 2, 3, 4, 5):
    c('f%d_04a_gun%d_on_foot' % (n, n), '04a', 300, 'gun/p1_ride_then_gun.txt', 'gun/p2_after_ride.txt', t + ';S2_TEST_GOD=1;' + push + ';S2_TEST_SPOT=15000,C0DCDE7E,%d' % n)
# the dead end as the game has it (three deaths), nothing pushed
c('n1_04a_dead_end', '04a', 300, 'cab_gun_p1.txt', 'cab_look_p2.txt', t + ';S2_TEST_GOD=1')
c('n2_04a_dead_end_monkey', '04a', 300, 'cab_gun_p1.txt', 'gun/p2_monkey_b.txt', t + ';S2_TEST_GOD=1')
# the level's exit set off from a gun, and killed after the ride's checkpoint
c('e1_04a_exit_on_ride', '04a', 120, 'cab_gun_p1.txt', 'gun/p2_monkey.txt', t + ';S2_COOP_EXIT=2400')
c('e2_03c_exit_on_gun', '03c', 110, 'gun/p1_hold_late.txt', 'gun/p2_monkey.txt', late(1, 'S2_COOP_EXIT=2500'))
c('k1_04a_killed_late', '04a', 220, 'cab_gun_p1.txt', 'gun/p2_monkey_b.txt', t + ';' + push + ';S2_COOP_KILL=8400~10200')
open(os.path.join(here, 'cases2.txt'), 'w').write('\n'.join(out) + '\n')
print(len(out) - 1, 'cases')
