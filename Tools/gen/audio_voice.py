"""Procedural voices: a small source-filter creature vocaliser (glottal source, subharmonics,
roughness, breath, moving formants) and the voice sets of the heroine, the bestiary and
the boss Ushumgal. Mono float at 48 kHz."""
import numpy as np
from audio_dsp import *  # noqa: F401,F403

VOWELS = {
    "a": (800, 1200, 2500, 3400),
    "o": (520, 900, 2400, 3300),
    "u": (350, 720, 2300, 3200),
    "e": (520, 1800, 2550, 3500),
    "i": (300, 2250, 3000, 3700),
    "ae": (680, 1650, 2450, 3400),
}


def _curve(n, pts):
    """pts [(0..1, value)] -> per-sample curve."""
    t = np.linspace(0, 1, n)
    xs, ys = zip(*pts)
    return np.interp(t, xs, ys)


def vocalise(seed, dur, f0_pts, vowel_pts, size=1.0, rough=0.0, rough_hz=30.0, sub=0.0, breath=0.15,
             amp_pts=((0, 0), (0.08, 1), (0.7, 0.8), (1, 0)), jitter=0.02, drive_amt=1.0, open_q=0.6,
             vibrato=(0.0, 5.0), rt=0.6, wet=0.15, extra=None):
    r = rng(5000 + seed)
    n = n_of(dur)
    t = np.arange(n) / SR
    f0 = _curve(n, f0_pts)
    if vibrato[0] > 0:
        f0 = f0 * (1 + vibrato[0] * np.sin(2 * np.pi * vibrato[1] * t + r.uniform(0, 6)))
    src = glottal(f0, r=r, n=n, jitter=jitter, shimmer=0.1, open_q=open_q)
    if sub > 0:
        src = src + sub * glottal(f0 * 0.5, r=r, n=n, jitter=jitter * 2, open_q=open_q)
    if rough > 0:
        am = 1 + rough * (np.sin(2 * np.pi * rough_hz * t + r.uniform(0, 6)) * 0.6 + 0.4 * smooth_random(n, r, rough_hz * 1.5))
        src = src * am
    br = bandpass(white(n, r), 400, 7000) * breath * 4
    exc = src + br
    # vowel trajectory: interpolate each formant between vowels
    keys = [(p, VOWELS[v]) for p, v in vowel_pts]
    tracks = []
    for k in range(4):
        fc = _curve(n, [(p, fs[k] * size) for p, fs in keys])
        q = (5.0, 7.0, 9.0, 10.0)[k]
        g = np.full(n, (1.0, 0.7, 0.35, 0.18)[k])
        tracks.append((fc, q, g))
    y = moving_formants(exc, tracks)
    y += lowpass(src, 300 * size) * 0.3  # chest
    if extra is not None:
        y = y + extra(r, n, t)
    y *= _curve(n, amp_pts)
    y = drive(y / (np.max(np.abs(y)) + 1e-9), drive_amt) if drive_amt > 1.0 else y
    y = lowpass(y, min(16000, 8500 * size), order=2)  # big throats have no hiss on top
    y = highpass(reverb(y, rt, wet, seed=seed), 30)
    return normalize(fade(trim_silence(y, -50), 0.002, 0.05), -1.0)


# ============================================================================ heroine
def hero_hurt(seed):
    r = rng(seed)
    f = r.uniform(300, 350)
    return vocalise(seed, 0.32, [(0, f), (0.25, f * 1.06), (1, f * 0.72)], [(0, "ae"), (1, "u")], size=1.18,
                    breath=0.22, amp_pts=((0, 0), (0.06, 1), (0.5, 0.6), (1, 0)), jitter=0.03, rt=0.3, wet=0.08)


def hero_death(seed):
    return vocalise(seed, 1.2, [(0, 380), (0.2, 400), (1, 170)], [(0, "a"), (0.6, "o"), (1, "u")], size=1.18,
                    breath=0.3, vibrato=(0.02, 5.5), amp_pts=((0, 0), (0.05, 1), (0.5, 0.7), (1, 0)), rt=0.6, wet=0.12)


def hero_effort(seed):
    r = rng(seed)
    f = r.uniform(260, 300)
    return vocalise(seed, 0.22, [(0, f), (1, f * 0.85)], [(0, "e"), (1, "u")], size=1.18, breath=0.35,
                    amp_pts=((0, 0), (0.1, 1), (1, 0)), rt=0.25, wet=0.05)


