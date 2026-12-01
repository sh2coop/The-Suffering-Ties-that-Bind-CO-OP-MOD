"""Writes scripts/gun/cases3.txt: third round of the mounted guns' tests (tools/matrix.ps1): menus during the ride,
and the truck driving off without Player 1 (the level's "drive on" pushed at 123 s, which is sometimes a few seconds
after it has reached its dead end): alone, in co-op as version 82 had it, and with the fix.
usage: python scripts/gun/make_cases3.py"""
import os

here = os.path.dirname(os.path.abspath(__file__))
lv = '04_Streets_East\\04a_Truck_Chase'
push = 'S2_TEST_SEND=6700,5DE4C0AE,20,190~10800,5DE4C0AE,0,1'
out = ['# third round of the mounted guns\' tests (tools/matrix.ps1)']
c = lambda name, sec, s1, s2, v: out.append(' | '.join([name, lv, str(sec), s1, s2, v, '']))
for src, dst, tail in [('split_menu.txt', 'cab_p1_options.txt', ['62 START', '66 RT 3']), ('pause_coop.txt', 'cab_p1_coop_page.txt', ['36 RT 3']),
                       ('save_resume.txt', 'cab_p1_save.txt', ['34 RT 3', '40 RT 3'])]:
    body = [l.rstrip('\n') for l in open(os.path.join(here, '..', src))]
    open(os.path.join(here, dst), 'w').write('\n'.join(body + tail) + '\n')
open(os.path.join(here, 'cab_p2_coop_page.txt'), 'w').write('\n'.join(['# the passenger pauses, opens his Co-op page, turns his look round, back, resumes, looks',
     '30 START 0.2', '32 DOWN', '33 DOWN', '34 DOWN', '35.5 A 0.2', '38.5 RIGHT', '41 B 0.2', '43 B 0.2', '45 START 0.2', '47 RSR 2', '50 RSL 3']) + '\n')
t = 'S2_COOP=1;S2_TEST_FLAGS=1'
c('m1_p1_options', 90, 'scripts\\gun\\cab_p1_options.txt', 'scripts\\cab_look_p2.txt', t)
c('m2_p2_coop_page', 80, 'scripts\\cab_gun_p1.txt', 'scripts\\gun\\cab_p2_coop_page.txt', t)
c('m3_p1_saves', 110, 'scripts\\gun\\cab_p1_save.txt', 'scripts\\gun\\p2_monkey.txt', t)
c('m4_p1_coop_page', 80, 'scripts\\gun\\cab_p1_coop_page.txt', 'scripts\\cab_look_p2.txt', t)
for i in range(1, 7): c('s%d_alone_pushed' % i, 200, 'scripts\\cab_gun_p1.txt', '', 'S2_TEST_GOD=1;' + push)
for i in range(1, 7): c('o%d_coop_old_pushed' % i, 200, 'scripts\\cab_gun_p1.txt', 'scripts\\cab_look_p2.txt', t + ';S2_TEST_GOD=1;S2_COOP_OLD_CARRIED=1;' + push)
for i in range(1, 9): c('v%d_coop_fix_pushed' % i, 230, 'scripts\\cab_gun_p1.txt', 'scripts\\cab_look_p2.txt', t + ';S2_TEST_GOD=1;' + push)
open(os.path.join(here, 'cases3.txt'), 'w').write('\n'.join(out) + '\n')
print(len(out) - 1, 'cases')
