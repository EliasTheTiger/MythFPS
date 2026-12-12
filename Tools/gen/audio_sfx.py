"""Procedural sound effects for MythFPS: weapons, impacts, movement, world, UI.
Every function returns mono float audio at 48 kHz; `seed` makes the variants."""
import numpy as np
from audio_dsp import *  # noqa: F401,F403


def _r(seed):
    return rng(1000 + seed)


def thump(freq0, freq1, dur, tau, sr=SR):
    """Pitch-dropping sine: the body of a hit."""
    n = n_of(dur, sr)
    f = freq1 + (freq0 - freq1) * np.exp(-np.arange(n) / (0.03 * sr))
    return sine(f) * env_exp(n, tau)


def burst(r, dur, lo, hi, tau, sr=SR):
    n = n_of(dur, sr)
    return bandpass(white(n, r), lo, hi, sr) * env_exp(n, tau)


def grains(r, dur, count, lo, hi, gdur=(0.004, 0.02), density_tau=None, amp=(0.2, 1.0), sr=SR):
    """Debris / crackle: many tiny filtered clicks scattered in time."""
    n = n_of(dur, sr)
    out = np.zeros(n)
    for _ in range(count):
        if density_tau:
            t0 = min(r.exponential(density_tau), dur * 0.95)
        else:
            t0 = r.uniform(0, dur * 0.95)
        gd = r.uniform(*gdur)
        gn = n_of(gd)
        f = r.uniform(lo, hi)
        g = bandpass(white(gn, r), f * 0.7, f * 1.4) * env_exp(gn, gd * 0.3)
        place(out, g, int(t0 * sr), r.uniform(*amp) * (np.exp(-t0 / density_tau) if density_tau else 1.0))
    return out


def whoosh(r, dur, f0, f1, q=1.2, peak_at=0.5):
    n = n_of(dur)
    t = np.arange(n) / n
    fc = f0 * (f1 / f0) ** t
    e = np.where(t < peak_at, (t / peak_at) ** 2, ((1 - t) / (1 - peak_at)) ** 1.5)
    return sweep_filter(pink(n, r), "band", fc, q=q) * e


def finish(x, peak_db=-1.0, tail=0.01):
    x = highpass(x, 25)  # no DC or sub-rumble drift
    return normalize(fade(trim_silence(x, -50), 0.0015, tail), peak_db)


# ============================================================================ weapons
def sling_fire(seed):
    """Guild sling-thrower: leather snap, bronze cam click, stone leaving with a whoosh."""
    r = _r(seed)
    p = r.uniform(0.92, 1.08)
    n = n_of(0.45)
    out = np.zeros(n)
    snap = burst(r, 0.05, 1800 * p, 6500 * p, 0.006)
    place(out, snap, 0, 1.0)
    click = modes([2300 * p, 3720 * p, 5150 * p, 7900 * p], [0.012, 0.009, 0.006, 0.004], [1, .7, .5, .3], 0.06, r=r)
    place(out, click, n_of(0.004), 0.55)
    place(out, thump(180 * p, 70, 0.12, 0.035), 0, 0.9)
    place(out, whoosh(r, 0.28, 700 * p, 2600 * p, q=1.5, peak_at=0.25), n_of(0.01), 0.45)
    # the ichor drum hums a little
    hum = sine(120 * p, 0.2) * env_exp(n_of(0.2), 0.05) * 0.15
    place(out, hum, 0)
    out = reverb(out, 0.5, 0.12, seed=seed)
    return finish(out)


def sling_ricochet(seed):
    """Alt fire: charged ichor stone that rings and whines off walls."""
    r = _r(seed)
    base = sling_fire(seed + 50) * 0.8
    n = n_of(0.9)
    out = np.zeros(n)
    place(out, base, 0)
    t = tt(0.6)
    f = 3800 * np.exp(-t * 2.2) + 900
    zap = np.sin(2 * np.pi * np.cumsum(f * (1 + 0.04 * np.sin(2 * np.pi * 38 * t))) / SR)
    zap = zap * env_exp(len(t), 0.18) * 0.35
    place(out, zap, n_of(0.02))
    shimmer = bell(1450 * r.uniform(0.95, 1.05), 0.7, ratios=(1, 2.01, 3.2, 4.9)) * 0.25
    place(out, shimmer, n_of(0.01))
    out = reverb(out, 0.9, 0.2, seed=seed)
    return finish(out)


def bolt_fire(seed):
    """Gastraphetes: heavy string release, wooden stock knock, bolt hiss."""
    r = _r(seed)
    p = r.uniform(0.94, 1.06)
    n = n_of(0.8)
    out = np.zeros(n)
    s = pluck(98 * p, 0.6, r=r, bright=0.9, decay=0.985)
    place(s, pluck(147 * p, 0.5, r=r, bright=0.8, decay=0.98), 0, 0.5)
    place(out, drive(s * 2.5, 2.0) * 0.6, 0)
    place(out, thump(240 * p, 90, 0.18, 0.05), 0, 1.0)
    place(out, burst(r, 0.04, 800, 4000, 0.008), 0, 0.9)
    wood = modes([410 * p, 690 * p, 1130 * p], [0.05, 0.035, 0.02], [1, .6, .4], 0.15, r=r)
    place(out, wood, n_of(0.003), 0.5)
    place(out, whoosh(r, 0.35, 1500, 900, q=2.0, peak_at=0.15), n_of(0.02), 0.35)
    out = reverb(out, 0.6, 0.14, seed=seed)
    return finish(out)


