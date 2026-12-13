"""Small DSP toolkit for the procedural sound of MythFPS (numpy + scipy, no samples).
Everything here builds sound from math: oscillators, noise, filters, envelopes, reverb."""
import os, wave
import numpy as np
from scipy import signal

SR = 48000  # default rate for effects; music/ambience pass their own


def rng(seed):
    return np.random.default_rng(seed)


def tt(dur, sr=SR):
    return np.arange(int(round(dur * sr))) / sr


def n_of(dur, sr=SR):
    return int(round(dur * sr))


# ----------------------------------------------------------------------------- noise
def white(n, r):
    return r.standard_normal(n)


def colored(n, r, beta):
    """1/f^beta noise (beta 1 = pink, 2 = brown), unit RMS."""
    w = r.standard_normal(n)
    F = np.fft.rfft(w)
    f = np.fft.rfftfreq(n)
    f[0] = f[1] if n > 1 else 1.0
    F *= 1.0 / f ** (beta / 2.0)
    x = np.fft.irfft(F, n)
    return x / (np.sqrt(np.mean(x ** 2)) + 1e-12)


def pink(n, r): return colored(n, r, 1.0)
def brown(n, r): return colored(n, r, 2.0)


def periodic_noise(n, r, lo=None, hi=None, sr=SR, beta=0.0):
    """Band-limited noise that loops perfectly (built in the frequency domain)."""
    F = np.fft.rfft(r.standard_normal(n))
    f = np.fft.rfftfreq(n, 1.0 / sr)
    amp = np.ones_like(f)
    if beta:
        ff = np.maximum(f, 1.0)
        amp = 1.0 / ff ** (beta / 2.0)
    if lo is not None:
        amp *= 1.0 / (1.0 + (lo / np.maximum(f, 1e-3)) ** 4)
    if hi is not None:
        amp *= 1.0 / (1.0 + (f / hi) ** 4)
    amp[0] = 0
    x = np.fft.irfft(F * amp, n)
    return x / (np.sqrt(np.mean(x ** 2)) + 1e-12)


def smooth_random(n, r, rate_hz, sr=SR, periodic=False):
    """Slowly wandering control signal in about [-1, 1]."""
    if periodic:
        x = periodic_noise(n, r, hi=rate_hz, sr=sr)
    else:
        k = max(4, int(n / sr * rate_hz) + 4)
        pts = r.uniform(-1, 1, k)
        x = np.interp(np.linspace(0, k - 3, n), np.arange(k), pts)
        x = lowpass(x, rate_hz * 2, sr)
    m = np.max(np.abs(x)) + 1e-12
    return x / m


# ----------------------------------------------------------------------------- filters
def _sos(kind, f, sr, order):
    nyq = sr * 0.5
    if isinstance(f, (list, tuple)):
        lo, hi = f
        lo = min(max(lo, 10.0), nyq * 0.95)
        hi = min(max(hi, lo * 1.05), nyq * 0.98)
        return signal.butter(order, [lo / nyq, hi / nyq], btype=kind, output="sos")
    f = min(max(f, 10.0), nyq * 0.98)
    return signal.butter(order, f / nyq, btype=kind, output="sos")


def lowpass(x, f, sr=SR, order=2): return signal.sosfilt(_sos("lowpass", f, sr, order), x)
def highpass(x, f, sr=SR, order=2): return signal.sosfilt(_sos("highpass", f, sr, order), x)
def bandpass(x, lo, hi, sr=SR, order=2): return signal.sosfilt(_sos("bandpass", (lo, hi), sr, order), x)


def peak(x, f, q, sr=SR):
    """Resonant band (constant-skirt) filter: a formant or a body resonance."""
    w = 2 * np.pi * min(f, sr * 0.45) / sr
    alpha = np.sin(w) / (2 * q)
    b = np.array([alpha, 0, -alpha])
    a = np.array([1 + alpha, -2 * np.cos(w), 1 - alpha])
    return signal.lfilter(b / a[0], a / a[0], x)


