"""Tileable water normal map for MythFPS (original, generated from math).
Outputs Art/Textures/T_WaterNormal_N.png (UE/DirectX convention, like textures.py).
SetupArt.py imports every PNG in Art/Textures (and SetupWeatherFX.py imports this one
itself if it is missing), M_MythWater pans two copies of it at different scales.

  python Tools/gen/water.py            # 512 px by default, WATER_SIZE=1024 for more detail
"""
import os
import numpy as np
from PIL import Image

N = int(os.environ.get("WATER_SIZE", 512))
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "Art", "Textures")


def wave_height(seed):
    """Wind-driven ripples by spectral synthesis: a Phillips-like spectrum with a
    preferred direction, plus a little isotropic chop. Tileable by construction."""
    r = np.random.default_rng(seed)
    fx = np.fft.fftfreq(N) * N
    kx, ky = np.meshgrid(fx, fx)
    k = np.sqrt(kx ** 2 + ky ** 2)
    k[0, 0] = 1.0
    peak = 6.0  # dominant wavelength: N/6 px
    spectrum = np.exp(-1.0 / (k / peak) ** 2) / k ** 4.0
    spectrum *= np.exp(-(k / (N * 0.1)) ** 2)  # soft high cut: smooth wavelets, no grain
    wind = np.array([0.8, 0.6])
    directional = (np.abs(kx * wind[0] + ky * wind[1]) / k) ** 2
    spectrum *= 0.35 + 0.65 * directional
    spectrum[k > N * 0.42] = 0.0  # no aliasing at the Nyquist
    spectrum[0, 0] = 0.0
    phase = np.exp(2j * np.pi * r.random((N, N)))
    noise = r.standard_normal((N, N))
    h = np.real(np.fft.ifft2(np.sqrt(spectrum) * phase * (0.6 + 0.4 * np.abs(noise))))
    # Sharpen the crests a little (trochoidal look): water waves are peaky, not sinusoidal.
    h = (h - h.min()) / (h.max() - h.min() + 1e-9)
    return h - 0.35 * (h - 0.5) ** 2


def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    n = np.stack([-dx, dy, np.ones_like(h)], -1)  # +dy: DirectX (UE) green
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n


def main():
    os.makedirs(OUT, exist_ok=True)
    h = wave_height(4242) * 0.75 + wave_height(4243) * 0.25
    n = normal_from_height(h, 16.0 * N / 512)
    path = os.path.join(OUT, "T_WaterNormal_N.png")
    Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(path, optimize=True)
    print("saved", os.path.normpath(path))


if __name__ == "__main__":
    main()