def bolt_alt(seed):
    """Ichor bolt: release plus a bubbling, fizzing charge."""
    r = _r(seed)
    base = bolt_fire(seed + 30)
    n = n_of(1.1)
    out = np.zeros(n)
    place(out, base, 0, 0.8)
    t = tt(0.8)
    fm = sine(70 + 30 * t, n=len(t)) * 200
    sizzle = np.sin(2 * np.pi * np.cumsum(260 + fm) / SR) * env_ar(len(t), 0.01, 0.75)
    place(out, highpass(sizzle, 200) * 0.3, 0)
    place(out, grains(r, 0.8, 90, 2500, 9000, density_tau=0.3, amp=(0.1, 0.5)), n_of(0.01), 0.4)
    out = reverb(out, 0.9, 0.18, seed=seed)
    return finish(out)


def reload_sling(seed):
    """Drum spun on a ratchet, stones rattle in, cam snaps shut (about 1.4 s)."""
    r = _r(seed)
    n = n_of(1.45)
    out = np.zeros(n)
    t0 = 0.05
    for i in range(14):  # ratchet
        c = modes([3100 * r.uniform(.9, 1.1), 5200, 6900], [0.006, 0.004, 0.003], [1, .5, .3], 0.03, r=r)
        place(out, c, n_of(t0 + i * 0.045), 0.35 + 0.1 * r.uniform())
    for i in range(7):  # stones rattling into the drum
        k = modes([1700 * r.uniform(.8, 1.3), 2900 * r.uniform(.8, 1.2)], [0.02, 0.012], [1, .6], 0.05, r=r)
        place(out, k, n_of(0.75 + i * 0.05 + r.uniform(0, 0.02)), 0.4)
    place(out, burst(r, 0.3, 300, 2500, 0.12) * 0.25, n_of(0.72))
    shut = modes([1800, 2950, 4400, 6100], [0.04, 0.03, 0.02, 0.012], [1, .8, .5, .3], 0.12, r=r)
    place(out, shut, n_of(1.3), 0.9)
    place(out, thump(200, 90, 0.08, 0.02), n_of(1.3), 0.6)
    return finish(reverb(out, 0.4, 0.1, seed=seed))


def reload_bolt(seed):
    """Belly-bow spanned on its slider: creak of wood, pawls clicking, bolt seated (0.85 s)."""
    r = _r(seed)
    n = n_of(1.3)
    out = np.zeros(n)
    m = n_of(0.6)
    tcur = np.arange(m) / SR
    f0 = 95 + 30 * tcur + 6 * np.sin(2 * np.pi * 3 * tcur)
    creak = glottal(f0, r=r, n=m, jitter=0.05, open_q=0.3)
    creak = formants(creak, [600, 1400, 2600], [200, 300, 500], [1, .6, .3]) * env_points(m, [(0, 0), (0.05, 1), (0.5, 0.7), (0.6, 0)])
    place(out, creak * 0.5, n_of(0.05))
    for i in range(6):
        c = modes([2400 * r.uniform(.95, 1.05), 4100, 6200], [0.01, 0.006, 0.004], [1, .5, .3], 0.04, r=r)
        place(out, c, n_of(0.08 + i * 0.09), 0.5)
    seat = modes([620, 1050, 1880], [0.04, 0.03, 0.02], [1, .6, .4], 0.12, r=r)
    place(out, seat, n_of(0.72), 0.8)
    place(out, burst(r, 0.05, 1500, 6000, 0.01), n_of(0.72), 0.5)
    return finish(reverb(out, 0.4, 0.1, seed=seed))


def weapon_equip(seed):
    r = _r(seed)
    n = n_of(0.5)
    out = np.zeros(n)
    place(out, whoosh(r, 0.25, 500, 2200, q=1.0, peak_at=0.6), 0, 0.5)
    place(out, modes([1500, 2600, 4300], [0.04, 0.025, 0.015], [1, .6, .4], 0.12, r=r), n_of(0.22), 0.8)
    place(out, burst(r, 0.12, 300, 1600, 0.04), n_of(0.2), 0.3)
    return finish(out)


# ============================================================================ impacts
def impact_stone(seed):
    r = _r(seed)
    n = n_of(0.5)
    out = np.zeros(n)
    place(out, burst(r, 0.02, 1200, 9000, 0.003), 0, 1.0)
    place(out, thump(320 * r.uniform(.8, 1.2), 110, 0.1, 0.025), 0, 0.6)
    place(out, grains(r, 0.4, 22, 1800, 7000, density_tau=0.08, amp=(0.1, 0.5)), n_of(0.01), 0.7)
    place(out, burst(r, 0.3, 400, 3000, 0.06) * 0.25, 0)
    return finish(reverb(out, 0.6, 0.15, seed=seed))


