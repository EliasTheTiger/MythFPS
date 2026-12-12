"""Procedural region ambience and the music of MythFPS (original compositions, synthesized).
Rendered at 48 kHz stereo as seamless loops; the writer resamples (music 44.1 kHz, ambience 32 kHz)."""
import numpy as np
from audio_dsp import *  # noqa: F401,F403


def mtof(m):
    return 440.0 * 2 ** ((m - 69) / 12.0)


def pan(x, p):
    """p -1 (left) .. 1 (right), equal power."""
    a = (p + 1) * np.pi / 4
    return x * np.cos(a), x * np.sin(a)


class Mix:
    def __init__(self, seconds):
        self.n = n_of(seconds)
        self.L = np.zeros(self.n)
        self.R = np.zeros(self.n)

    def add(self, x, t, gain=1.0, p=0.0):
        l, r = pan(x * gain, p)
        s = int(round(t * SR))
        place(self.L, l, s, wrap=True)
        place(self.R, r, s, wrap=True)

    def add_stereo(self, l, r, gain=1.0):
        self.L += l[: self.n] * gain
        self.R += r[: self.n] * gain


# ============================================================================ instruments
def lyre(f, dur, r, bright=0.55):
    x = pluck(f, dur + 0.8, r=r, bright=bright, decay=0.9975 if f < 400 else 0.996)
    body = peak(x, 260, 2.0) * 0.5 + peak(x, 1100, 3.0) * 0.25
    return fade(x * 0.8 + body, 0.001, 0.2)


def strings(f, dur, r, cutoff=1400, attack=0.35, release=0.8, detune=0.004, voices=3):
    n = n_of(dur + release)
    t = np.arange(n) / SR
    y = np.zeros(n)
    for k in range(voices):
        d = 1 + detune * (k - (voices - 1) / 2) + 0.0015 * np.sin(2 * np.pi * r.uniform(4.5, 6) * t + r.uniform(0, 6))
        y += saw(f * d, n=n)
    y = lowpass(y / voices, cutoff, order=2)
    e = env_points(n, [(0, 0), (attack, 1), (dur, 0.85), (dur + release, 0)])
    return y * e


def aulos(notes, r, vib=0.012, bright=1.0):
    """Double-reed lead. notes: [(start_s, dur_s, midi)] played legato with glides."""
    if not notes:
        return np.zeros(1)
    end = notes[-1][0] + notes[-1][1] + 0.4
    n = n_of(end)
    t = np.arange(n) / SR
    f = np.zeros(n)
    amp = np.zeros(n)
    for i, (s, d, m) in enumerate(notes):
        a, b = n_of(s), min(n, n_of(s + d))
        f[a:b] = mtof(m)
        g = env_points(b - a, [(0, 0), (0.04, 1), (max(d - 0.08, 0.05), 0.85), (d, 0.0 if i == len(notes) - 1 or notes[i + 1][0] > s + d + 0.01 else 0.75)])
        amp[a:b] = np.maximum(amp[a:b], g)
    # fill gaps with previous pitch so glides stay smooth
    last = mtof(notes[0][2])
    for i in range(n):
        if f[i] == 0:
            f[i] = last
        else:
            last = f[i]
    f = lowpass(f, 18)  # portamento
    vib_env = np.clip(lowpass(amp, 1.5) * 1.5, 0, 1)
    f = f * (1 + vib * vib_env * np.sin(2 * np.pi * 5.2 * t))
    src = 0.6 * saw(f, n=n) + 0.4 * square(f, n=n, duty=0.3)
    src += bandpass(white(n, r), 1500, 6000) * 0.08
    y = formants(src, [700, 1400 * bright, 2800 * bright], [180, 260, 500], [1.0, 0.7, 0.35])
    y = lowpass(y, 5000) * lowpass(amp, 60)
    return y


