"""generate_drips.py - water landing on water, and on carpet. A drop makes a bubble, and the bubble rings: a note that climbs as it shrinks.   python Tools/generate_drips.py"""
import os
import wave

import numpy as np

SR = 44100; R = np.random.default_rng(12); OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Assets", "Audio")
def save(n, x, peak=.8):
    x = np.r_[x, np.zeros(int(.05 * SR))]; x = x / np.abs(x).max() * peak; w = wave.open(os.path.join(OUT, n + ".wav"), "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype("<i2").tobytes()); w.close()
def low(x, f): a = np.exp(-2 * np.pi * f / SR); y = np.empty_like(x); s = 0.; k = 1 - a; r = x.tolist(); o = []; [o.append(s := s * a + v * k) for v in r]; return np.array(o)
def bubble(f0, up, dec, sec=.32): t = np.arange(int(sec * SR)) / SR; f = f0 * (1 + up * (1 - np.exp(-t / .035))); return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / dec) * np.clip(t / .0012, 0, 1)
def put(z, x, at, g=1.): i = int(at * SR); n = min(len(x), len(z) - i); z[i:i + n] += g * x[:n]
def room(x, s=.9, wet=.16): n = int(s * SR); h = R.standard_normal(n) * np.exp(-np.arange(n) / SR / (s * .22)); h = low(h, 3200); y = np.fft.irfft(np.fft.rfft(np.r_[x, np.zeros(n)], 2 ** 17) * np.fft.rfft(h, 2 ** 17))[:len(x) + n]; y *= wet * np.abs(x).max() / np.abs(y).max(); y[:len(x)] += x; return y
for i, f in enumerate((760, 930, 640, 1120, 850)):
    z = np.zeros(int(.5 * SR)); t = np.arange(int(.02 * SR)) / SR; put(z, low(R.standard_normal(len(t)), 5000) * np.exp(-t / .0022), 0., .55)
    put(z, bubble(f, .75 + .2 * R.random(), .028 + .012 * R.random()), .012 + .006 * R.random(), 1.); put(z, bubble(f * 1.9, .5, .014), .045 + .03 * R.random(), .28); put(z, bubble(f * 1.35, .9, .012), .09 + .04 * R.random(), .16); save("SW_Drip_Water_%02d" % (i + 1), room(z))
for i in range(2):
    z = np.zeros(int(.2 * SR)); t = np.arange(int(.09 * SR)) / SR; put(z, low(low(R.standard_normal(len(t)), 900), 900) * np.exp(-t / .012), 0., 1.); put(z, np.sin(2 * np.pi * (150 - 20 * i) * t) * np.exp(-t / .016), 0., .10); save("SW_Drip_Soft_%02d" % (i + 1), z, .6)