def impact_flesh(seed):
    r = _r(seed)
    n = n_of(0.35)
    out = np.zeros(n)
    place(out, lowpass(white(n_of(0.08), r), 900) * env_exp(n_of(0.08), 0.02), 0, 1.0)
    place(out, thump(140 * r.uniform(.85, 1.15), 55, 0.15, 0.04), 0, 0.9)
    m = n_of(0.18)
    fc = np.linspace(1400, 380, m) * r.uniform(0.85, 1.15)
    squelch = sweep_filter(white(m, r), "band", fc, q=3.0) * env_ar(m, 0.01, 0.17)
    place(out, squelch, n_of(0.01), 0.5)
    return finish(out, -2.0)


def impact_weak(seed):
    """Weak point: flesh crunch plus a bright divine 'ting' the player learns to love."""
    r = _r(seed)
    n = n_of(0.8)
    out = np.zeros(n)
    place(out, impact_flesh(seed + 10), 0, 0.7)
    f = 1760 * r.uniform(0.98, 1.02)
    place(out, bell(f, 0.6, ratios=(1, 2.0, 2.98, 4.2), decays=(1, .5, .3, .2), amps=(1, .4, .25, .1)), 0, 0.5)
    place(out, burst(r, 0.01, 4000, 12000, 0.002), 0, 0.4)
    return finish(reverb(out, 0.7, 0.12, seed=seed))


def impact_bolt(seed):
    r = _r(seed)
    n = n_of(0.5)
    out = np.zeros(n)
    place(out, thump(260 * r.uniform(.9, 1.1), 120, 0.12, 0.03), 0, 1.0)
    place(out, burst(r, 0.03, 900, 6000, 0.005), 0, 0.8)
    t = tt(0.35)
    quiver = np.sin(2 * np.pi * 310 * r.uniform(.9, 1.1) * t) * env_exp(len(t), 0.08) * (1 + 0.6 * np.sin(2 * np.pi * 22 * t))
    place(out, quiver * 0.3, n_of(0.005))
    place(out, grains(r, 0.25, 8, 1500, 5000, density_tau=0.05, amp=(0.1, 0.4)), 0, 0.5)
    return finish(reverb(out, 0.5, 0.12, seed=seed))


def explosion(seed, big=1.0):
    r = _r(seed)
    dur = 2.4
    n = n_of(dur)
    out = np.zeros(n)
    boom = thump(90 * r.uniform(.9, 1.1), 34, dur, 0.45)
    place(out, boom, 0, 1.0)
    body = lowpass(brown(n, r), 700) * env_points(n, [(0, 0), (0.008, 1), (0.25, 0.5), (dur, 0)]) ** 1.5
    place(out, body, 0, 0.9)
    place(out, burst(r, 0.12, 800, 10000, 0.03), 0, 0.8)
    place(out, grains(r, 1.6, 120, 900, 7000, density_tau=0.45, amp=(0.1, 0.6)), n_of(0.03), 0.5)
    hiss = bandpass(white(n, r), 2500, 8000) * env_points(n, [(0, 0), (0.05, 0.4), (1.2, 0.05), (dur, 0)])
    place(out, hiss, 0, 0.25)
    out = drive(out * 1.5, 1.6)
    return finish(reverb(out, 1.8, 0.25, seed=seed, damp_hz=3000), tail=0.3)


# ============================================================================ movement
def step_stone(seed):
    r = _r(seed)
    n = n_of(0.22)
    out = np.zeros(n)
    heel = lowpass(white(n_of(0.04), r), 2500) * env_exp(n_of(0.04), 0.008)
    place(out, heel, 0, 1.0)
    place(out, thump(110 * r.uniform(.9, 1.1), 60, 0.06, 0.015), 0, 0.6)
    toe = bandpass(white(n_of(0.05), r), 600, 5000) * env_exp(n_of(0.05), 0.01)
    place(out, toe, n_of(0.03 + r.uniform(0, 0.015)), 0.5)
    place(out, grains(r, 0.12, 6, 2500, 7000, gdur=(0.002, 0.006), amp=(0.05, 0.25)), n_of(0.01), 0.6)
    return finish(reverb(out, 0.5, 0.1, seed=seed), -3.0)


def step_grass(seed):
    r = _r(seed)
    n = n_of(0.3)
    out = np.zeros(n)
    place(out, lowpass(white(n_of(0.05), r), 900) * env_exp(n_of(0.05), 0.012), 0, 0.6)
    rustle = bandpass(white(n_of(0.25), r), 1800, 6500) * env_ar(n_of(0.25), 0.02, 0.22)
    rustle *= 0.6 + 0.4 * np.abs(smooth_random(len(rustle), r, 80))
    place(out, rustle, n_of(0.005), 0.5)
    place(out, grains(r, 0.2, 18, 2500, 8000, gdur=(0.002, 0.008), amp=(0.05, 0.3)), 0, 0.6)
    return finish(out, -4.0)


def jump(seed):
    r = _r(seed)
    n = n_of(0.35)
    out = np.zeros(n)
    place(out, whoosh(r, 0.3, 400, 1400, q=0.8, peak_at=0.3), 0, 0.6)
    place(out, step_stone(seed + 40), 0, 0.5)
    return finish(out, -4.0)