def sweep_filter(x, kind, f_curve, sr=SR, q=0.8, block=64):
    """Time-varying resonant filter ("low", "high", "band") following f_curve (Hz per sample).
    RBJ biquads recomputed per block, state carried across blocks."""
    n = len(x)
    y = np.zeros(n)
    zi = np.zeros(2)
    for s in range(0, n, block):
        e = min(n, s + block)
        f = float(np.mean(f_curve[s:e]))
        w = 2 * np.pi * min(max(f, 15.0), sr * 0.45) / sr
        cw, alpha = np.cos(w), np.sin(w) / (2 * q)
        if kind == "low":
            b = np.array([(1 - cw) / 2, 1 - cw, (1 - cw) / 2])
        elif kind == "high":
            b = np.array([(1 + cw) / 2, -(1 + cw), (1 + cw) / 2])
        else:
            b = np.array([alpha, 0, -alpha])
        a = np.array([1 + alpha, -2 * cw, 1 - alpha])
        out, zi = signal.lfilter(b / a[0], a / a[0], x[s:e], zi=zi)
        y[s:e] = out
    return y


def formants(src, freqs, bws, gains, sr=SR):
    """Parallel resonators (static) - vowel colour."""
    out = np.zeros_like(src)
    for f, bw, g in zip(freqs, bws, gains):
        out += g * peak(src, f, max(f / bw, 0.5), sr)
    return out


def moving_formants(src, tracks, sr=SR, block=256):
    """tracks: list of (freq_curve, q, gain_curve). Blockwise biquads with carried state."""
    n = len(src)
    out = np.zeros(n)
    for fcurve, q, gcurve in tracks:
        zi = np.zeros(2)
        for s in range(0, n, block):
            e = min(n, s + block)
            f = float(np.mean(fcurve[s:e]))
            w = 2 * np.pi * min(f, sr * 0.45) / sr
            alpha = np.sin(w) / (2 * q)
            b = np.array([alpha, 0, -alpha]) / (1 + alpha)
            a = np.array([1, -2 * np.cos(w) / (1 + alpha), (1 - alpha) / (1 + alpha)])
            y, zi = signal.lfilter(b, a, src[s:e], zi=zi)
            out[s:e] += y * gcurve[s:e]
    return out


# ----------------------------------------------------------------------------- oscillators
def phase_of(freq, sr=SR):
    """freq: scalar or per-sample array -> running phase in cycles."""
    if np.isscalar(freq):
        return None
    return np.cumsum(freq) / sr


def sine(freq, dur=None, sr=SR, phase0=0.0, n=None):
    if np.isscalar(freq):
        t = tt(dur, sr) if n is None else np.arange(n) / sr
        return np.sin(2 * np.pi * (freq * t + phase0))
    return np.sin(2 * np.pi * (np.cumsum(freq) / sr + phase0))


def saw(freq, sr=SR, n=None, dur=None):
    """Band-limited-ish sawtooth (PolyBLEP)."""
    if np.isscalar(freq):
        freq = np.full(n if n is not None else n_of(dur, sr), float(freq))
    dt = freq / sr
    ph = np.mod(np.cumsum(dt), 1.0)
    y = 2 * ph - 1
    # polyBLEP
    m = ph < dt
    tq = ph[m] / dt[m]
    y[m] -= tq + tq - tq * tq - 1
    m = ph > 1 - dt
    tq = (ph[m] - 1) / dt[m]
    y[m] -= tq * tq + tq + tq + 1
    return y


def square(freq, sr=SR, n=None, dur=None, duty=0.5):
    if np.isscalar(freq):
        freq = np.full(n if n is not None else n_of(dur, sr), float(freq))
    ph = np.mod(np.cumsum(freq / sr), 1.0)
    y = np.where(ph < duty, 1.0, -1.0)
    return lowpass(y, min(sr * 0.4, 12000), sr)


