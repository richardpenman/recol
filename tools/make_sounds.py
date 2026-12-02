"""The asset pack's sound effects, synthesized: make_sounds.py [write] | check | list

write: each of the game's sound effects (its sound commands 0x40-0x5d) to
assets/sound/effects/NN.wav and two short pieces of music (0x8024, 0x8025) to
assets/sound/music/NNNN.wav, NN the command in upper-case hexadecimal: the names the files'
sound driver looks for (src/game/files_driver.c, docs/ASSETS.md "Music and sound effects").
check: the files are what this script makes (nothing written).
list: the commands, what the game plays each for and how long each is.

Every sound is made here from noise and sine waves (no recording): filtered noise for shots,
cannon, fire, splashes and hooves, damped resonances for hammers, bells and blades, sawtooth
voices through vowel filters for cries and cheers. The noise comes from fixed seeds and the WAV
files carry no date, so the output is the same on every run. Effects are 8-bit mono PCM WAV at
11,025 Hz (the size of the original's own digitized sounds), the music 16-bit mono at 11,025 Hz.

What each command is for comes from the game's callers of sound_command (src/game/combat_attack.c,
combat_losses.c, colony_turn.c, colony_screen.c, unit_actions.c, unit_try_move.c,
natives_visit.c, europe_screen_input.c, europe_screen_market.c, orders.h, closing.c). The
files are CC0 (assets/LICENSE.md)."""
import argparse
import math
import os
import struct
import sys

import numpy as np

SR = 11025
ASSETS = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets'))
NYQUIST = SR / 2


# ---- building blocks ----

def n_of(seconds):
    return int(round(seconds * SR))


def times(n):
    return np.arange(n) / SR


def peak(x):
    m = float(np.max(np.abs(x))) if len(x) else 0.0
    return x / m if m > 0 else x


class Rng:
    """Uniform noise from a fixed seed (PCG64's doubles: the same stream on every platform)."""

    def __init__(self, seed):
        self.g = np.random.Generator(np.random.PCG64(seed))

    def noise(self, n):
        return self.g.random(n) * 2 - 1

    def uniform(self, lo, hi):
        return lo + (hi - lo) * float(self.g.random())


def lowpass(x, fc):
    """One pole."""
    a = math.exp(-2 * math.pi * fc / SR)
    b = 1 - a
    out, s = [], 0.0
    for v in x.tolist():
        s = b * v + a * s
        out.append(s)
    return np.array(out)


def highpass(x, fc):
    return x - lowpass(x, fc)


def biquad(x, b0, b1, b2, a1, a2):
    out = []
    x1 = x2 = y1 = y2 = 0.0
    for v in x.tolist():
        y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, v, y1, y
        out.append(y)
    return np.array(out)


def bandpass(x, f, q):
    """RBJ's band-pass, 0 dB at the centre."""
    w = 2 * math.pi * min(f, NYQUIST * 0.95) / SR
    alpha = math.sin(w) / (2 * q)
    a0 = 1 + alpha
    return biquad(x, alpha / a0, 0.0, -alpha / a0, -2 * math.cos(w) / a0, (1 - alpha) / a0)


def sweep_bandpass(x, freqs, q):
    """A band-pass whose centre follows freqs (one per sample)."""
    out = []
    x1 = x2 = y1 = y2 = 0.0
    for v, f in zip(x.tolist(), freqs.tolist()):
        w = 2 * math.pi * min(f, NYQUIST * 0.95) / SR
        alpha = math.sin(w) / (2 * q)
        a0 = 1 + alpha
        y = (alpha * v - alpha * x2 + 2 * math.cos(w) * y1 - (1 - alpha) * y2) / a0
        x2, x1, y2, y1 = x1, v, y1, y
        out.append(y)
    return np.array(out)


def ring(n, f, decay, amp=1.0):
    """A damped sine (a struck resonance)."""
    t = times(n)
    return amp * np.sin(2 * math.pi * f * t) * np.exp(-t / decay)


def tone(freqs):
    """A sine following freqs (one per sample)."""
    return np.sin(2 * math.pi * np.cumsum(freqs) / SR)


def saw(freqs, brightness=1.0):
    """A band-limited sawtooth following freqs: its harmonics below the Nyquist frequency."""
    phase = 2 * math.pi * np.cumsum(freqs) / SR
    top = float(np.max(freqs))
    out = np.zeros(len(freqs))
    k = 1
    while k * top < NYQUIST * 0.9 and k <= 40:
        out += np.sin(k * phase) / k ** brightness
        k += 1
    return out