def land(seed):
    r = _r(seed)
    n = n_of(0.45)
    out = np.zeros(n)
    place(out, thump(120, 50, 0.2, 0.05), 0, 1.0)
    place(out, lowpass(white(n_of(0.08), r), 1800) * env_exp(n_of(0.08), 0.015), 0, 0.9)
    place(out, grains(r, 0.3, 16, 1500, 6000, density_tau=0.07, amp=(0.1, 0.4)), n_of(0.01), 0.6)
    return finish(reverb(out, 0.5, 0.12, seed=seed), -2.0)


def dash(seed):
    """Spark-fuelled dash: rushing air with a bright golden shimmer."""
    r = _r(seed)
    n = n_of(0.6)
    out = np.zeros(n)
    place(out, whoosh(r, 0.5, 300, 3200, q=1.1, peak_at=0.35), 0, 1.0)
    t = tt(0.45)
    sh = sum(np.sin(2 * np.pi * f * (1 + 0.6 * t) * t) for f in (1320, 1980, 2640)) / 3
    place(out, sh * env_ar(len(t), 0.02, 0.4) * 0.15, n_of(0.02))
    return finish(reverb(out, 0.8, 0.15, seed=seed), -2.0)


def slide(seed):
    r = _r(seed)
    n = n_of(0.8)
    g = bandpass(white(n, r), 300, 3500) * env_points(n, [(0, 0), (0.05, 1), (0.6, 0.6), (0.8, 0)])
    g *= 0.7 + 0.3 * np.abs(smooth_random(n, r, 40))
    g += grains(r, 0.8, 40, 2000, 7000, gdur=(0.002, 0.006), amp=(0.05, 0.3))
    return finish(g, -3.0)


# ============================================================================ world
def break_stone(seed):
    """A column gives way: crack, grinding, tumbling blocks."""
    r = _r(seed)
    dur = 2.4
    n = n_of(dur)
    out = np.zeros(n)
    place(out, burst(r, 0.05, 600, 9000, 0.008), 0, 1.0)
    place(out, thump(160, 45, 0.6, 0.18), 0, 1.0)
    grind = bandpass(brown(n_of(1.0), r), 120, 900) * env_ar(n_of(1.0), 0.05, 0.9)
    place(out, grind, n_of(0.05), 0.6)
    for i in range(7):
        t0 = 0.3 + i * r.uniform(0.12, 0.3)
        place(out, thump(r.uniform(90, 200), 45, 0.25, 0.06), n_of(t0), r.uniform(0.3, 0.8))
        place(out, burst(r, 0.03, 500, 4000, 0.008), n_of(t0), 0.4)
    place(out, grains(r, 2.0, 160, 1200, 7000, density_tau=0.6, amp=(0.05, 0.4)), n_of(0.05), 0.6)
    return finish(reverb(out, 1.6, 0.22, seed=seed, damp_hz=3500), tail=0.2)


def break_pottery(seed):
    """An amphora shatters: bright ceramic pings over a dull knock."""
    r = _r(seed)
    n = n_of(0.9)
    out = np.zeros(n)
    place(out, thump(300, 140, 0.1, 0.03), 0, 0.7)
    place(out, burst(r, 0.03, 1500, 10000, 0.006), 0, 1.0)
    for _ in range(26):
        t0 = min(r.exponential(0.12), 0.7)
        f = r.uniform(2200, 8000)
        ping = modes([f, f * 1.47, f * 2.31], [0.025, 0.015, 0.01], [1, .5, .3], 0.08, r=r)
        place(out, ping, n_of(t0), r.uniform(0.1, 0.45) * np.exp(-t0 / 0.4))
    return finish(reverb(out, 0.7, 0.15, seed=seed))


def break_wood(seed):
    r = _r(seed)
    n = n_of(1.0)
    out = np.zeros(n)
    place(out, burst(r, 0.05, 400, 5000, 0.01), 0, 1.0)
    place(out, thump(180, 80, 0.15, 0.04), 0, 0.8)
    for _ in range(9):
        t0 = r.uniform(0, 0.35)
        f = r.uniform(300, 1200)
        crack = modes([f, f * 1.9, f * 3.1], [0.03, 0.02, 0.01], [1, .5, .3], 0.08, r=r)
        place(crack, burst(r, 0.02, 800, 4000, 0.004), 0, 0.5)
        place(out, crack, n_of(t0), r.uniform(0.2, 0.6))
    place(out, grains(r, 0.8, 40, 900, 4000, density_tau=0.25, amp=(0.05, 0.3)), 0, 0.5)
    return finish(reverb(out, 0.6, 0.15, seed=seed))