def choir(f, dur, r, vowel=(700, 1150, 2600), attack=0.8, release=1.2, voices=4):
    n = n_of(dur + release)
    t = np.arange(n) / SR
    src = np.zeros(n)
    for k in range(voices):
        d = 1 + 0.006 * (k - 1.5) + 0.004 * np.sin(2 * np.pi * r.uniform(4, 6) * t + r.uniform(0, 6))
        src += glottal(f * d, r=r, n=n, jitter=0.01)
    src += bandpass(white(n, r), 800, 5000) * 0.3
    y = formants(src, vowel, [90, 120, 200], [1, 0.6, 0.3])
    return y * env_points(n, [(0, 0), (attack, 1), (dur, 0.9), (dur + release, 0)])


def drum_low(r, gain=1.0, pitch=1.0):
    """Big frame drum / temple drum."""
    n = n_of(1.2)
    f = 55 * pitch + 60 * pitch * np.exp(-np.arange(n) / (0.025 * SR))
    body = sine(f) * env_exp(n, 0.32)
    skin = lowpass(white(n_of(0.06), r), 1200) * env_exp(n_of(0.06), 0.012)
    y = body
    y[: len(skin)] += skin * 0.5
    return drive(y * gain * 1.3, 1.5)


def drum_mid(r, gain=1.0, pitch=1.0):
    n = n_of(0.5)
    f = 140 * pitch + 90 * np.exp(-np.arange(n) / (0.015 * SR))
    y = sine(f) * env_exp(n, 0.12)
    y += bandpass(white(n, r), 600, 4000) * env_exp(n, 0.03) * 0.5
    return y * gain


def tek(r, gain=1.0):
    """Rim / frame-drum edge."""
    n = n_of(0.15)
    y = bandpass(white(n, r), 2000, 9000) * env_exp(n, 0.015)
    y += modes([820, 1700], [0.02, 0.01], [1, .4], 0.15, r=r) * 0.5
    return y * gain


def cymbal(r, dur=2.5, gain=1.0):
    n = n_of(dur)
    y = highpass(white(n, r), 5000) * env_exp(n, dur * 0.3)
    y += sum(np.sin(2 * np.pi * f * np.arange(n) / SR) for f in (3150, 4270, 5590, 6820)) * env_exp(n, dur * 0.2) * 0.05
    return y * gain


def brass(f, dur, r, gain=1.0):
    n = n_of(dur + 0.3)
    t = np.arange(n) / SR
    y = saw(f, n=n) + saw(f * 1.003, n=n) + 0.5 * saw(f * 0.5, n=n)
    fc = 300 + 2400 * np.exp(-t / 0.18) * (t < dur) + 300
    y = sweep_filter(y, "low", fc, q=1.1)
    return y * env_points(n, [(0, 0), (0.02, 1), (dur, 0.6), (dur + 0.3, 0)]) * gain


# ============================================================================ music
CHORDS = {
    "Dm": [62, 65, 69], "C": [60, 64, 67], "Bb": [58, 62, 65], "A": [57, 61, 64], "F": [60, 65, 69],
    "Gm": [55, 58, 62], "Eb": [58, 63, 67], "Cm": [60, 63, 67], "Gb": [58, 61, 66],
}