def env_ad(n, attack, decay):
    t = times(n)
    e = np.exp(-np.maximum(t - attack, 0) / decay)
    if attack > 0:
        e = np.where(t < attack, t / attack, e)
    return e


def env_hold(n, attack, release):
    """Up over `attack`, held, down over the last `release` seconds."""
    t = times(n)
    length = n / SR
    e = np.ones(n)
    if attack > 0:
        e = np.minimum(e, t / attack)
    if release > 0:
        e = np.minimum(e, np.maximum(length - t, 0) / release)
    return e


def place(length, *parts):
    """Mixes (start seconds, sound, gain) into `length` seconds (what runs past is cut)."""
    out = np.zeros(n_of(length))
    for start, sound, gain in parts:
        at = max(n_of(start), 0)
        if at >= len(out):
            continue
        piece = sound[:len(out) - at]
        out[at:at + len(piece)] += gain * piece
    return out


def finish(x, level=0.9):
    """Peak at `level`, a short fade at each end (no click)."""
    x = peak(x) * level
    fade = min(n_of(0.03), len(x) // 4)
    x[-fade:] *= np.linspace(1, 0, fade)
    x[:n_of(0.002)] *= np.linspace(0, 1, n_of(0.002))
    return x


# ---- sounds ----

def gunshot(r, body=180, length=0.5):
    n = n_of(length)
    t = times(n)
    crack = peak(highpass(r.noise(n), 1500)) * np.exp(-t / 0.006)
    boom = peak(lowpass(lowpass(r.noise(n), body), body)) * np.exp(-t / 0.07)
    tail = peak(lowpass(r.noise(n), 900)) * np.exp(-t / 0.14)
    return peak(crack + 1.1 * boom + 0.35 * tail)


def cannon(r, deep=1.0, length=1.4):
    n = n_of(length)
    t = times(n)
    thump = tone(48 / deep + 70 * np.exp(-t / 0.05)) * np.exp(-t / 0.28)
    roar = peak(lowpass(lowpass(r.noise(n), 260 / deep), 260 / deep)) * np.exp(-t / 0.3)
    crack = peak(highpass(r.noise(n), 1200)) * np.exp(-t / 0.012)
    rumble = peak(lowpass(lowpass(r.noise(n), 110), 110)) * np.exp(-t / 0.6)
    return peak(0.9 * thump + 0.9 * roar + 0.5 * crack + 0.45 * rumble)


def explosion(r, length=1.6):
    n = n_of(length)
    t = times(n)
    roar = peak(lowpass(lowpass(r.noise(n), 400), 300)) * env_ad(n, 0.01, 0.45)
    low = tone(40 + 50 * np.exp(-t / 0.08)) * np.exp(-t / 0.5)
    debris = np.zeros(n)
    for _ in range(40):
        at = r.uniform(0.05, length * 0.7)
        size = r.uniform(0.002, 0.01)
        m = n_of(size * 6)
        bit = highpass(r.noise(m), 800) * np.exp(-times(m) / size)
        debris += place(length, (at, bit, r.uniform(0.1, 0.5) * math.exp(-at / 0.5)))
    return peak(roar + 0.7 * low + 0.6 * debris)


def drum(r, pitch=90, decay=0.2, length=0.5):
    n = n_of(length)
    t = times(n)
    skin = tone(pitch + pitch * 0.8 * np.exp(-t / 0.03)) * np.exp(-t / decay)
    slap = peak(lowpass(r.noise(n), 2000)) * np.exp(-t / 0.008)
    return peak(skin + 0.3 * slap)


def snare(r, length=0.25):
    n = n_of(length)
    t = times(n)
    rattle = peak(lowpass(highpass(r.noise(n), 1200), 4500)) * np.exp(-t / 0.05)
    head = tone(np.full(n, 190.0)) * np.exp(-t / 0.035)
    return peak(rattle + 0.6 * head)


def hoof(r, length=0.12):
    n = n_of(length)
    t = times(n)
    knock = peak(bandpass(r.noise(n), r.uniform(600, 900), 2.0)) * np.exp(-t / 0.012)
    thud = ring(n, r.uniform(300, 380), 0.02)
    return peak(knock + 0.6 * thud)


def gallop(r, length, stride=0.34, lead=0.0):
    """A horse's canter: three beats and a pause per stride."""
    parts = []
    at = lead
    while at < length:
        for k, off in enumerate((0.0, 0.075, 0.15)):
            parts.append((at + off + r.uniform(-0.008, 0.008), hoof(r), (0.7, 0.8, 1.0)[k] * r.uniform(0.8, 1.0)))
        at += stride * r.uniform(0.97, 1.03)
    return place(length, *parts)


def walk(r, length, step=0.26):
    parts = []
    at = 0.0
    while at < length:
        parts.append((at, hoof(r), r.uniform(0.5, 0.8)))
        at += step * r.uniform(0.9, 1.1)
    return place(length, *parts)


def blade(r, length=0.5):
    """Steel on steel: inharmonic ringing and a scrape."""
    n = n_of(length)
    t = times(n)
    out = np.zeros(n)
    for f, d, a in ((1870, 0.30, 1.0), (2730, 0.22, 0.8), (3510, 0.16, 0.6), (4420, 0.10, 0.5), (1210, 0.25, 0.4)):
        out += ring(n, f * r.uniform(0.98, 1.02), d, a)
    scrape = peak(bandpass(r.noise(n), 3000, 1.5)) * env_ad(n, 0.002, 0.04)
    return peak(out + 0.8 * scrape)


def hammer(r, length=0.35, metal=1.0):
    """A hammer on a nail in wood."""
    n = n_of(length)
    t = times(n)
    click = peak(highpass(r.noise(n), 2000)) * np.exp(-t / 0.003)
    nail = ring(n, 1250 * metal, 0.07) + ring(n, 2310 * metal, 0.05, 0.6) + ring(n, 3720 * metal, 0.03, 0.4)
    wood = ring(n, 280, 0.03, 1.2) + peak(lowpass(r.noise(n), 700)) * np.exp(-t / 0.02)
    return peak(click + 0.5 * nail + wood)


BELL_PARTIALS = ((0.5, 0.55, 1.6), (1.0, 1.0, 1.2), (1.19, 0.5, 0.9), (1.5, 0.35, 0.7), (2.0, 0.35, 0.55),
                 (2.52, 0.22, 0.4), (3.0, 0.18, 0.3))


def bell(r, f, length, sustain=1.0):
    n = n_of(length)
    out = np.zeros(n)
    for ratio, amp, decay in BELL_PARTIALS:
        if f * ratio < NYQUIST * 0.9:
            out += ring(n, f * ratio * r.uniform(0.998, 1.002), decay * sustain, amp)
    strike = peak(highpass(r.noise(n), 1500)) * np.exp(-times(n) / 0.004)
    return peak(out + 0.3 * strike)


def voice(r, f0, vowel, breath=0.08, brightness=1.0):
    """A sawtooth voice at f0 (one per sample) through the vowel's formants."""
    src = saw(f0, brightness) + breath * r.noise(len(f0))
    out = np.zeros(len(f0))
    for f, q, g in VOWELS[vowel]:
        out += g * bandpass(src, f, q)
    return peak(out)


VOWELS = {
    'a': ((750, 5, 1.0), (1180, 6, 0.6), (2500, 8, 0.25)),
    'i': ((330, 5, 1.0), (2100, 8, 0.5), (2800, 9, 0.3)),
    'o': ((480, 5, 1.0), (850, 6, 0.6), (2500, 8, 0.15)),
}


def whoop(r, length=1.0, base=330.0):
    """A war cry: a high voice trilling (the pitch flicked up and down several times a second)."""
    n = n_of(length)
    t = times(n)
    rate = r.uniform(6.5, 8.0)
    trill = 0.5 + 0.5 * np.sign(np.sin(2 * math.pi * rate * t))
    trill = lowpass(trill, 40)
    rise = np.minimum(t / 0.08, 1.0)
    fall = np.where(t > length - 0.2, (t - (length - 0.2)) / 0.2, 0.0)
    f0 = base * (0.8 + 0.2 * rise) * (1 + 0.28 * trill) * (1 - 0.3 * fall)
    tongue = 0.65 + 0.35 * lowpass(0.5 + 0.5 * np.sign(np.sin(2 * math.pi * rate * t + 1.0)), 60)
    return peak(voice(r, f0, 'i', breath=0.12) * tongue * env_hold(n, 0.04, 0.15))


def war_cries(r, length, voices=3):
    parts = []
    for k in range(voices):
        start = r.uniform(0.0, 0.18) if k else 0.0
        parts.append((start, whoop(r, length - start - r.uniform(0, 0.1), r.uniform(280, 380)), r.uniform(0.7, 1.0)))
    return peak(place(length, *parts))


def cry(r, length=0.7):
    """A shout falling away."""
    n = n_of(length)
    t = times(n)
    f0 = 300 * np.exp(-t / 0.9) + 90
    return peak(voice(r, f0, 'a', breath=0.15) * env_ad(n, 0.03, 0.25))


def crowd(r, length, voices=14, vowel='a'):
    """A cheer: many voices rising to a shout ("hurrah"), and the hiss of a crowd."""
    n = n_of(length)
    t = times(n)
    out = np.zeros(n)
    for _ in range(voices):
        start = r.uniform(0.0, 0.2)
        base = r.uniform(120, 260)
        wobble = r.uniform(3.0, 6.0)
        f0 = base * (0.75 + 0.25 * np.minimum(np.maximum(t - start, 0) / 0.25, 1.0)) * \
            (1 + 0.04 * np.sin(2 * math.pi * wobble * t + r.uniform(0, 6)))
        v = voice(r, f0, vowel, breath=0.2, brightness=r.uniform(0.9, 1.3))
        gate = np.clip((t - start) / 0.06, 0, 1)
        out += r.uniform(0.5, 1.0) * v * gate
    hiss = peak(bandpass(r.noise(n), 1500, 0.8))
    return peak((peak(out) + 0.06 * hiss) * env_hold(n, 0.12, length * 0.4))


def crash(r, length=0.8, density=26):
    """Timbers breaking: knocks and cracks thinning out."""
    parts = []
    first = n_of(0.2)
    parts.append((0.0, peak(lowpass(r.noise(first), 400)) * np.exp(-times(first) / 0.05), 1.0))
    for _ in range(density):
        at = (r.uniform(0, 1) ** 2) * length * 0.75
        m = n_of(0.12)
        hit = peak(lowpass(r.noise(m), r.uniform(700, 2500))) * np.exp(-times(m) / r.uniform(0.008, 0.03))
        hit += 0.5 * ring(m, r.uniform(200, 900), 0.04)
        parts.append((at, peak(hit), r.uniform(0.3, 0.9) * (1 - at / length)))
    return peak(place(length, *parts))


def fire(r, length):
    """A blaze: a low roar and crackles."""
    n = n_of(length)
    roar = peak(lowpass(lowpass(r.noise(n), 300), 300))
    roar *= 0.7 + 0.3 * peak(lowpass(r.noise(n), 3))
    pops = []
    for _ in range(int(length * 45)):
        m = n_of(0.02)
        pop = highpass(r.noise(m), 1500) * np.exp(-times(m) / r.uniform(0.001, 0.004))
        pops.append((r.uniform(0, length), peak(pop), r.uniform(0.15, 0.8)))
    return peak(0.8 * roar + place(length, *pops)) * env_hold(n, 0.15, length * 0.4)


def splash(r, length=0.6):
    n = n_of(length)
    t = times(n)
    sweep = 2600 * np.exp(-t / 0.18) + 450
    water = peak(sweep_bandpass(r.noise(n), sweep, 1.2)) * env_ad(n, 0.006, 0.18)
    plop = tone(140 + 80 * np.exp(-t / 0.02)) * np.exp(-t / 0.05)
    return peak(water + 0.5 * plop + 0.4 * bubbles(r, length, 4, start=0.1))


def bubbles(r, length, count, start=0.0, low=300, high=900):
    parts = []
    for _ in range(count):
        size = r.uniform(0.02, 0.06)
        m = n_of(size * 3)
        f = r.uniform(low, high)
        b = tone(f * (1 + 2.5 * times(m) / (size * 3))) * np.exp(-times(m) / size)
        parts.append((r.uniform(start, length * 0.9), b, r.uniform(0.3, 1.0)))
    return place(length, *parts)


def creak(r, length, base=70.0, centre=600.0):
    """Wood straining: a slow, rough buzz."""
    n = n_of(length)
    t = times(n)
    f0 = base + 0.25 * base * np.sin(2 * math.pi * 0.7 * t) + 0.1 * base * peak(lowpass(r.noise(n), 4))
    grind = saw(f0) * (0.6 + 0.4 * (np.sin(2 * math.pi * 11 * t) > 0))
    return peak(bandpass(grind, centre, 3) + 0.5 * bandpass(grind, centre * 2.1, 4))


def squeak(r, length=0.18):
    n = n_of(length)
    t = times(n)
    f = r.uniform(700, 950) * (1 + 0.15 * t / length) * (1 + 0.02 * np.sin(2 * math.pi * 35 * t))
    return peak(saw(f, 1.6) * np.sin(math.pi * t / length))


def whistle(r, length=0.6, low=1100, high=2800):
    n = n_of(length)
    t = times(n)
    f = low + (high - low) * (t / length) ** 1.5
    hiss = peak(highpass(r.noise(n), 2500))
    return peak((tone(f) + 0.25 * hiss) * np.minimum(t / length * 1.5, 1.0))


def crackle(r, length, count=60):
    parts = []
    for _ in range(count):
        at = (r.uniform(0, 1) ** 1.6) * length * 0.9
        m = n_of(0.03)
        pop = peak(highpass(r.noise(m), 2000)) * np.exp(-times(m) / r.uniform(0.0015, 0.005))
        parts.append((at, pop, r.uniform(0.2, 1.0) * (1 - 0.7 * at / length)))
    return peak(place(length, *parts))


def neigh(r, length=0.95):
    """A horse's whinny: a high, shaking cry falling away, then a snort."""
    n = n_of(length)
    t = times(n)
    contour = np.where(t < 0.08, 600 + 4000 * t, 920 * np.exp(-(t - 0.08) / 0.9))
    shake = 1 + 0.09 * np.sin(2 * math.pi * 13 * t) * np.minimum(t / 0.2, 1)
    f0 = np.maximum(contour, 380) * shake
    src = saw(f0, 1.3) + 0.3 * r.noise(n)
    cry_ = peak(bandpass(src, 1400, 3) + 0.7 * bandpass(src, 2400, 4) + 0.4 * bandpass(src, 700, 3))
    cry_ *= env_hold(n, 0.05, 0.3) * (0.75 + 0.25 * np.sin(2 * math.pi * 13 * t))
    m = n_of(0.25)
    snort = peak(bandpass(r.noise(m), 500, 1.2)) * env_ad(m, 0.02, 0.06)
    return peak(place(length + 0.25, (0, cry_, 1.0), (length - 0.05, snort, 0.6)))


def organ_note(f, length):
    n = n_of(length)
    t = times(n)
    out = np.zeros(n)
    for k, a in ((1, 1.0), (2, 0.55), (3, 0.3), (4, 0.22), (6, 0.1), (8, 0.06)):
        if f * k < NYQUIST * 0.9:
            out += a * np.sin(2 * math.pi * f * k * t)
    return out * env_hold(n, 0.04, 0.12)


def fife_note(r, f, length):
    n = n_of(length)
    t = times(n)
    vib = 1 + 0.006 * np.sin(2 * math.pi * 5.5 * t) * np.minimum(t / 0.15, 1)
    ph = 2 * math.pi * np.cumsum(f * vib) / SR
    body = np.sin(ph) + 0.25 * np.sin(2 * ph) + (0.08 * np.sin(3 * ph) if 3 * f < NYQUIST * 0.9 else 0)
    breath = 0.06 * peak(bandpass(r.noise(n), min(f * 2, 4500), 2))
    return (body + breath) * env_hold(n, 0.02, 0.04)


def brass_note(f, length):
    n = n_of(length)
    t = times(n)
    bright = np.minimum(t / 0.05, 1.0)
    out = np.zeros(n)
    k = 1
    while f * k < NYQUIST * 0.9:
        out += np.sin(2 * math.pi * f * k * t) / k * (bright if k > 2 else 1.0)
        k += 1
    return out * env_hold(n, 0.025, 0.05)


def note(name):
    """'C4', 'F#5' etc. to Hz."""
    steps = {'C': -9, 'D': -7, 'E': -5, 'F': -4, 'G': -2, 'A': 0, 'B': 2}
    sharp = 1 if '#' in name else 0
    return 440.0 * 2 ** ((steps[name[0]] + sharp + 12 * (int(name[-1]) - 4)) / 12)


# ---- the game's sound commands ----

SOUNDS = {}


def sound(code, use, made):
    def register(fn):
        SOUNDS[code] = (use, made, fn)
        return fn
    return register


@sound(0x40, 'muskets: a fight of soldiers and colonists, or its victory in the open', 'two musket shots')
def s40(r):
    return finish(place(0.7, (0, gunshot(r), 1.0), (0.17, gunshot(r, 160), 0.75)))


@sound(0x41, 'a fight where a side is stronger than a soldier (veterans, Continentals, regulars)',
       'a ragged volley of six muskets')
def s41(r):
    parts = [(r.uniform(0, 0.35) if k else 0, gunshot(r, r.uniform(140, 220)), r.uniform(0.55, 1.0)) for k in range(6)]
    return finish(place(1.0, *parts))


@sound(0x42, 'a fight with artillery or a ship', 'a cannon shot')
def s42(r):
    return finish(place(1.3, (0, cannon(r), 1.0)), 0.95)


@sound(0x43, 'the victory of a ship or artillery', 'a cannon shot and an explosion with debris')
def s43(r):
    return finish(place(1.9, (0, cannon(r, length=1.0), 0.8), (0.3, explosion(r), 1.0)), 0.95)


@sound(0x44, "a ship's raid won (the game never plays it: only natives raid)", 'a broadside: four cannon')
def s44(r):
    parts = [(at, cannon(r, r.uniform(0.9, 1.2)), g) for at, g in ((0, 1.0), (0.2, 0.8), (0.37, 0.9), (0.6, 0.7))]
    return finish(place(2.0, *parts), 0.95)


@sound(0x45, "the natives' raid on a colony won", 'war cries and fast drums')
def s45(r):
    drums = [(k * 0.16, drum(r, 100, 0.15), 0.8 if k % 2 else 1.0) for k in range(8)]
    return finish(place(1.5, (0, war_cries(r, 1.4, 3), 1.0), *[(a, d, 0.6 * g) for a, d, g in drums]))


@sound(0x46, 'not played by the game', 'a bugle call')
def s46(r):
    seq = (('G4', 0.14), ('C5', 0.14), ('E5', 0.14), ('G5', 0.42))
    parts, at = [], 0.0
    for name, d in seq:
        parts.append((at, brass_note(note(name), d), 1.0))
        at += d + 0.02
    return finish(place(at + 0.1, *parts), 0.8)


@sound(0x47, 'not played by the game', 'two sabres clashing')
def s47(r):
    return finish(place(0.8, (0, blade(r), 1.0), (0.28, blade(r), 0.8)), 0.8)


@sound(0x48, "a village's brave lost in a fight", 'a musket shot and a falling shout')
def s48(r):
    return finish(place(1.0, (0, gunshot(r), 1.0), (0.18, cry(r), 0.6)))


@sound(0x49, 'a victory over the defender of a colony or village', 'a volley and the crash of timbers')
def s49(r):
    parts = [(r.uniform(0, 0.2) if k else 0, gunshot(r, r.uniform(150, 210)), r.uniform(0.6, 1.0)) for k in range(4)]
    return finish(place(1.3, *parts, (0.35, crash(r, 0.9), 0.7)))


@sound(0x4a, 'a colony or village destroyed, or a colony taken', 'a crash and a blaze')
def s4a(r):
    return finish(place(1.8, (0, crash(r, 0.8), 1.0), (0.1, fire(r, 1.7), 0.7)))


@sound(0x4b, "a colony captured by the natives, or a colony's ship damaged in a raid",
       'timbers breaking and a short cheer')
def s4b(r):
    return finish(place(1.4, (0, crash(r, 0.9), 1.0), (0.4, crowd(r, 1.0, 6), 0.55)))


@sound(0x4c, 'a fight of horsemen (dragoons, scouts, cavalry)', 'galloping hooves and a sabre clash')
def s4c(r):
    return finish(place(1.3, (0, gallop(r, 1.3), 0.8), (0.05, gallop(r, 1.3, lead=0.12), 0.6),
                        (0.6, blade(r, 0.6), 0.7)))


@sound(0x4d, 'a ship damaged (ship against ship; a ship hit in a raid)', 'a cannon shot and splintering wood')
def s4d(r):
    return finish(place(1.4, (0, cannon(r, length=0.9), 0.8), (0.15, crash(r, 1.1, 30), 1.0)), 0.95)


@sound(0x4e, 'braves attack; a raid takes gold', 'war cries')
def s4e(r):
    return finish(war_cries(r, 1.1, 2))


@sound(0x4f, 'armed braves attack; a raid takes goods', 'war cries and a musket shot')
def s4f(r):
    return finish(place(1.2, (0, war_cries(r, 1.1, 2), 0.8), (0.3, gunshot(r), 0.9)))


@sound(0x50, 'mounted braves attack', 'hooves and war cries')
def s50(r):
    return finish(place(1.3, (0, gallop(r, 1.3), 0.7), (0.15, war_cries(r, 1.1, 2), 1.0)))


@sound(0x51, 'mounted warriors attack', 'hooves, war cries and a musket shot')
def s51(r):
    return finish(place(1.4, (0, gallop(r, 1.4), 0.7), (0.1, war_cries(r, 1.2, 3), 0.9), (0.45, gunshot(r), 0.8)))


@sound(0x52, 'a wagon train reaches a colony', 'a creaking wheel, hooves walking and a rumble')
def s52(r):
    n = n_of(1.6)
    rumble = peak(lowpass(lowpass(r.noise(n), 150), 150)) * env_hold(n, 0.2, 0.5)
    squeaks = [(0.1 + 0.48 * k, squeak(r), 0.6) for k in range(3)]
    return finish(place(1.6, (0, rumble, 0.5), (0, walk(r, 1.5), 0.8), *squeaks), 0.8)


@sound(0x53, 'bad news: a colony or a building burned by the natives, a mission lost', 'a bell tolling twice')
def s53(r):
    return finish(place(2.4, (0, bell(r, note('G3'), 1.6), 1.0), (1.0, bell(r, note('G3'), 1.4), 0.85)), 0.85)


@sound(0x54, 'a colony founded, a building finished, a ship repaired', 'three hammer blows')
def s54(r):
    return finish(place(1.2, (0, hammer(r), 0.8), (0.32, hammer(r, metal=1.03), 0.85), (0.64, hammer(r, 0.5), 1.0)),
                  0.85)


@sound(0x55, 'a chief has a scout killed', 'fast war drums and a cry')
def s55(r):
    beats = [(k * 0.12, drum(r, 80 if k % 4 == 0 else 110, 0.12), 1.0 if k % 4 == 0 else 0.6) for k in range(10)]
    return finish(place(1.5, *beats, (0.25, whoop(r, 1.0, 300), 0.7)))


@sound(0x56, 'a tea party: goods thrown into the harbour', 'three splashes')
def s56(r):
    return finish(place(1.7, (0, splash(r), 1.0), (0.45, splash(r), 0.85), (0.95, splash(r), 0.9)), 0.85)


@sound(0x57, 'a ship sunk', 'a crash, groaning timbers and bubbles')
def s57(r):
    n = n_of(2.6)
    swell = peak(lowpass(lowpass(r.noise(n), 200), 200)) * env_hold(n, 0.1, 1.5)
    return finish(place(2.6, (0, crash(r, 0.9), 0.8), (0.2, creak(r, 1.6) * env_hold(n_of(1.6), 0.2, 0.6), 0.5),
                        (0, swell, 0.5), (0.5, bubbles(r, 2.0, 22, low=250, high=700), 0.6)), 0.9)


@sound(0x58, 'a unit fortifies; muskets bought for a unit in Europe', 'a drum roll and a beat')
def s58(r):
    taps = []
    k = 0
    at = 0.0
    while at < 0.55:
        taps.append((at, snare(r, 0.12), 0.35 + 0.5 * at / 0.55 + (0.1 if k % 2 else 0)))
        at += 0.045
        k += 1
    return finish(place(0.9, *taps, (0.6, snare(r), 1.0), (0.6, drum(r, 70, 0.2), 0.6)), 0.8)


@sound(0x59, "a firework (the ending's celebration)", 'a rising whistle, a bang and crackling sparks')
def s59(r):
    return finish(place(1.9, (0, whistle(r), 0.45), (0.62, cannon(r, 0.8, 0.8), 1.0), (0.75, crackle(r, 1.1), 0.6)),
                  0.9)


@sound(0x5a, "a hat thrown in the air (the ending's celebration)", 'a crowd cheering')
def s5a(r):
    return finish(crowd(r, 1.8, 14), 0.85)


@sound(0x5b, 'a raid that finds nothing to take', 'three drum beats fading')
def s5b(r):
    return finish(place(1.0, (0, drum(r, 90), 1.0), (0.25, drum(r, 90), 0.7), (0.5, drum(r, 75, 0.3), 0.45)), 0.8)


@sound(0x5c, 'horses bought for a unit in Europe', 'a whinny and hooves')
def s5c(r):
    return finish(place(1.4, (0, neigh(r), 1.0), (0.85, walk(r, 0.5, 0.12), 0.5)), 0.8)


@sound(0x5d, 'not played by the game', 'a small bell')
def s5d(r):
    return finish(place(1.0, (0, bell(r, note('A5'), 1.0, 0.6), 1.0)), 0.7)


@sound(0x8024, 'music: a mission founded, a missionary blessed or at work', 'an organ hymn: four chords')
def m8024(r):
    chords = ((('C3', 'E4', 'G4', 'C5'), 0.75), (('F3', 'F4', 'A4', 'C5'), 0.75), (('G3', 'D4', 'G4', 'B4'), 0.75),
              (('C3', 'E4', 'G4', 'C5'), 1.5))
    parts, at = [], 0.0
    for names, d in chords:
        for name in names:
            parts.append((at, organ_note(note(name), d + 0.05), 1.0))
        at += d
    return finish(place(at + 0.1, *parts), 0.8)


@sound(0x8025, 'music: a colonist trained at a school', 'a fife and drum tune')
def m8025(r):
    tune = (('D5', 0.18), ('G5', 0.18), ('G5', 0.09), ('A5', 0.09), ('B5', 0.18), ('G5', 0.18),
            ('A5', 0.18), ('F#5', 0.18), ('D5', 0.36), ('G5', 0.54))
    parts, at = [], 0.0
    for name, d in tune:
        parts.append((at, fife_note(r, note(name), d), 1.0))
        at += d
    beats = []
    k = 0.0
    while k < at - 0.3:
        beats.append((k, snare(r, 0.15), 0.35))
        k += 0.18
    beats.append((at - 0.54, snare(r, 0.3), 0.5))
    return finish(place(at + 0.15, *parts, *beats), 0.8)


# ---- the files ----

def path_of(code):
    if code >= 0x8000:
        return os.path.join(ASSETS, 'sound', 'music', '%04X.wav' % code)
    return os.path.join(ASSETS, 'sound', 'effects', '%02X.wav' % code)


def wav_bytes(x, bits):
    if bits == 8:
        data = np.clip(np.round(x * 127) + 128, 0, 255).astype(np.uint8).tobytes()
    else:
        data = np.clip(np.round(x * 32767), -32768, 32767).astype('<i2').tobytes()
    fmt = struct.pack('<4sIHHIIHH', b'fmt ', 16, 1, 1, SR, SR * bits // 8, bits // 8, bits)
    body = b'WAVE' + fmt + struct.pack('<4sI', b'data', len(data)) + data + (b'\0' if len(data) % 2 else b'')
    return b'RIFF' + struct.pack('<I', len(body)) + body


def make(code):
    use, made, fn = SOUNDS[code]
    x = fn(Rng(code))
    return wav_bytes(x, 16 if code >= 0x8000 else 8), len(x) / SR


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('command', nargs='?', default='write', choices=['write', 'check', 'list'])
    args = ap.parse_args(argv)
    if args.command == 'list':
        for code in sorted(SOUNDS):
            use, made, _ = SOUNDS[code]
            print('%-4X %4.1f s  %-50s %s' % (code, make(code)[1], made, use))
        return 0
    bad = total = 0
    for code in sorted(SOUNDS):
        data, seconds = make(code)
        path = path_of(code)
        total += len(data)
        if args.command == 'check':
            try:
                same = open(path, 'rb').read() == data
            except OSError:
                same = False
            if not same:
                print('%s: not what make_sounds.py makes' % os.path.relpath(path, ASSETS))
                bad += 1
        else:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f:
                f.write(data)
    if args.command == 'check':
        known = {os.path.basename(path_of(c)) for c in SOUNDS}
        for kind in ('effects', 'music'):
            folder = os.path.join(ASSETS, 'sound', kind)
            for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
                if name not in known:
                    print('sound/%s/%s: not made by make_sounds.py' % (kind, name))
                    bad += 1
        print('%d sounds, %d bytes: %s' % (len(SOUNDS), total, 'differ' if bad else 'as made'))
        return 1 if bad else 0
    print('%d sounds, %d bytes written to %s' % (len(SOUNDS), total, os.path.join(ASSETS, 'sound')))
    return 0


if __name__ == '__main__':
    sys.exit(main())