def fire_ignite(seed):
    r = _r(seed)
    n = n_of(1.6)
    out = np.zeros(n)
    m = n_of(0.6)
    fc = np.geomspace(180, 3500, m)
    whoomp = sweep_filter(pink(m, r), "low", fc, q=1.0) * env_points(m, [(0, 0), (0.12, 1), (0.6, 0.3)])
    place(out, whoomp, 0, 1.0)
    place(out, thump(80, 40, 0.5, 0.15), 0, 0.6)
    place(out, grains(r, 1.4, 70, 1200, 6000, density_tau=0.5, amp=(0.05, 0.5)), n_of(0.1), 0.5)
    return finish(reverb(out, 0.8, 0.15, seed=seed), tail=0.2)


def fire_loop(seed):
    """Seamless 8 s burning loop: low roar, licking flames, crackle."""
    r = _r(seed)
    L = n_of(8.0)
    roar = periodic_noise(L, r, lo=40, hi=500, beta=1.0)
    lick = periodic_noise(L, r, lo=300, hi=2500, beta=1.0) * (0.6 + 0.4 * smooth_random(L, r, 3, periodic=True))
    hiss = periodic_noise(L, r, lo=3000, hi=9000) * 0.12
    out = roar * 0.7 + lick * 0.35 + hiss
    for _ in range(170):
        t0 = int(r.uniform(0, L))
        gd = r.uniform(0.002, 0.012)
        f = r.uniform(1500, 7000)
        g = bandpass(white(n_of(gd), r), f * 0.7, f * 1.3) * env_exp(n_of(gd), gd * 0.25)
        place(out, g, t0, r.uniform(0.5, 2.5), wrap=True)
    for _ in range(12):  # pops
        t0 = int(r.uniform(0, L))
        place(out, thump(r.uniform(300, 700), 150, 0.05, 0.01) * 2.0, t0, 1.0, wrap=True)
    return normalize(out, -3.0)


def forge_heat(seed):
    """Spark power: the forge god's breath - rising shimmer, anvil clang, fire burst."""
    r = _r(seed)
    n = n_of(1.8)
    out = np.zeros(n)
    t = tt(0.35)
    rise = sum(np.sin(2 * np.pi * np.cumsum(f * (1 + 2.0 * t ** 2)) / SR) for f in (330, 495, 660, 990)) / 4
    place(out, rise * env_ar(len(t), 0.3, 0.05) * 0.4, 0)
    clang = bell(392 * r.uniform(0.98, 1.02), 1.4, ratios=(1, 2.71, 4.13, 5.95, 8.3), decays=(1, .6, .4, .3, .2), amps=(1, .7, .5, .35, .2))
    place(out, clang, n_of(0.32), 0.7)
    place(out, fire_ignite(seed + 5), n_of(0.3), 0.7)
    return finish(reverb(out, 1.2, 0.2, seed=seed), tail=0.2)


def thunder(seed, near=True):
    r = _r(seed)
    dur = 7.0
    n = n_of(dur)
    out = np.zeros(n)
    start = 0.0 if near else r.uniform(0.2, 0.5)
    if near:
        crack = bandpass(white(n_of(0.35), r), 700, 6000) * env_points(n_of(0.35), [(0, 0), (0.003, 1), (0.05, 0.5), (0.35, 0)])
        crack *= 0.5 + 0.5 * np.abs(smooth_random(len(crack), r, 300))
        place(out, crack, 0, 1.0)
    rum = lowpass(brown(n, r), 260 if near else 160, order=2)
    shape = np.abs(smooth_random(n, r, 2.5)) ** 1.5
    e = env_points(n, [(0, 0), (start + 0.08, 1), (2.0, 0.6), (dur, 0)])
    out += rum * shape * e * (1.4 if near else 1.0)
    out = drive(out, 1.4)
    return finish(reverb(out, 3.0, 0.35, seed=seed, damp_hz=2000), tail=0.8)


def shield_break(seed):
    r = _r(seed)
    n = n_of(1.2)
    out = np.zeros(n)
    place(out, bell(520, 1.0, ratios=(1, 1.63, 2.45, 3.82, 5.1), decays=(1, .7, .5, .3, .2), amps=(1, .8, .6, .4, .3)), 0, 0.7)
    place(out, break_wood(seed + 3), 0, 0.6)
    place(out, burst(r, 0.04, 2000, 10000, 0.008), 0, 0.8)
    return finish(reverb(out, 0.9, 0.18, seed=seed))


def orb_cast(seed):
    """Scarab priest's sun orb leaving the hands: whooming FM swell."""
    r = _r(seed)
    t = tt(0.7)
    car = 180 * r.uniform(.9, 1.1) * (1 + 0.8 * t)
    mod = np.sin(2 * np.pi * np.cumsum(car * 1.5) / SR) * 300 * np.exp(-t * 3)
    x = np.sin(2 * np.pi * np.cumsum(car + mod) / SR) * env_ar(len(t), 0.05, 0.6)
    x += whoosh(r, 0.7, 400, 2500, peak_at=0.2) * 0.5
    return finish(reverb(x, 0.9, 0.2, seed=seed))