def glottal(freq, sr=SR, n=None, open_q=0.6, r=None, jitter=0.0, shimmer=0.0):
    """Voice-like pulse train (derivative of a Rosenberg pulse) with jitter."""
    if np.isscalar(freq):
        freq = np.full(n, float(freq))
    n = len(freq)
    if r is not None and jitter > 0:
        freq = freq * (1 + jitter * smooth_random(n, r, 30, sr))
    ph = np.mod(np.cumsum(freq / sr), 1.0)
    p = np.where(ph < open_q, 0.5 * (1 - np.cos(np.pi * ph / open_q)), np.cos(np.pi * (ph - open_q) / (2 * (1 - open_q))))
    p = np.where(ph < open_q, p, np.maximum(p, 0))
    d = np.diff(p, prepend=p[0])
    d = d / (np.max(np.abs(d)) + 1e-12)
    if r is not None and shimmer > 0:
        d *= 1 + shimmer * smooth_random(n, r, 25, sr)
    return d


def pluck(freq, dur, sr=SR, r=None, bright=0.5, decay=0.996):
    """Karplus-Strong plucked string."""
    r = r or rng(0)
    n = n_of(dur, sr)
    p = max(2, int(round(sr / freq)))
    buf = r.uniform(-1, 1, p)
    buf = lowpass(buf, 1500 + bright * 9000, sr, 1)
    out = np.zeros(n)
    # vectorised by periods
    cur = buf.copy()
    for s in range(0, n, p):
        e = min(n, s + p)
        out[s:e] = cur[: e - s]
        nxt = decay * 0.5 * (cur + np.roll(cur, -1))
        cur = nxt
    return out


def bell(freq, dur, sr=SR, ratios=(1.0, 2.76, 5.40, 8.93), decays=(1.0, 0.6, 0.35, 0.2), amps=(1.0, 0.6, 0.35, 0.2)):
    t = tt(dur, sr)
    y = np.zeros_like(t)
    for ra, de, am in zip(ratios, decays, amps):
        y += am * np.sin(2 * np.pi * freq * ra * t) * np.exp(-t / (dur * de * 0.35))
    return y


def modes(freqs, decays, amps, dur, sr=SR, r=None):
    """Sum of damped sinusoids (a struck object)."""
    t = tt(dur, sr)
    y = np.zeros_like(t)
    for f, d, a in zip(freqs, decays, amps):
        ph = r.uniform(0, 1) if r is not None else 0
        y += a * np.sin(2 * np.pi * (f * t + ph)) * np.exp(-t / d)
    return y


# ----------------------------------------------------------------------------- envelopes
def env_exp(n, tau, sr=SR):
    return np.exp(-np.arange(n) / (tau * sr))


def env_ar(n, attack, release, sr=SR, curve=3.0):
    t = np.arange(n) / sr
    a = np.clip(t / max(attack, 1e-4), 0, 1)
    rel = np.clip((t - attack) / max(release, 1e-4), 0, 1)
    return a * (1 - rel) ** curve


def env_adsr(n, a, d, s, r, sr=SR):
    t = np.arange(n) / sr
    total = n / sr
    e = np.interp(t, [0, a, a + d, max(a + d, total - r), total], [0, 1, s, s, 0])
    return e


def env_points(n, pts, sr=SR):
    """pts: [(time_s, value), ...] linear segments."""
    t = np.arange(n) / sr
    ts, vs = zip(*pts)
    return np.interp(t, ts, vs)


def fade(x, fin=0.002, fout=0.01, sr=SR):
    x = x.copy()
    a, b = int(fin * sr), int(fout * sr)
    if a > 0:
        x[:a] *= np.linspace(0, 1, a)
    if b > 0:
        x[-b:] *= np.linspace(1, 0, b)
    return x


# ----------------------------------------------------------------------------- mixing / fx
def place(dst, src, start, gain=1.0, wrap=False):
    """Add src into dst at sample index start (wrap around for loops)."""
    n = len(dst)
    if wrap:
        idx = (np.arange(len(src)) + start) % n
        np.add.at(dst, idx, src * gain)
        return dst
    if start >= n:
        return dst
    e = min(n, start + len(src))
    if start < 0:
        src = src[-start:]
        start = 0
        e = min(n, len(src))
    dst[start:e] += src[: e - start] * gain
    return dst


def drive(x, amount):
    return np.tanh(x * amount) / np.tanh(amount)