# ============================================================================ bestiary
# Each set: alert (roar on spotting the heroine), attack (bark on the swing), pain, death.

def ichor_ghoul(kind, seed):
    """Generic ichor mutant: wet throaty growl."""
    r = rng(seed)
    p = r.uniform(0.9, 1.1)
    if kind == "Alert":
        return vocalise(seed, 1.1, [(0, 95 * p), (0.3, 130 * p), (1, 80 * p)], [(0, "o"), (0.4, "a"), (1, "u")], size=0.8,
                        rough=0.8, rough_hz=34, sub=0.6, breath=0.3, drive_amt=2.2, rt=0.7, wet=0.15)
    if kind == "Attack":
        return vocalise(seed, 0.45, [(0, 120 * p), (1, 95 * p)], [(0, "a"), (1, "o")], size=0.8, rough=0.7, sub=0.5,
                        breath=0.35, drive_amt=2.5, amp_pts=((0, 0), (0.08, 1), (1, 0)), rt=0.4)
    if kind == "Pain":
        return vocalise(seed, 0.35, [(0, 170 * p), (1, 120 * p)], [(0, "ae"), (1, "o")], size=0.85, rough=0.5, sub=0.3,
                        breath=0.3, drive_amt=2.0, amp_pts=((0, 0), (0.05, 1), (1, 0)), rt=0.3)
    return vocalise(seed, 1.4, [(0, 140 * p), (0.3, 110 * p), (1, 45 * p)], [(0, "a"), (0.5, "o"), (1, "u")], size=0.8,
                    rough=0.9, rough_hz=22, sub=0.7, breath=0.4, drive_amt=2.0, amp_pts=((0, 0), (0.05, 1), (0.6, 0.5), (1, 0)), rt=0.8)


def harpy(kind, seed):
    """Harpy: piercing bird-woman screech with fast vibrato."""
    r = rng(seed)
    p = r.uniform(0.92, 1.08)

    def chirp(rr, n, t):
        f = 2400 * p * (1 + 0.3 * np.sin(2 * np.pi * 14 * t))
        return np.sin(2 * np.pi * np.cumsum(f) / SR) * 0.15 * np.exp(-t * 2)

    if kind == "Alert":
        return vocalise(seed, 1.0, [(0, 700 * p), (0.2, 1150 * p), (0.7, 1000 * p), (1, 600 * p)], [(0, "e"), (0.3, "i"), (1, "ae")],
                        size=1.45, rough=0.4, rough_hz=55, breath=0.35, vibrato=(0.06, 13), drive_amt=2.0, rt=1.0, wet=0.2, extra=chirp)
    if kind == "Attack":
        return vocalise(seed, 0.5, [(0, 1250 * p), (1, 800 * p)], [(0, "i"), (1, "e")], size=1.45, rough=0.5, rough_hz=60,
                        breath=0.4, vibrato=(0.05, 15), drive_amt=2.2, amp_pts=((0, 0), (0.05, 1), (1, 0)), rt=0.6, extra=chirp)
    if kind == "Pain":
        return vocalise(seed, 0.3, [(0, 1400 * p), (1, 900 * p)], [(0, "i"), (1, "ae")], size=1.45, rough=0.3, breath=0.35,
                        vibrato=(0.04, 16), drive_amt=1.8, amp_pts=((0, 0), (0.05, 1), (1, 0)), rt=0.4)
    return vocalise(seed, 1.3, [(0, 1300 * p), (0.3, 1000 * p), (1, 300 * p)], [(0, "i"), (0.5, "e"), (1, "o")], size=1.45,
                    rough=0.5, breath=0.4, vibrato=(0.08, 11), drive_amt=1.8, amp_pts=((0, 0), (0.05, 1), (0.7, 0.4), (1, 0)), rt=1.0, wet=0.2)