def wisp_cast(seed):
    """Navka's will-o'-wisp: ghostly glide with a breathy tail."""
    r = _r(seed)
    t = tt(0.9)
    f = 900 * r.uniform(.9, 1.1) * (1 + 0.5 * np.sin(2 * np.pi * 1.2 * t)) * np.exp(-t * 0.6)
    x = np.sin(2 * np.pi * np.cumsum(f * (1 + 0.02 * np.sin(2 * np.pi * 7 * t))) / SR)
    x = x * env_ar(len(t), 0.08, 0.8) * 0.5 + whoosh(r, 0.9, 1200, 500, q=2.5, peak_at=0.3) * 0.6
    return finish(reverb(x, 1.6, 0.35, seed=seed))


def orb_impact(seed):
    r = _r(seed)
    n = n_of(0.8)
    out = np.zeros(n)
    place(out, thump(200, 70, 0.3, 0.06), 0, 0.8)
    t = tt(0.6)
    fizz = bandpass(white(len(t), r), 1500, 7000) * env_exp(len(t), 0.15) * (0.6 + 0.4 * np.sin(2 * np.pi * 45 * t))
    place(out, fizz, 0, 0.5)
    place(out, burst(r, 0.05, 500, 5000, 0.01), 0, 0.7)
    return finish(reverb(out, 0.8, 0.2, seed=seed))


# ============================================================================ boss world
def boss_slam(seed):
    r = _r(seed)
    dur = 2.5
    n = n_of(dur)
    out = np.zeros(n)
    place(out, thump(70, 28, dur, 0.5), 0, 1.0)
    place(out, burst(r, 0.08, 300, 6000, 0.02), 0, 1.0)
    place(out, lowpass(brown(n, r), 400) * env_points(n, [(0, 0), (0.01, 1), (1.5, 0.2), (dur, 0)]), 0, 0.8)
    place(out, grains(r, 1.8, 140, 700, 5000, density_tau=0.5, amp=(0.1, 0.6)), n_of(0.05), 0.6)
    out = drive(out * 1.6, 1.8)
    return finish(reverb(out, 2.2, 0.3, seed=seed, damp_hz=2500), tail=0.3)


def shockwave(seed):
    r = _r(seed)
    m = n_of(1.8)
    fc = np.geomspace(1800, 120, m)
    x = sweep_filter(pink(m, r), "band", fc, q=1.4) * env_points(m, [(0, 0), (0.05, 1), (1.8, 0)])
    x += lowpass(brown(m, r), 150) * env_ar(m, 0.05, 1.7) * 0.7
    return finish(reverb(x, 1.5, 0.25, seed=seed), tail=0.3)


def geyser_warn(seed):
    """Sap boiling up under the floor: rising bubbling rumble."""
    r = _r(seed)
    n = n_of(1.4)
    out = lowpass(brown(n, r), 300) * env_points(n, [(0, 0), (1.3, 1), (1.4, 0.8)]) * 0.7
    for _ in range(60):
        t0 = r.uniform(0, 1.3)
        f = r.uniform(150, 500) * (1 + t0)
        b = sine(np.linspace(f, f * 1.8, n_of(0.04))) * env_ar(n_of(0.04), 0.005, 0.035)
        place(out, b, n_of(t0), r.uniform(0.2, 0.6) * (0.3 + t0 / 1.3))
    return finish(out, -2.0, tail=0.05)


def geyser_erupt(seed):
    r = _r(seed)
    n = n_of(1.8)
    out = np.zeros(n)
    place(out, thump(110, 40, 0.6, 0.15), 0, 0.9)
    jet = bandpass(white(n, r), 400, 6000) * env_points(n, [(0, 0), (0.02, 1), (0.6, 0.6), (1.8, 0)])
    place(out, jet, 0, 0.8)
    place(out, grains(r, 1.5, 80, 1500, 7000, density_tau=0.5, amp=(0.1, 0.5)), n_of(0.2), 0.5)
    return finish(reverb(out, 1.2, 0.2, seed=seed), tail=0.2)


def summon(seed):
    """Earth splits and something climbs out: rumble plus a choir-like swell."""
    r = _r(seed)
    dur = 2.2
    n = n_of(dur)
    out = lowpass(brown(n, r), 200) * env_ar(n, 0.6, 1.6) * 0.9
    t = tt(dur)
    for f in (73.4, 110, 146.8, 155.6):
        out += saw(f * (1 + 0.003 * np.sin(2 * np.pi * r.uniform(3, 6) * t)), n=n) * env_ar(n, 0.8, 1.4) * 0.08
    out = lowpass(out, 1500)
    place(out, break_stone(seed + 9), n_of(0.6), 0.5)
    return finish(reverb(out, 2.0, 0.3, seed=seed), tail=0.3)


# ============================================================================ UI and rewards
def ui_click(seed):
    r = _r(seed)
    x = modes([1250, 2700, 4100], [0.02, 0.01, 0.006], [1, .4, .2], 0.07, r=r)
    place(x, burst(r, 0.01, 2000, 8000, 0.002), 0, 0.3)
    return finish(x, -6.0)


def ui_hover(seed):
    r = _r(seed)
    x = modes([2600, 5200], [0.008, 0.004], [1, .3], 0.03, r=r)
    return finish(x, -14.0)