def music_theme():
    """'Пепел Олимпа' main / exploration theme: lyre, drone, aulos. D minor -> A major, 76 BPM."""
    r = rng(77)
    bpm, bars = 76.0, 16
    beat = 60.0 / bpm
    bar = beat * 4
    mix = Mix(bars * bar)
    prog = ["Dm", "Dm", "C", "C", "Bb", "Bb", "A", "A", "Dm", "F", "C", "Gm", "Bb", "C", "A", "A"]
    # drone D2 + A2 through the whole loop (two overlapping halves so the loop has no seam)
    for k in range(2):
        for m, g in ((38, 0.22), (45, 0.14)):
            x = strings(mtof(m), bars * bar * 0.5 + 1.0, r, cutoff=700, attack=1.5, release=1.5, voices=3)
            mix.add(x, k * bars * bar * 0.5 - 0.5, g, p=-0.1 if m == 38 else 0.1)
    for b, name in enumerate(prog):
        ch = CHORDS[name]
        t0 = b * bar
        # pad: the chord on soft strings
        for i, m in enumerate(ch):
            mix.add(strings(mtof(m - 12), bar, r, cutoff=1100, attack=0.6, release=0.9), t0, 0.07, p=-0.4 + 0.4 * i)
        # lyre arpeggio in eighths
        pattern = [0, 1, 2, 1, 0 + 12, 2, 1, 2] if b % 2 == 0 else [0, 2, 1 + 12, 2, 0 + 12, 1, 2, 1]
        for i, k in enumerate(pattern):
            m = ch[k % 12] + (12 if k >= 12 else 0) if k < 12 else ch[k - 12] + 12
            vel = 0.24 if i % 2 == 0 else 0.17
            mix.add(lyre(mtof(m), beat * 0.9, r), t0 + i * beat * 0.5 + r.uniform(0, 0.008), vel, p=0.25)
        # bass pluck
        mix.add(lyre(mtof(ch[0] - 24), bar, r, bright=0.3), t0, 0.3, p=-0.2)
        # frame drum heartbeat
        if b >= 4:
            mix.add(drum_low(r, 0.35), t0, 1.0, p=0.0)
            mix.add(drum_low(r, 0.22), t0 + beat * 2.5, 1.0, p=0.0)
            mix.add(tek(r, 0.08), t0 + beat * 1, 1.0, p=0.3)
            mix.add(tek(r, 0.08), t0 + beat * 3, 1.0, p=0.3)
    # aulos melody (bars 5-16): beats -> seconds
    mel = [
        (4, 0, 1.5, 69), (4, 1.5, 0.5, 70), (4, 2, 2, 69), (5, 0, 1, 67), (5, 1, 1, 65), (5, 2, 2, 62),
        (6, 0, 1.5, 64), (6, 1.5, 0.5, 65), (6, 2, 1, 64), (6, 3, 1, 61), (7, 0, 4, 64),
        (8, 0, 1, 62), (8, 1, 1, 65), (8, 2, 2, 69), (9, 0, 1.5, 72), (9, 1.5, 0.5, 70), (9, 2, 2, 69),
        (10, 0, 1, 67), (10, 1, 1, 69), (10, 2, 1, 67), (10, 3, 1, 64), (11, 0, 2, 65), (11, 2, 2, 62),
        (12, 0, 1, 65), (12, 1, 1, 67), (12, 2, 2, 70), (13, 0, 1.5, 69), (13, 1.5, 0.5, 67), (13, 2, 2, 64),
        (14, 0, 1, 61), (14, 1, 1, 64), (14, 2, 2, 69), (15, 0, 3, 69),
    ]
    notes = [(b * bar + s * beat, d * beat * 0.98, m) for b, s, d, m in mel]
    t_first = notes[0][0]
    notes = [(s - t_first, d, m) for s, d, m in notes]
    mix.add(aulos(notes, r), t_first, 0.16, p=-0.15)
    L, R = reverb_stereo(mix.L, mix.R, rt60=2.6, wet=0.28, loop=True)
    return _master(L, R)