def draugr(kind, seed):
    """Draugr: the Norse walking dead - deep rattling groan, breath through a dry throat."""
    r = rng(seed)
    p = r.uniform(0.9, 1.1)
    if kind == "Alert":
        return vocalise(seed, 1.6, [(0, 62 * p), (0.4, 78 * p), (1, 55 * p)], [(0, "u"), (0.5, "o"), (1, "u")], size=0.7,
                        rough=1.0, rough_hz=18, sub=0.8, breath=0.6, drive_amt=2.5, jitter=0.05, rt=1.2, wet=0.25)
    if kind == "Attack":
        return vocalise(seed, 0.6, [(0, 85 * p), (1, 65 * p)], [(0, "o"), (1, "a")], size=0.7, rough=0.9, rough_hz=20, sub=0.7,
                        breath=0.6, drive_amt=2.8, amp_pts=((0, 0), (0.1, 1), (1, 0)), rt=0.8)
    if kind == "Pain":
        return vocalise(seed, 0.45, [(0, 95 * p), (1, 70 * p)], [(0, "a"), (1, "u")], size=0.72, rough=0.8, sub=0.6,
                        breath=0.5, drive_amt=2.3, amp_pts=((0, 0), (0.08, 1), (1, 0)), rt=0.6)
    return vocalise(seed, 2.0, [(0, 80 * p), (0.3, 66 * p), (1, 32 * p)], [(0, "o"), (0.6, "u"), (1, "u")], size=0.7,
                    rough=1.0, rough_hz=14, sub=0.9, breath=0.7, drive_amt=2.2, amp_pts=((0, 0), (0.05, 1), (0.6, 0.6), (1, 0)), rt=1.4, wet=0.25)


def navka(kind, seed):
    """Navka witch: water-spirit whispers and a cold, eerie hum."""
    r = rng(seed)
    p = r.uniform(0.94, 1.06)

    def glass(rr, n, t):
        f = 1320 * p * (1 + 0.01 * np.sin(2 * np.pi * 4.5 * t))
        return (np.sin(2 * np.pi * np.cumsum(f) / SR) + 0.5 * np.sin(2 * np.pi * np.cumsum(f * 1.5) / SR)) * 0.05

    if kind == "Alert":
        # a breathy laugh: pulses of whisper
        def laugh(rr, n, t):
            pulses = (np.sin(2 * np.pi * 6.5 * t) > 0.2).astype(float)
            pulses = lowpass(pulses, 40)
            return glass(rr, n, t) + bandpass(white(n, rr), 1500, 6000) * pulses * 0.25
        return vocalise(seed, 1.4, [(0, 330 * p), (1, 260 * p)], [(0, "a"), (0.5, "e"), (1, "a")], size=1.15, breath=1.6,
                        jitter=0.04, rt=1.6, wet=0.35, extra=laugh)
    if kind == "Attack":
        return vocalise(seed, 0.6, [(0, 300 * p), (1, 420 * p)], [(0, "u"), (1, "i")], size=1.15, breath=1.4,
                        amp_pts=((0, 0), (0.3, 1), (1, 0)), rt=1.0, wet=0.3, extra=glass)
    if kind == "Pain":
        return vocalise(seed, 0.4, [(0, 520 * p), (1, 380 * p)], [(0, "i"), (1, "a")], size=1.2, breath=0.8, rough=0.2,
                        amp_pts=((0, 0), (0.05, 1), (1, 0)), rt=0.8, wet=0.25)
    return vocalise(seed, 2.0, [(0, 500 * p), (0.4, 420 * p), (1, 150 * p)], [(0, "a"), (0.5, "o"), (1, "u")], size=1.15,
                    breath=1.2, vibrato=(0.03, 6), amp_pts=((0, 0), (0.05, 1), (0.7, 0.4), (1, 0)), rt=2.0, wet=0.4, extra=glass)