def ui_back(seed):
    r = _r(seed)
    n = n_of(0.15)
    out = np.zeros(n)
    place(out, modes([900, 1900], [0.02, 0.01], [1, .4], 0.06, r=r), 0, 1.0)
    place(out, modes([700, 1500], [0.025, 0.012], [1, .4], 0.07, r=r), n_of(0.05), 0.8)
    return finish(out, -7.0)


def hitmarker(seed):
    r = _r(seed)
    x = modes([3300, 5600], [0.01, 0.005], [1, .5], 0.04, r=r)
    place(x, burst(r, 0.008, 3000, 9000, 0.0015), 0, 0.5)
    return finish(x, -8.0)


def killmarker(seed):
    r = _r(seed)
    n = n_of(0.5)
    out = np.zeros(n)
    place(out, thump(220, 120, 0.1, 0.03), 0, 0.6)
    place(out, bell(880, 0.45, ratios=(1, 2.0, 3.0), decays=(1, .5, .3), amps=(1, .3, .15)), 0, 0.6)
    place(out, bell(1318.5, 0.4, ratios=(1, 2.0, 3.0), decays=(1, .5, .3), amps=(1, .3, .15)), n_of(0.06), 0.5)
    return finish(out, -5.0)


def pickup(seed):
    """Ichor / bronze picked up: quick rising lyre arpeggio."""
    r = _r(seed)
    notes = [587.3, 740.0, 880.0, 1174.7]
    n = n_of(0.8)
    out = np.zeros(n)
    for i, f in enumerate(notes):
        place(out, pluck(f, 0.6, r=r, bright=0.7, decay=0.997), n_of(i * 0.055), 0.6)
    return finish(reverb(out, 0.9, 0.2, seed=seed), -4.0)


def altar(seed):
    """Altar awakened: deep chime and stone rumble."""
    r = _r(seed)
    n = n_of(3.2)
    out = np.zeros(n)
    place(out, lowpass(brown(n_of(1.6), r), 180) * env_ar(n_of(1.6), 0.2, 1.3), 0, 0.8)
    place(out, bell(146.8, 3.0, ratios=(1, 2.0, 3.01, 4.17, 5.43), decays=(1, .8, .5, .35, .25), amps=(1, .6, .4, .3, .2)), n_of(0.15), 0.7)
    place(out, bell(220, 2.6, ratios=(1, 2.0, 3.01), decays=(1, .6, .4), amps=(1, .4, .2)), n_of(0.35), 0.4)
    return finish(reverb(out, 2.5, 0.35, seed=seed), tail=0.4)


def lore(seed):
    """Lore tablet read: parchment rustle and a soft lyre chord."""
    r = _r(seed)
    n = n_of(2.0)
    out = np.zeros(n)
    place(out, bandpass(white(n_of(0.4), r), 2000, 6000) * env_ar(n_of(0.4), 0.05, 0.35) * 0.15, 0)
    for i, f in enumerate([293.7, 440.0, 587.3, 698.5]):
        place(out, pluck(f, 1.6, r=r, bright=0.5, decay=0.998), n_of(0.15 + i * 0.09), 0.5)
    return finish(reverb(out, 1.5, 0.3, seed=seed), -4.0, tail=0.3)


def discovery(seed):
    """New region / landmark: swelling drone and a lyre phrase (stinger, music bus)."""
    r = _r(seed)
    dur = 4.5
    n = n_of(dur)
    t = tt(dur)
    out = np.zeros(n)
    for f, a in ((73.42, 0.3), (110.0, 0.25), (146.83, 0.2), (220.0, 0.12)):
        v = saw(f * (1 + 0.002 * np.sin(2 * np.pi * r.uniform(4, 6) * t)), n=n)
        out += lowpass(v, 900) * a
    out *= env_ar(n, 1.2, 3.2, curve=2)
    phrase = [(0.3, 587.3), (0.55, 659.3), (0.8, 698.5), (1.05, 880.0), (1.6, 587.3)]
    for t0, f in phrase:
        place(out, pluck(f, 1.8, r=r, bright=0.6, decay=0.998), n_of(t0), 0.45)
    return finish(reverb(out, 2.8, 0.35, seed=seed), -3.0, tail=0.5)


def level_up(seed):
    r = _r(seed)
    n = n_of(2.4)
    out = np.zeros(n)
    for i, f in enumerate([293.7, 370.0, 440.0, 587.3, 740.0, 880.0]):
        place(out, pluck(f, 1.6, r=r, bright=0.7, decay=0.998), n_of(i * 0.07), 0.45)
    place(out, bell(1174.7, 1.8, ratios=(1, 2, 3), decays=(1, .5, .3), amps=(1, .3, .1)), n_of(0.42), 0.35)
    return finish(reverb(out, 2.0, 0.3, seed=seed), -3.0, tail=0.4)