def music_combat():
    """Combat loop: temple drums, string ostinato, brass stabs, urgent aulos. 132 BPM."""
    r = rng(91)
    bpm, bars = 132.0, 16
    beat = 60.0 / bpm
    bar = beat * 4
    mix = Mix(bars * bar)
    prog = ["Dm", "Dm", "Bb", "C", "Dm", "Dm", "Bb", "A", "Gm", "Gm", "Dm", "Dm", "Bb", "C", "A", "A"]
    for b, name in enumerate(prog):
        ch = CHORDS[name]
        t0 = b * bar
        root = ch[0] - 24
        # 16th-note ostinato on low strings
        for i in range(16):
            m = root + (12 if i % 4 == 2 else 0) + (7 if i % 8 == 7 else 0)
            mix.add(strings(mtof(m), beat * 0.22, r, cutoff=1800, attack=0.005, release=0.08, voices=2), t0 + i * beat * 0.25, 0.12 if i % 4 else 0.17, p=-0.3)
        # brass stabs
        for s in (0.0, 1.5) if b % 2 == 0 else (0.0, 2.5, 3.5):
            for i, m in enumerate(ch):
                mix.add(brass(mtof(m - 12), beat * 0.35, r), t0 + s * beat, 0.05, p=-0.2 + 0.2 * i)
        # drums
        mix.add(drum_low(r, 0.6), t0, 1.0)
        mix.add(drum_low(r, 0.45, 1.05), t0 + beat * 1.5, 1.0)
        mix.add(drum_low(r, 0.5), t0 + beat * 2, 1.0)
        if b % 2 == 1:
            mix.add(drum_low(r, 0.4, 1.1), t0 + beat * 3.25, 1.0)
            mix.add(drum_low(r, 0.45, 1.1), t0 + beat * 3.5, 1.0)
        for i in range(8):
            mix.add(tek(r, 0.09 if i % 2 else 0.05), t0 + i * beat * 0.5, 1.0, p=0.35)
        mix.add(drum_mid(r, 0.3), t0 + beat * 1, 1.0, p=0.2)
        mix.add(drum_mid(r, 0.3), t0 + beat * 3, 1.0, p=0.2)
        if b % 4 == 0:
            mix.add(cymbal(r, 2.0, 0.08), t0, 1.0, p=0.4)
    mel = [
        (4, 0, 1, 74), (4, 1, 0.5, 75), (4, 1.5, 0.5, 74), (4, 2, 1, 72), (4, 3, 1, 70), (5, 0, 3, 69), (5, 3, 1, 70),
        (6, 0, 1, 70), (6, 1, 1, 72), (6, 2, 1, 74), (6, 3, 1, 77), (7, 0, 2, 76), (7, 2, 2, 73),
        (8, 0, 1.5, 74), (8, 1.5, 0.5, 72), (8, 2, 2, 70), (9, 0, 1, 67), (9, 1, 1, 70), (9, 2, 2, 74),
        (10, 0, 1, 77), (10, 1, 0.5, 76), (10, 1.5, 0.5, 74), (10, 2, 2, 74), (11, 0, 4, 69),
        (12, 0, 1, 70), (12, 1, 1, 74), (12, 2, 2, 77), (13, 0, 1, 76), (13, 1, 1, 74), (13, 2, 2, 72),
        (14, 0, 2, 73), (14, 2, 2, 76), (15, 0, 3.5, 81),
    ]
    notes = [(b * bar + s * beat, d * beat * 0.95, m) for b, s, d, m in mel]
    t_first = notes[0][0]
    mix.add(aulos([(s - t_first, d, m) for s, d, m in notes], r, vib=0.008, bright=1.15), t_first, 0.14, p=0.15)
    L, R = reverb_stereo(mix.L, mix.R, rt60=1.8, wet=0.2, loop=True, seed=13)
    return _master(L, R)


