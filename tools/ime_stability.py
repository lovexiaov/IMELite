#!/usr/bin/env python3
"""IMELite key coordinate map + rapid adb tap stability test.

Usage:
  python3 tools/ime_stability.py

Preconditions:
  - emulator/device 720x1280, density 320
  - IMELite selected as default IME (script asserts this before every word)
  - cn.lovexiaov.imetest installed, plain-text field focused
"""
import os
import random
import subprocess
import sys
import time

from PIL import Image

IME_ID = 'cn.lovexiaov.lite.ime/.PinyinIME'

# Verified from IMELite screenshot with coordinate grid (720x1280):
# candidates y=682..770, Q y=840, A y=955, Z y=1060, bottom y=1170
KEY_COORDS = {
    'q': (35, 840), 'w': (108, 840), 'e': (180, 840), 'r': (250, 840),
    't': (320, 840), 'y': (390, 840), 'u': (460, 840), 'i': (530, 840),
    'o': (600, 840), 'p': (672, 840),
    'a': (65, 955), 's': (138, 955), 'd': (210, 955), 'f': (285, 955),
    'g': (355, 955), 'h': (430, 955), 'j': (505, 955), 'k': (575, 955),
    'l': (648, 955),
    'z': (140, 1060), 'x': (212, 1060), 'c': (285, 1060), 'v': (355, 1060),
    'b': (430, 1060), 'n': (505, 1060), 'm': (575, 1060),
    'del': (670, 1060), 'space': (320, 1170), 'cn': (520, 1170),
    'tool': (672, 730),
}

WORDS = ['pashenme', 'nihao', 'shenme', 'renrenrenren', 'woxiang',
         'xiexie', 'zhongguo', 'shijie']


def sh(cmd):
    return subprocess.check_output(cmd, shell=True, text=True).strip()


def assert_ime():
    ime = sh('adb shell settings get secure default_input_method')
    if ime != IME_ID:
        raise RuntimeError('Default IME is %s, expected %s' % (ime, IME_ID))
    owner = sh('adb shell dumpsys window windows | grep -A3 "Window .*InputMethod" | grep mOwnerUid || true')
    if owner and 'cn.lovexiaov.lite.ime' not in owner:
        raise RuntimeError('IME window owner mismatch: %s' % owner)


def tap(ch, delay=0.03):
    x, y = KEY_COORDS[ch]
    sh('adb shell input tap %d %d' % (x, y))
    if delay:
        time.sleep(delay)


def key_white_ratio(path):
    im = Image.open(path).convert('RGB')
    total = white = 0
    for y in range(790, 1160, 8):
        for x in range(0, 720, 8):
            c = im.getpixel((x, y))
            total += 1
            if all(v > 235 for v in c):
                white += 1
    return round(100.0 * white / total, 1)


def candidate_ocr(path):
    crop = '/tmp/ime_stability_crop.png'
    Image.open(path).convert('RGB').crop((0, 682, 720, 770)).resize((1440, 176)).save(crop)
    out = sh('tesseract %s stdout -l chi_sim+eng --psm 6 2>/dev/null | head -2' % crop)
    os.remove(crop)
    return out.replace('\n', ' / ')


def main():
    assert_ime()
    crashes_before = int(sh('adb logcat -d -t 2000 | grep -c "FATAL EXCEPTION" || true') or 0)
    print('=== rapid words (30ms/key) ===')
    for word in WORDS:
        assert_ime()
        for ch in word:
            tap(ch)
        time.sleep(0.35)
        shot = '/tmp/ime_stability_%s.png' % word
        sh('android screen capture -o ' + shot)
        print('  %-14s white=%5.1f%%  %s' % (word, key_white_ratio(shot), candidate_ocr(shot)))
    print('=== gap-offset words (+8x/+4y, 30ms/key) ===')
    for word in WORDS:
        assert_ime()
        for _ in range(20):
            sh('adb shell input keyevent 67')
        time.sleep(0.1)
        for ch in word:
            x, y = KEY_COORDS[ch]
            sh('adb shell input tap %d %d' % (x + 8, y + 4))
            time.sleep(0.03)
        time.sleep(0.35)
        shot = '/tmp/ime_stability_gap_%s.png' % word
        sh('android screen capture -o ' + shot)
        print('  %-14s white=%5.1f%%  %s' % (word, key_white_ratio(shot), candidate_ocr(shot)))
    print('=== 200 random fast taps (10ms/key) ===')
    assert_ime()
    random.seed(123)
    ratios = []
    for i in range(200):
        tap(random.choice('abcdefghijklmnopqrstuvwxyz'), 0.01)
        if i % 40 == 39:
            shot = '/tmp/ime_stability_r%d.png' % i
            sh('android screen capture -o ' + shot)
            ratios.append(key_white_ratio(shot))
    print('  white%%', ratios, 'min', min(ratios))
    crashes_after = int(sh('adb logcat -d -t 2000 | grep -c "FATAL EXCEPTION" || true') or 0)
    print('=== crashes ===', crashes_after - crashes_before)
    return 0 if min(ratios) > 50 and crashes_after == crashes_before else 1


if __name__ == '__main__':
    sys.exit(main())
