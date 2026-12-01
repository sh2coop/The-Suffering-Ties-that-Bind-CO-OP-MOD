"""Writes scripts/gun/cases.txt: the tests of the mounted guns for tools/matrix.ps1 (every fixed gun, what the players
can do at one, the truck ride of 04a). usage: python scripts/gun/make_cases.py"""
import os

L = {'01b': '01_Harbor/01b_Harbor_Return', '02c': '02_Streets_North/02c_Tunnels_to_Harbor', '03c': '03_Streets_South/03c_Streets',
     '07b': '07_Prison_Industry/07b_Industry', '09A': '09_Slums_Grouphome/09A_Slums_Grouphome', '04a': '04_Streets_East/04a_Truck_Chase',
     '03b': '03_Streets_South/03b_Streets'}
out = ['# tests of the mounted guns (tools/matrix.ps1): every fixed gun, then what the players can do at one, then the truck ride of 04a']


def c(name, lv, sec, s1, s2, vars_, save=''):
    f = [name, L[lv], str(sec), ('scripts/' + s1) if s1 else '', ('scripts/' + s2) if s2 else '', vars_, save]
    out.append(' | '.join(f).replace('/', '\\'))


def base(n, extra=''):
    return 'S2_COOP=1;S2_TEST_FLAGS=1;S2_TEST_SPOT=1500,C0DCDE7E,%d' % n + (';' + extra if extra else '')


# A: every fixed gun
for i, (lv, n) in enumerate([('01b', 0), ('01b', 1), ('02c', 0), ('03c', 0), ('03c', 1), ('03c', 2), ('03c', 3), ('07b', 0), ('09A', 0)]):
    c('a%02d_%s_gun%d' % (i + 1, lv, n), lv, 70, 'gun/p1_hold.txt', 'gun_p2_walk.txt', base(n))
# X, Y: what can be done at a gun, at two guns
for tag, lv, n in [('x', '03c', 1), ('y', '01b', 0)]:
    v = [('onoff', 'gun/p1_onoff.txt', 'gun_p2_walk.txt', ''),
         ('buttons', 'gun/p1_buttons.txt', 'gun_p2_walk.txt', ''),
         ('transform', 'gun/p1_transform.txt', 'gun_p2_walk.txt', 'S2_TEST_METER=1900,1'),
         ('creature', 'gun/p1_creature.txt', 'gun_p2_walk.txt', 'S2_TEST_METER=1200,1'),
         ('fp', 'gun/p1_fp.txt', 'gun_p2_walk.txt', ''),
         ('p1pause', 'gun/p1_pause.txt', 'gun_p2_walk.txt', ''),
         ('p2pause', 'gun/p1_hold.txt', 'gun/p2_pause.txt', ''),
         ('p1killed', 'gun/p1_hold.txt', 'gun_p2_walk.txt', 'S2_COOP_KILL=2200'),
         ('p2down', 'gun/p1_hold.txt', 'gun_p2_walk.txt', 'S2_COOP_HURT2=2200,0'),
         ('p2down_first', 'gun/p1_hold.txt', 'gun_p2_walk.txt', 'S2_COOP_HURT2=1650,0'),
         ('p2uses', 'gun/p1_hold.txt', 'gun/p2_tele_use.txt', ''),
         ('p2fp', 'gun/p1_hold.txt', 'gun/p2_fp.txt', ''),
         ('p2transform', 'gun/p1_hold.txt', 'gun/p2_transform.txt', 'S2_TEST_METER=1900,2'),
         ('p2far', 'gun/p1_hold.txt', 'gun/p2_far.txt', ''),
         ('p2monkey', 'gun/p1_hold.txt', 'gun/p2_monkey.txt', ''),
         ('bothmonkey', 'gun/p1_on_then_monkey.txt', 'gun/p2_monkey.txt', ''),
         ('heap', 'gun/p1_onoff.txt', 'gun/p2_tele_use.txt', 'S2_HEAP_GUARD=12000'),
         ('shake', 'gun/p1_onoff.txt', 'gun/p2_tele_use.txt', 'S2_SHAKE=2,30,400')]
    for k, (nm, s1, s2, ex) in enumerate(v):
        c('%s%02d_%s_%s' % (tag, k + 1, lv, nm), lv, 100 if 'monkey' in nm else 72, s1, s2, base(n, ex))
# T: the truck ride
t = 'S2_COOP=1;S2_TEST_FLAGS=1'
push = 'S2_TEST_SEND=6700,5DE4C0AE,20,190~10800,5DE4C0AE,0,1'
c('t01_ride', '04a', 90, 'cab_gun_p1.txt', 'cab_look_p2.txt', t)
c('t02_p2monkey', '04a', 110, 'cab_gun_p1.txt', 'gun/p2_monkey.txt', t)
c('t03_p1buttons', '04a', 80, 'gun/cab_p1_buttons.txt', 'cab_look_p2.txt', t + ';S2_TEST_METER=1000,3')
c('t04_p2pause', '04a', 70, 'cab_gun_p1.txt', 'gun/cab_p2_pause.txt', t)
c('t05_p1pause', '04a', 70, 'cab_pause_p1.txt', 'cab_look_p2.txt', t)
c('t06_p2teleport', '04a', 75, 'cab_gun_p1.txt', 'gun/cab_p2_tele.txt', t + ';S2_TEST_METER=1000,3')
c('t07_killed3', '04a', 150, '', 'gun/p2_monkey.txt', t + ';S2_COOP_KILL=1500~3200~5200')
c('t08_p2hurt', '04a', 70, 'cab_gun_p1.txt', 'cab_look_p2.txt', t + ';S2_COOP_HURT2=1500,0')
c('t09_nobody', '04a', 150, '', '', t)
c('t10_load', '04a', 100, 'load_newest.txt', 'gun/p2_monkey.txt', t, '315ACD4A9CFC')
c('t11_load_twice', '04a', 120, 'gun/load_twice.txt', 'gun/p2_monkey.txt', t, '315ACD4A9CFC')
c('t12_to_the_end', '04a', 280, 'cab_gun_p1.txt', 'gun/p2_monkey_b.txt', t + ';S2_TEST_GOD=1;' + push)
c('t13_heap', '04a', 120, 'cab_gun_p1.txt', 'gun/p2_monkey.txt', t + ';S2_HEAP_GUARD=12000;S2_COOP_KILL=3200')
c('t14_shake', '04a', 120, 'cab_gun_p1.txt', 'gun/p2_monkey.txt', t + ';S2_SHAKE=2,30,400;S2_COOP_KILL=3200')
c('t15_leave_for_03b', '04a', 90, 'load_newest.txt', 'gun/p2_monkey.txt', t, '23D3CB02DF04')
c('t16_come_from_03b', '03b', 100, 'load_newest.txt', 'gun/p2_monkey.txt', t, '315ACD4A9CFC')
c('t17_end_heap', '04a', 280, 'cab_gun_p1.txt', 'cab_look_p2.txt', t + ';S2_TEST_GOD=1;S2_HEAP_GUARD=12000;' + push)
c('t18_killed_paused', '04a', 100, 'cab_pause_p1.txt', 'gun/cab_p2_pause.txt', t + ';S2_COOP_KILL=1750~2000')
here = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(here, 'cases.txt'), 'w').write('\n'.join(out) + '\n')
print(len(out) - 1, 'cases')