def music_boss():
    """Ushumgal: Phrygian D with Eb, choir, double drums, low brass. 140 BPM."""
    r = rng(123)
    bpm, bars = 140.0, 16
    beat = 60.0 / bpm
    bar = beat * 4
    mix = Mix(bars * bar)
    prog = ["Dm", "Eb", "Dm", "Eb", "Dm", "Eb", "Cm", "Dm", "Bb", "Eb", "Dm", "Eb", "Gm", "Eb", "A", "A"]
    vowels = [(700, 1150, 2600), (500, 900, 2400)]
    for b, name in enumerate(prog):
        ch = CHORDS[name]
        t0 = b * bar
        for i, m in enumerate(ch):
            mix.add(choir(mtof(m - 12), bar * 0.95, r, vowel=vowels[b % 2], attack=0.3, release=0.6), t0, 0.06, p=-0.5 + 0.5 * i)
        root = ch[0] - 24
        for i in range(8):
            m = root + (12 if i in (3, 6) else 0)
            mix.add(brass(mtof(m), beat * 0.4, r), t0 + i * beat * 0.5, 0.09 if i % 2 == 0 else 0.06, p=-0.2)
        # drums: driving 8ths on the low drum, accents
        for i in range(8):
            mix.add(drum_low(r, 0.55 if i in (0, 3, 6) else 0.3, 1.0 + 0.04 * (i % 3)), t0 + i * beat * 0.5, 1.0)
        for i in range(16):
            mix.add(tek(r, 0.08 if i % 4 == 2 else 0.035), t0 + i * beat * 0.25, 1.0, p=0.35)
        mix.add(drum_mid(r, 0.45), t0 + beat, 1.0, p=-0.25)
        mix.add(drum_mid(r, 0.45), t0 + beat * 3, 1.0, p=0.25)
        if b % 2 == 0:
            mix.add(cymbal(r, 2.5, 0.1), t0, 1.0, p=-0.3)
    # bells of the cedar gate: a slow ostinato on top
    for b in range(bars):
        for i, m in enumerate((74, 75, 74, 69)):
            mix.add(bell(mtof(m), 1.5, ratios=(1, 2.0, 3.01, 4.2), decays=(1, .6, .4, .3), amps=(1, .4, .2, .1)), b * bar + i * beat, 0.05, p=0.4)
    L, R = reverb_stereo(mix.L, mix.R, rt60=2.4, wet=0.25, loop=True, seed=17)
    return _master(L, R)


def _master(L, R, peak_db=-1.5):
    # circular DC / sub-rumble removal keeps the loop seamless
    n = len(L)
    L = highpass(np.concatenate([L, L]), 25)[n:]
    R = highpass(np.concatenate([R, R]), 25)[n:]
    # gentle glue: soft clip then normalise
    L, R = drive(L / (np.max(np.abs(L)) + 1e-9) * 1.1, 1.2), drive(R / (np.max(np.abs(R)) + 1e-9) * 1.1, 1.2)
    m = max(np.max(np.abs(L)), np.max(np.abs(R))) + 1e-9
    g = 10 ** (peak_db / 20) / m
    return np.stack([L * g, R * g])


# ============================================================================ ambience
def _bed(seconds, r, lo, hi, beta, wander_hz, depth):
    n = n_of(seconds)
    x = periodic_noise(n, r, lo=lo, hi=hi, beta=beta)
    w = smooth_random(n, r, wander_hz, periodic=True)
    return x * (1 - depth + depth * (0.5 + 0.5 * w))


def _wind(seconds, r, center=500, spread=0.6, gust_hz=0.08):
    """Wind with gusts: periodic noise through a slowly moving band."""
    n = n_of(seconds)
    base = periodic_noise(n, r, lo=60, hi=6000, beta=1.0)
    g = smooth_random(n, r, gust_hz, periodic=True)
    fc = center * (1 + spread * g)
    # periodic version of the sweep: filter twice the loop and keep the second pass
    y = sweep_filter(np.concatenate([base, base]), "band", np.concatenate([fc, fc]), q=1.1)[n:]
    return y * (0.55 + 0.45 * (0.5 + 0.5 * g))


def _bird(r):
    """One small songbird phrase."""
    out = []
    for _ in range(r.integers(2, 6)):
        d = r.uniform(0.04, 0.12)
        n = n_of(d)
        t = np.arange(n) / SR
        f0 = r.uniform(2500, 5200)
        f = f0 * (1 + r.uniform(-0.35, 0.35) * t / d) * (1 + 0.04 * np.sin(2 * np.pi * r.uniform(30, 70) * t))
        out.append(np.sin(2 * np.pi * np.cumsum(f) / SR) * np.sin(np.pi * t / d) ** 2)
        out.append(np.zeros(n_of(r.uniform(0.02, 0.08))))
    return np.concatenate(out)


def _cicadas(seconds, r):
    n = n_of(seconds)
    t = np.arange(n) / SR
    x = periodic_noise(n, r, lo=3800, hi=7000)
    pulse = 0.5 + 0.5 * np.sin(2 * np.pi * 47.0 * t)
    swell = 0.5 + 0.5 * smooth_random(n, r, 0.12, periodic=True)
    return x * pulse ** 3 * swell ** 2