# ============================================================================ combat feedback (melee, blunderbuss)
def blunderbuss_fire(seed):
    """Bronze blunderbuss: a black-powder-like ichor blast with a spray of shot."""
    r = _r(seed)
    n = n_of(1.6)
    out = np.zeros(n)
    place(out, thump(110 * r.uniform(.92, 1.08), 38, 0.6, 0.16), 0, 1.0)
    place(out, burst(r, 0.08, 300, 7000, 0.02), 0, 1.0)
    body = lowpass(brown(n_of(0.8), r), 900) * env_points(n_of(0.8), [(0, 0), (0.004, 1), (0.15, 0.35), (0.8, 0)])
    place(out, body, 0, 0.9)
    place(out, grains(r, 0.5, 40, 1500, 7000, density_tau=0.12, amp=(0.1, 0.5)), n_of(0.01), 0.5)
    ring = modes([420, 980, 1730], [0.12, 0.08, 0.05], [1, .6, .4], 0.4, r=r)
    place(out, ring, 0, 0.25)
    out = drive(out * 1.6, 1.8)
    return finish(reverb(out, 1.4, 0.22, seed=seed, damp_hz=3500), tail=0.2)


def reload_blunderbuss(seed):
    """Shot poured down the barrel, rammed, the hammer cocked."""
    r = _r(seed)
    n = n_of(1.9)
    out = np.zeros(n)
    for i in range(18):
        f = r.uniform(2500, 6000)
        place(out, modes([f, f * 1.5], [0.01, 0.006], [1, .4], 0.03, r=r), n_of(0.1 + i * 0.02 + r.uniform(0, 0.01)), r.uniform(0.15, 0.4))
    for i in range(2):
        place(out, whoosh(r, 0.2, 400, 1200, q=1.5), n_of(0.6 + i * 0.3), 0.4)
        place(out, thump(260, 140, 0.08, 0.02), n_of(0.78 + i * 0.3), 0.6)
    cock = modes([1900, 3100, 4700], [0.03, 0.02, 0.012], [1, .7, .4], 0.1, r=r)
    place(out, cock, n_of(1.45), 0.8)
    place(out, modes([1400, 2600], [0.03, 0.02], [1, .5], 0.1, r=r), n_of(1.55), 0.7)
    return finish(reverb(out, 0.4, 0.1, seed=seed))


def melee_hit(seed):
    """Bronze bracer strike landing: heavy thud, crunch, metal ring."""
    r = _r(seed)
    n = n_of(0.7)
    out = np.zeros(n)
    place(out, thump(150 * r.uniform(.9, 1.1), 50, 0.25, 0.06), 0, 1.0)
    place(out, impact_flesh(seed + 7), 0, 0.8)
    place(out, modes([880, 2050, 3400], [0.12, 0.07, 0.04], [1, .5, .3], 0.4, r=r), 0, 0.25)
    return finish(drive(out * 1.4, 1.5))


def melee_whiff(seed):
    r = _r(seed)
    return finish(whoosh(r, 0.3, 350, 1800, q=1.2, peak_at=0.45), -4.0)


def finisher(seed):
    """Brutal finisher: double impact, bone crack, divine swell."""
    r = _r(seed)
    n = n_of(2.0)
    out = np.zeros(n)
    place(out, melee_hit(seed + 1), 0, 0.9)
    place(out, melee_hit(seed + 2), n_of(0.16), 1.0)
    for _ in range(6):
        place(out, burst(r, 0.015, 1500, 6000, 0.003), n_of(0.17 + r.uniform(0, 0.05)), r.uniform(0.3, 0.7))
    t = tt(1.4)
    swell = sum(np.sin(2 * np.pi * f * t) for f in (293.7, 440.0, 587.3)) / 3 * env_ar(len(t), 0.25, 1.1)
    place(out, swell, n_of(0.2), 0.2)
    return finish(reverb(out, 1.4, 0.22, seed=seed), tail=0.2)


def perfect_dodge(seed):
    """Time-slow whoosh with a reversed shimmer."""
    r = _r(seed)
    n = n_of(1.0)
    out = np.zeros(n)
    place(out, whoosh(r, 0.6, 2400, 300, q=1.4, peak_at=0.2), 0, 0.8)
    t = tt(0.5)
    sh = sum(np.sin(2 * np.pi * f * t) for f in (1760, 2217, 2637)) / 3 * env_ar(len(t), 0.45, 0.05)
    place(out, sh, 0, 0.25)
    return finish(reverb(out, 1.2, 0.3, seed=seed), -2.0)


def poise_break(seed):
    """Enemy guard shattered: heavy crack and a falling bronze ring."""
    r = _r(seed)
    n = n_of(1.3)
    out = np.zeros(n)
    place(out, burst(r, 0.04, 800, 9000, 0.008), 0, 1.0)
    place(out, thump(200, 60, 0.3, 0.08), 0, 0.8)
    t = tt(1.1)
    f = 700 * np.exp(-t * 0.6)
    place(out, np.sin(2 * np.pi * np.cumsum(f) / SR) * env_exp(len(t), 0.35), 0, 0.4)
    return finish(reverb(out, 1.0, 0.2, seed=seed))


def streak_up(seed):
    r = _r(seed)
    n = n_of(1.0)
    out = np.zeros(n)
    for i, f in enumerate([587.3, 880.0, 1174.7]):
        place(out, bell(f, 0.7, ratios=(1, 2.0, 3.0), decays=(1, .5, .3), amps=(1, .3, .1)), n_of(i * 0.07), 0.5)
    return finish(reverb(out, 1.0, 0.2, seed=seed), -4.0)
