"""Procedural weather and water sounds for MythFPS: water splashes and the rain bed.
Same conventions as audio_sfx.py (mono one-shots at 48 kHz) and audio_music.py
(seamless stereo ambience loops). Registered in audio.py (cues Splash, AmbRain)."""
import numpy as np
from audio_dsp import *  # noqa: F401,F403


def _r(seed):
    return rng(5000 + seed)


def _chirp(f0, f1, dur, tau):
    """Rising sine: the 'bloop' of a bubble closing after a drop or a stone."""
    n = n_of(dur)
    t = np.arange(n) / n
    f = f0 * (f1 / f0) ** t
    return sine(f) * env_exp(n, tau)


def splash(seed):
    """Something hits water: a slap, a bubble chirp and falling droplets."""
    r = _r(seed)
    p = r.uniform(0.85, 1.15)
    n = n_of(1.1)
    out = np.zeros(n)
    slap = bandpass(white(n_of(0.12), r), 500 * p, 5000 * p) * env_points(n_of(0.12), [(0, 0), (0.002, 1), (0.03, 0.35), (0.12, 0)])
    place(out, slap, 0, 0.9)
    body = lowpass(white(n_of(0.35), r), 900 * p) * env_exp(n_of(0.35), 0.08)
    place(out, body, n_of(0.005), 0.6)
    for k in range(int(r.integers(2, 5))):
        f0 = r.uniform(500, 900) * p
        place(out, _chirp(f0, f0 * r.uniform(1.6, 2.4), r.uniform(0.04, 0.09), 0.025), n_of(r.uniform(0.01, 0.12)), r.uniform(0.25, 0.5))
    # droplets raining back down
    for _ in range(int(r.integers(14, 26))):
        t0 = r.uniform(0.12, 0.85)
        f0 = r.uniform(1200, 3200)
        drop = _chirp(f0, f0 * 1.5, 0.025, 0.008) * 0.6
        place(drop, bandpass(white(n_of(0.01), r), 2000, 8000) * env_exp(n_of(0.01), 0.002), 0, 0.4)
        place(out, drop, n_of(t0), r.uniform(0.05, 0.25) * np.exp(-(t0 - 0.12) * 2.0))
    out = highpass(out, 60)
    return normalize(fade(trim_silence(reverb(out, 0.6, 0.12, seed=seed), -50), 0.001, 0.08), -1.5)


def rain_loop(seconds=24.0):
    """Seamless stereo rain bed: steady hiss, patter on stone and leaves, distant roar."""
    r = rng(5301)
    n = n_of(seconds)
    chans = []
    for side in range(2):
        hiss = periodic_noise(n, r, lo=1500, hi=11000, beta=0.6) * 0.22
        roar = periodic_noise(n, r, lo=80, hi=900, beta=1.2) * 0.35
        swell = 0.8 + 0.2 * smooth_random(n, r, 0.08, periodic=True)
        x = (hiss + roar) * swell
        # individual drops on stone (bright ticks) and leaves (dull pats)
        for _ in range(int(seconds * 90)):
            gd = r.uniform(0.002, 0.008)
            f = r.uniform(1800, 7000)
            g = bandpass(white(n_of(gd), r), f * 0.7, f * 1.4) * env_exp(n_of(gd), gd * 0.3)
            place(x, g, int(r.uniform(0, n)), r.uniform(0.2, 1.2), wrap=True)
        for _ in range(int(seconds * 25)):
            gd = r.uniform(0.01, 0.03)
            g = lowpass(white(n_of(gd), r), r.uniform(500, 1200)) * env_exp(n_of(gd), gd * 0.25)
            place(x, g, int(r.uniform(0, n)), r.uniform(0.3, 1.0), wrap=True)
        chans.append(x)
    L, R = reverb_stereo(chans[0], chans[1], rt60=1.2, wet=0.12, loop=True, seed=31)
    m = max(np.max(np.abs(L)), np.max(np.abs(R))) + 1e-9
    g = 10 ** (-4.0 / 20) / m
    return np.stack([L * g, R * g])