def _owl(r):
    n1 = n_of(0.35)
    t = np.arange(n1) / SR
    hoot = lambda f: formants(sine(f * (1 - 0.05 * t / 0.35), n=n1), [400, 900], [120, 200], [1, .3]) * np.sin(np.pi * t / 0.35) ** 1.5
    f = r.uniform(320, 380)
    gap = np.zeros(n_of(0.25))
    return np.concatenate([hoot(f), gap, hoot(f * 0.94) * 0.8, np.zeros(n_of(0.15)), hoot(f * 0.94) * 0.7])


def _creak(r):
    d = r.uniform(0.8, 1.6)
    n = n_of(d)
    t = np.arange(n) / SR
    f0 = r.uniform(60, 110) * (1 + 0.4 * np.sin(np.pi * t / d))
    src = glottal(f0, r=r, n=n, jitter=0.08, open_q=0.25)
    y = formants(src, [450, 1100, 2300], [150, 250, 400], [1, .6, .3])
    return y * np.sin(np.pi * t / d) ** 2


def _drip(r):
    n = n_of(0.15)
    t = np.arange(n) / SR
    f = r.uniform(900, 1800) * (1 + 1.5 * t / 0.15)
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * env_exp(n, 0.025)


def ambience_sanctuary(seconds=36.0):
    """Mountain sanctuary at the golden hour: high wind, cicadas, birds, a far bronze bell."""
    r = rng(201)
    mix = Mix(seconds)
    w1, w2 = _wind(seconds, r, 420, 0.5), _wind(seconds, r, 520, 0.5)
    mix.add_stereo(w1, w2, 0.35)
    c1, c2 = _cicadas(seconds, r), _cicadas(seconds, r)
    mix.add_stereo(c1, c2, 0.05)
    for _ in range(14):
        mix.add(_bird(r), r.uniform(0, seconds), r.uniform(0.02, 0.06), p=r.uniform(-0.9, 0.9))
    for t0 in (seconds * 0.3, seconds * 0.8):
        mix.add(bell(r.uniform(700, 900), 4.0, ratios=(1, 2.76, 5.4), decays=(1, .5, .3), amps=(1, .4, .2)), t0, 0.03, p=r.uniform(-0.6, 0.6))
    L, R = reverb_stereo(mix.L, mix.R, rt60=2.0, wet=0.2, loop=True, seed=21)
    return _master(L, R, -6.0)


def ambience_necropolis(seconds=36.0):
    """Necropolis of Irsu: dry desert wind, a low tomb drone, trickling sand, distant chimes."""
    r = rng(202)
    mix = Mix(seconds)
    w1, w2 = _wind(seconds, r, 300, 0.4, 0.06), _wind(seconds, r, 340, 0.4, 0.06)
    mix.add_stereo(w1, w2, 0.3)
    n = mix.n
    t = np.arange(n) / SR
    # drone frequencies chosen to fit whole cycles into the loop
    def loop_f(f):
        return round(f * seconds) / seconds
    drone = (sine(loop_f(55.0), n=n) + 0.6 * sine(loop_f(55.0 * 1.5 + 0.25), n=n) + 0.3 * sine(loop_f(110.5), n=n))
    drone *= 0.6 + 0.4 * smooth_random(n, r, 0.07, periodic=True)
    mix.add_stereo(drone, drone * 0.9, 0.08)
    s1 = periodic_noise(n, r, lo=4000, hi=11000) * (0.5 + 0.5 * smooth_random(n, r, 0.3, periodic=True)) ** 2
    s2 = periodic_noise(n, r, lo=4000, hi=11000) * (0.5 + 0.5 * smooth_random(n, r, 0.3, periodic=True)) ** 2
    mix.add_stereo(s1, s2, 0.04)
    for _ in range(5):
        f = mtof(r.choice([62, 65, 69, 70, 74]))
        mix.add(bell(f, 4.0, ratios=(1, 2.0, 3.01, 4.17), decays=(1, .6, .4, .3), amps=(1, .3, .2, .1)), r.uniform(0, seconds), 0.025, p=r.uniform(-0.8, 0.8))
    for _ in range(3):  # far whispers in the tombs
        d = r.uniform(1.0, 2.0)
        m = n_of(d)
        wsp = bandpass(white(m, r), 1200, 5000) * np.abs(smooth_random(m, r, 8)) * np.sin(np.pi * np.arange(m) / m) ** 2
        mix.add(formants(wsp, [700, 1500, 2600], [200, 300, 500], [1, .7, .4]), r.uniform(0, seconds), 0.12, p=r.uniform(-1, 1))
    L, R = reverb_stereo(mix.L, mix.R, rt60=3.5, wet=0.3, loop=True, seed=22, damp_hz=3500)
    return _master(L, R, -6.0)