def scarab(kind, seed):
    """Scarab priest: droning intoned chant with insect chitter underneath."""
    r = rng(seed)
    p = r.uniform(0.95, 1.05)

    def chitter(rr, n, t):
        out = np.zeros(n)
        rate = rr.uniform(28, 40)
        for k in range(int(n / SR * rate)):
            t0 = int((k / rate + rr.uniform(0, 0.01)) * SR)
            g = bandpass(white(n_of(0.004), rr), 3000, 8000) * env_exp(n_of(0.004), 0.001)
            place(out, g, t0, rr.uniform(0.2, 0.6))
        buzz = saw(180 * p * (1 + 0.05 * np.sin(2 * np.pi * 9 * t)), n=n)
        return out * 0.8 + bandpass(buzz, 300, 2500) * 0.08

    if kind == "Alert":
        return vocalise(seed, 1.5, [(0, 146.8 * p), (0.15, 146.8 * p), (0.2, 174.6 * p), (1, 164.8 * p)], [(0, "o"), (0.5, "a"), (1, "u")],
                        size=0.9, rough=0.3, breath=0.2, vibrato=(0.012, 5), rt=1.4, wet=0.3, extra=chitter)
    if kind == "Attack":
        return vocalise(seed, 0.6, [(0, 196 * p), (1, 146.8 * p)], [(0, "a"), (1, "o")], size=0.9, rough=0.4, breath=0.3,
                        amp_pts=((0, 0), (0.08, 1), (1, 0)), rt=0.8, wet=0.25, extra=chitter)
    if kind == "Pain":
        return vocalise(seed, 0.4, [(0, 240 * p), (1, 170 * p)], [(0, "ae"), (1, "o")], size=0.9, rough=0.4, breath=0.3,
                        amp_pts=((0, 0), (0.05, 1), (1, 0)), rt=0.5, extra=chitter)
    return vocalise(seed, 1.8, [(0, 196 * p), (0.3, 174.6 * p), (1, 70 * p)], [(0, "a"), (0.6, "o"), (1, "u")], size=0.9,
                    rough=0.5, breath=0.4, amp_pts=((0, 0), (0.05, 1), (0.6, 0.6), (1, 0)), rt=1.5, wet=0.3, extra=chitter)


def ushumgal(kind, seed):
    """Ushumgal, the cedar-gate guardian: colossal layered roar."""
    r = rng(seed)
    p = r.uniform(0.95, 1.05)

    def rumble(rr, n, t):
        return lowpass(brown(n, rr), 120) * 0.6

    if kind == "Alert":  # the big roar: phase changes, entrance
        a = vocalise(seed, 3.0, [(0, 48 * p), (0.25, 70 * p), (0.7, 62 * p), (1, 38 * p)], [(0, "u"), (0.25, "a"), (0.7, "o"), (1, "u")],
                     size=0.52, rough=1.0, rough_hz=16, sub=1.0, breath=0.5, drive_amt=3.0, jitter=0.04,
                     amp_pts=((0, 0), (0.12, 1), (0.75, 0.85), (1, 0)), rt=2.4, wet=0.3, extra=rumble)
        b = vocalise(seed + 1, 3.0, [(0, 96 * p), (0.25, 140 * p), (0.7, 124 * p), (1, 76 * p)], [(0, "o"), (0.25, "ae"), (1, "o")],
                     size=0.62, rough=0.8, rough_hz=28, sub=0.4, breath=0.4, drive_amt=2.5,
                     amp_pts=((0, 0), (0.15, 1), (0.75, 0.8), (1, 0)), rt=2.4, wet=0.3)
        m = max(len(a), len(b))
        out = np.zeros(m)
        place(out, a, 0, 1.0)
        place(out, b, 0, 0.55)
        return normalize(out, -1.0)
    if kind == "Attack":
        return vocalise(seed, 0.9, [(0, 70 * p), (1, 52 * p)], [(0, "a"), (1, "o")], size=0.55, rough=1.0, rough_hz=18, sub=0.9,
                        breath=0.5, drive_amt=3.0, amp_pts=((0, 0), (0.1, 1), (1, 0)), rt=1.6, wet=0.25)
    if kind == "Pain":
        return vocalise(seed, 0.7, [(0, 95 * p), (1, 62 * p)], [(0, "ae"), (1, "o")], size=0.58, rough=0.9, sub=0.7,
                        breath=0.4, drive_amt=2.6, amp_pts=((0, 0), (0.06, 1), (1, 0)), rt=1.4, wet=0.25)
    out = vocalise(seed, 4.0, [(0, 80 * p), (0.2, 66 * p), (1, 22 * p)], [(0, "a"), (0.4, "o"), (1, "u")], size=0.52,
                   rough=1.0, rough_hz=12, sub=1.0, breath=0.6, drive_amt=2.6, amp_pts=((0, 0), (0.05, 1), (0.5, 0.7), (1, 0)),
                   rt=3.0, wet=0.35, extra=rumble)
    return out


SETS = {
    "Ghoul": ichor_ghoul,
    "Harpy": harpy,
    "Draugr": draugr,
    "Navka": navka,
    "Scarab": scarab,
    "Ushumgal": ushumgal,
}