def pitch_shift_resample(x, factor):
    """Speed change (pitch and length) by linear resampling."""
    n = int(len(x) / factor)
    return np.interp(np.arange(n) * factor, np.arange(len(x)), x)


def make_ir(rt60, sr=SR, seed=7, predelay=0.012, damp_hz=6000, stereo=False, size=1.0):
    r = rng(seed)
    n = n_of(rt60 * 1.2, sr)
    t = np.arange(n) / sr
    chans = []
    for c in range(2 if stereo else 1):
        x = r.standard_normal(n) * np.exp(-6.9 * t / rt60)
        # high frequencies die faster
        lp = lowpass(x, damp_hz, sr, 1)
        lp2 = lowpass(x, damp_hz * 0.25, sr, 1)
        mixw = np.exp(-t / (rt60 * 0.3))
        x = lp * mixw + lp2 * (1 - mixw)
        # a few early reflections
        for k in range(6):
            d = int((predelay + r.uniform(0.003, 0.03) * size) * sr)
            if d < n:
                x[d] += r.uniform(0.3, 0.8) * (1 if r.uniform() > 0.5 else -1)
        pd = int(predelay * sr)
        x = np.concatenate([np.zeros(pd), x])[:n]
        chans.append(x / np.sqrt(np.sum(x ** 2)))
    return np.stack(chans) if stereo else chans[0]


def reverb(x, rt60=1.2, wet=0.25, sr=SR, seed=7, damp_hz=6000, tail=True):
    """Mono in -> mono out convolution reverb with a synthetic room."""
    ir = make_ir(rt60, sr, seed, damp_hz=damp_hz)
    n = len(x) + (len(ir) if tail else 0)
    y = signal.fftconvolve(np.concatenate([x, np.zeros(len(ir))]) if tail else x, ir)[:n]
    dry = np.concatenate([x, np.zeros(n - len(x))])
    return dry * (1 - wet) + y * wet * 3.0


def reverb_stereo(L, R, rt60=2.0, wet=0.3, sr=SR, seed=11, damp_hz=5000, loop=False):
    """Stereo reverb; with loop=True the tail wraps around (seamless loops)."""
    ir = make_ir(rt60, sr, seed, damp_hz=damp_hz, stereo=True)
    out = []
    for ch, irc in ((L, ir[0]), (R, ir[1])):
        if loop:
            n = len(ch)
            y = signal.fftconvolve(ch, irc)
            wrapped = y[:n].copy()
            rest = y[n:]
            for s in range(0, len(rest), n):
                seg = rest[s:s + n]
                wrapped[:len(seg)] += seg
            out.append(ch * (1 - wet) + wrapped * wet * 3.0)
        else:
            y = signal.fftconvolve(ch, irc)[:len(ch)]
            out.append(ch * (1 - wet) + y * wet * 3.0)
    return out[0], out[1]


def normalize(x, peak_db=-1.0):
    m = np.max(np.abs(x)) + 1e-12
    return x / m * 10 ** (peak_db / 20)


def trim_silence(x, thresh_db=-60, sr=SR, keep=0.02):
    a = np.abs(x)
    th = np.max(a) * 10 ** (thresh_db / 20)
    idx = np.nonzero(a > th)[0]
    if len(idx) == 0:
        return x
    e = min(len(x), idx[-1] + int(keep * sr))
    return x[:e]


def loop_crossfade(x, xfade, sr=SR):
    """x has len L + X; returns L samples where the end flows into the start (equal power)."""
    X = n_of(xfade, sr)
    L = len(x) - X
    y = x[:L].copy()
    th = np.linspace(0, np.pi / 2, X)
    y[:X] = x[:X] * np.sin(th) + x[L:L + X] * np.cos(th)
    return y


def write_wav(path, data, sr=SR):
    """data: mono 1-D or (2, n) stereo float in [-1, 1] -> 16-bit PCM WAV."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if data.ndim == 1:
        ch = 1
        frames = data
    else:
        ch = data.shape[0]
        frames = data.T.reshape(-1)
    pcm = np.clip(np.round(frames * 32767), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())