def ambience_grove(seconds=36.0):
    """Veles' grove: leaves in the wind, creaking trunks, an owl, water dripping off roots."""
    r = rng(203)
    mix = Mix(seconds)
    n = mix.n
    for k in range(2):
        leaves = periodic_noise(n, r, lo=1500, hi=9000, beta=0.5)
        flutter = np.abs(periodic_noise(n, r, hi=12))
        gust = 0.5 + 0.5 * smooth_random(n, r, 0.1, periodic=True)
        x = leaves * (0.3 + flutter * 0.7) * gust ** 1.5
        if k == 0:
            l = x
        else:
            rr = x
    mix.add_stereo(l, rr, 0.12)
    w1, w2 = _wind(seconds, r, 250, 0.4, 0.05), _wind(seconds, r, 280, 0.4, 0.05)
    mix.add_stereo(w1, w2, 0.25)
    for _ in range(4):
        mix.add(_creak(r), r.uniform(0, seconds), 0.12, p=r.uniform(-0.9, 0.9))
    for t0 in (seconds * 0.15, seconds * 0.62):
        mix.add(_owl(r), t0 + r.uniform(-2, 2), 0.1, p=r.uniform(-0.7, 0.7))
    for _ in range(22):
        mix.add(_drip(r), r.uniform(0, seconds), r.uniform(0.02, 0.06), p=r.uniform(-0.8, 0.8))
    L, R = reverb_stereo(mix.L, mix.R, rt60=2.8, wet=0.28, loop=True, seed=23, damp_hz=4000)
    return _master(L, R, -6.0)


def ambience_storm(seconds=30.0):
    """Ash storm overlay: howling wind and hissing ash (thunder is separate one-shots)."""
    r = rng(204)
    mix = Mix(seconds)
    w1, w2 = _wind(seconds, r, 650, 0.8, 0.15), _wind(seconds, r, 700, 0.8, 0.15)
    mix.add_stereo(w1, w2, 0.5)
    n = mix.n
    t = np.arange(n) / SR
    howl_f = round(380 * seconds) / seconds
    howl = sine(howl_f * (1 + 0.0 * t), n=n)
    # moving whistle: band-passed noise at a wandering pitch
    fc = 600 * (1 + 0.5 * smooth_random(n, r, 0.1, periodic=True))
    whistle = sweep_filter(np.concatenate([white(n, r)] * 2), "band", np.concatenate([fc, fc]), q=12)[n:]
    mix.add_stereo(whistle, np.roll(whistle, n // 3), 0.06)
    ash1 = periodic_noise(n, r, lo=3000, hi=12000) * (0.5 + 0.5 * smooth_random(n, r, 0.4, periodic=True))
    ash2 = periodic_noise(n, r, lo=3000, hi=12000) * (0.5 + 0.5 * smooth_random(n, r, 0.4, periodic=True))
    mix.add_stereo(ash1, ash2, 0.06)
    del howl
    L, R = reverb_stereo(mix.L, mix.R, rt60=1.5, wet=0.15, loop=True, seed=24)
    return _master(L, R, -4.0)
