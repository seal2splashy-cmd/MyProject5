"""bodycam_sound.py - what the camera's microphone hears.   python bodycam_sound.py <raw folder> <output folder> [<extra folder>]

Gunshots: a dry blast half a metre from a cheap microphone (it overloads: that IS the sound), and what each kind of space
does with it, worked out rather than recorded: the reflections off the walls of a shoebox room up to 0.15 s, then its
late echo, band by band. AHMicComponent blends them by the room you're really in.
Also: footsteps thumping through the strap, wind across the capsule, fingers on the housing, bare feet skidding, and the
pistol's own noises one at a time instead of one reload sound.

Raw folder: the Sonniss recordings by number (Tools/recorded_audio_sources.txt); the licence lets a game use them but not
pass them on, so nothing this writes goes into git. Import with Tools/import_recorded_audio.py.
"""
import sys, os, subprocess, numpy as np
from scipy.signal import butter, sosfilt, fftconvolve, resample_poly
from fractions import Fraction
SR = 44100
RAW, OUT = sys.argv[1], sys.argv[2]; EXTRA = sys.argv[3] if len(sys.argv) > 3 else ""
os.makedirs(OUT, exist_ok=True)
R = np.random.RandomState(5); _c = {}; made = {}
BANDS = [(None, 120), (120, 400), (400, 2000), (2000, 6000), (6000, None)]

def load(path, ch=1):
    if (path, ch) not in _c:
        r = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", str(ch), "-ar", str(SR), "-f", "f32le", "-"], capture_output=True).stdout
        _c[path, ch] = np.frombuffer(r, np.float32).reshape(-1, ch).astype(float)
    return _c[path, ch]
def src(i): return load(os.path.join(RAW, "%03d.wav" % i))[:, 0]
def extra(k):
    p = os.path.join(EXTRA, k); return load(p)[:, 0] if EXTRA and os.path.exists(p) else None
def filt(x, lo=None, hi=None, o=2):
    if lo: x = sosfilt(butter(o, lo / (SR / 2), "high", output="sos"), x, axis=0)
    if hi: x = sosfilt(butter(o, min(hi / (SR / 2), .98), "low", output="sos"), x, axis=0)
    return x
def speed(x, s): f = Fraction(1 / s).limit_denominator(80); return resample_poly(x, f.numerator, f.denominator, axis=0)
def t_(sec): return np.arange(int(sec * SR)) / SR
def noise(n): return R.randn(n)
def fit(x, n): return x[:n] if len(x) >= n else np.concatenate([x, np.zeros((n - len(x),) + x.shape[1:])])
def add(y, x, at, g=1.):
    o = int(at * SR); k = min(len(x), len(y) - o)
    if k > 0: y[o:o + k] += g * x[:k]
    return y
def fade(x, i=.001, o=.03):
    x = x.copy(); a, b = max(1, int(i * SR)), max(1, min(int(o * SR), len(x))); w = np.ones(len(x)); w[:a] *= np.linspace(0, 1, a); w[-b:] *= np.cos(np.linspace(0, np.pi / 2, b)) ** 2
    return x * (w if x.ndim == 1 else w[:, None])
def rms(x, ms=10): n = int(SR * ms / 1000); y = x if x.ndim == 1 else x.mean(1); k = len(y) // n; return np.sqrt((y[:k * n].reshape(k, n) ** 2).mean(1) + 1e-14)
def pk(x, db): return x / (np.abs(x).max() + 1e-12) * 10 ** (db / 20)
def level(x, db, ms=60): return x * 10 ** ((db - 20 * np.log10(rms(x, ms).max() + 1e-12)) / 20)
def events(x, gap=.35, below=14, lo=60):
    e = 20 * np.log10(rms(filt(x, lo), 2)); th = e.max() - below; out = []; last = -1e9
    for k in np.where(e > th)[0]:
        if (k - last) * .002 > gap: out.append(k * .002)
        last = k
    return out
def modes(fs, taus, gs, sec):
    t = t_(sec); return sum(g * np.sin(2 * np.pi * f * t + p) * np.exp(-t / tau) for f, tau, g, p in zip(fs, taus, gs, R.rand(len(fs)) * 6.28))
def metal(size=1., n=9, sec=.2, tau=.02, lo=900, hi=9000):
    """a small steel part being hit: a handful of ringing modes and the click of contact"""
    f = np.sort(np.exp(R.uniform(np.log(lo), np.log(hi), n))) / size; y = modes(f, tau * (lo / f) ** .35 * R.uniform(.5, 1.5, n), R.uniform(.3, 1, n) * (lo / f) ** .4, sec)
    c = noise(int(.003 * SR)) * np.exp(-t_(.003) / .0007); return fade(add(y, filt(c, 1500), 0, 2.2), .00005, sec * .3)
def agc(x, thr=-20, ratio=5., att=.0015, rel=.28, make=0.):
    """a recorder's automatic gain: slams shut on the bang, opens again slowly - so the echo comes up as loud as the shot"""
    m = np.abs(x if x.ndim == 1 else x).max(1) if x.ndim > 1 else np.abs(x); hop = 32; k = len(m) // hop + 1; m = np.pad(m, (0, k * hop - len(m))).reshape(k, hop).max(1)
    a, r = np.exp(-hop / SR / att), np.exp(-hop / SR / rel); e = 0.; g = np.empty(k)
    for i in range(k): e = (a if m[i] > e else r) * e + (1 - (a if m[i] > e else r)) * m[i]; d = 20 * np.log10(e + 1e-9) - thr; g[i] = -max(d, 0) * (1 - 1 / ratio)
    G = 10 ** ((np.interp(np.arange(len(x)), np.arange(k) * hop, g) + make) / 20); return x * (G if x.ndim == 1 else G[:, None])
def save(name, L, db=None):
    for i, x in enumerate(L):
        x = np.asarray(x, float); x = x - x.mean(0) if len(x) > SR // 4 else x
        x = pk(x, -1) if db is None else level(x, db); m = np.abs(x).max(); x = x / m * .97 if m > .97 else x
        fn = "%s_%02d" % (name, i + 1) if not name.endswith("_Loop") else name
        y = (np.clip(x, -1, 1) * 32767).astype("<i2"); ch = 1 if y.ndim == 1 else y.shape[1]
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(SR), "-ac", str(ch), "-i", "-", os.path.join(OUT, fn + ".wav")], input=y.tobytes()); made[fn] = len(x) / SR
def mic(x):
    """a small capsule behind plastic: a bump at 1-3 kHz, not much over 6"""
    return .30 * x + .70 * filt(x, None, 4200) + .25 * filt(x, 900, 3200, 1)
# ---------------------------------------------------------------- the blast
near = src(70); at = events(near); flint = extra("b07.wav"); fat = events(flint, .8) if flint is not None else []
def crack(k):
    a = int((at[k % len(at)] - .002) * SR); return pk(filt(near[a:a + int(.35 * SR)], 90), 0)
def blast(k):
    """pressure at half a metre, before the microphone gets it"""
    n = int(.45 * SR); t = t_(.45); y = np.zeros(n)
    tp = .00042 * R.uniform(.9, 1.15); f = (1 - t / tp) * np.exp(-1.3 * t / tp); y += 2.6 * f                          # Friedlander: up in nothing, down below nothing
    y += 1.5 * filt(noise(n), 700) * np.exp(-t / .0042) + .55 * filt(noise(n), 250, 5000) * np.exp(-t / .016)            # gas
    y += .6 * np.sin(2 * np.pi * np.cumsum(70 + 130 * np.exp(-t / .015)) / SR) * np.exp(-t / .026)                        # the push of it
    y += .9 * fit(crack(k), n) * np.exp(-t / .09)
    if fat: a = int((fat[k % len(fat)] - .002) * SR); y += .5 * fit(pk(filt(flint[a:a + n], 60), 0), n) * np.exp(-t / .12)
    return y
def action(k):
    """the slide going back and coming home, 20 and 62 ms after"""
    y = np.zeros(int(.2 * SR)); add(y, metal(1.7, 10, .1, .011, 700, 7000), .021, .8); add(y, metal(1.3, 12, .12, .016, 900, 8500), .060 + .003 * R.randn(), 1.); return pk(y, 0)
def close(k):
    y = blast(k); dry = np.tanh(y * 5.5); dry = agc(dry, -14, 3, .001, .12) * np.exp(-np.maximum(t_(.45) - .03, 0) / .05)
    dry = add(dry, action(k), 0, .16); return fade(mic(filt(pk(np.tanh(dry * 1.6), 0), 38))[:int(.38 * SR)], .0002, .22)
save("SW_Shot_Close", [close(k) for k in range(8)], None)
# ---------------------------------------------------------------- the space
def shoebox(L, rt, at=(.45, .5, .55), ears=(.05, .0, -.12), early=.15, sec=2.5):
    """reflections off six walls (image sources), then an echo that dies at its own rate in each band"""
    L = np.array(L, float); V = L.prod(); S = 2 * (L[0] * L[1] + L[1] * L[2] + L[0] * L[2]); s = L * np.array(at); e = s + np.array(ears) + .35 * np.array([-1, 0, 0]); D = early * 343.
    N = [int(np.ceil(D / (2 * l))) for l in L]; g = np.stack(np.meshgrid(*[np.arange(-n, n + 1) for n in N], indexing="ij"), -1).reshape(-1, 3); n = int(sec * SR); out = np.zeros((n, 2)); t = np.arange(n) / SR
    P, K = [], []
    for u in np.stack(np.meshgrid([0, 1], [0, 1], [0, 1], indexing="ij"), -1).reshape(-1, 3):
        P.append((1 - 2 * u) * s + 2 * g * L - e); K.append(np.abs(2 * g - u).sum(1))
    P, K = np.concatenate(P), np.concatenate(K); d = np.linalg.norm(P, axis=1); ok = (d < D) & (K > 0); P, K, d = P[ok], K[ok], d[ok]
    side = P[:, 1] / d; late0 = min(early, .012 + .0022 * np.sqrt(V) * 2)
    for (lo, hi), T, hf in zip(BANDS, rt, (0, 0, .002, .008, .03)):
        beta = np.sqrt(max(.05, 1 - .161 * V / (S * T))); a = beta ** K / d * np.exp(-hf * d); b = np.zeros((n, 2))
        for c, q in ((0, -1), (1, 1)):
            i = ((d - q * side * .09) / 343. * SR).astype(int); np.add.at(b[:, c], np.clip(i, 0, n - 1), a * (.62 + .38 * q * side) * R.choice([1, 1, 1, -1], len(a)))
        z = noise(n * 2).reshape(n, 2) * np.exp(-6.91 * t / T)[:, None]; w = np.clip((t - .5 * late0) / (.5 * late0), 0, 1)[:, None]
        i0, i1 = int(.6 * late0 * SR), int(min(early * .95, 1.4 * late0 + .01) * SR); m = np.sqrt((b[i0:i1] ** 2).mean() / ((z[i0:i1] ** 2).mean() + 1e-20)) if i1 > i0 else 1.
        cut = np.clip((early - t) / (.3 * early), 0, 1)[:, None]; out += filt(filt(b * (1 - w * .5) * cut + z * w * m * .9, lo, hi), lo, hi)
    return out
def outside(sec=3.):
    n = int(sec * SR); t = np.arange(n) / SR; y = np.zeros((n, 2))
    for d, g, hi, p in ((.115, .20, 4500, .3), (.19, .14, 3500, -.5), (.31, .15, 2500, .6), (.46, .10, 1900, -.2), (.71, .07, 1400, .1)):        # buildings, each further off and duller
        k = int(.05 * SR); z = filt(noise(k * 2).reshape(k, 2), 80, hi) * np.exp(-np.arange(k) / SR / .014)[:, None] * .25; add(y, z * np.array([1 - p, 1 + p]), d, g * 3)
    y += filt(noise(n * 2).reshape(n, 2), 60, 900) * (np.exp(-t / .55) * np.clip(t / .05, 0, 1))[:, None] * .012; return y
# How loud each band is in the first quarter second (dB). Read off a real camera's idea of it: a corridor rasps, a tiled
# toilet is nearly all pressure, and there's hardly anything over 6 kHz anywhere.
TONE = dict(Tiny=(-12, -10, -14, -22, -35), Room=(-18, -12, -12.5, -20, -33), Corridor=(-20, -12, -12, -19.5, -31.5), Hall=(-20, -13, -12.5, -21.5, -35), Out=(-22, -14, -13, -22, -36))
# How far each band has dropped by then (s, dB), once the recorder's gain has been riding it: the loudness hardly falls for a second,
# the top goes first and what's left is a groan. STRETCH: how much quicker or slower that is in each space.
HANG = [((0, .4, .75, 1.25, 1.8, 2.6), (-3, 2, 5, 1, -9, -26)), ((0, .4, .75, 1.25, 1.8, 2.6), (0, -2, -5, -7, -17, -34)), ((0, .4, .75, 1.25, 1.8, 2.6), (0, -3.5, -5.5, -9, -21, -40)),
        ((0, .2, .4, .75, 1.25, 2.6), (0, -4, -8, -14, -22, -50)), ((0, .15, .4, .75, 1.25, 2.6), (0, -7, -17, -27, -33, -60))]
STRETCH = dict(Tiny=.2, Room=.4, Corridor=.85, Hall=1.2, Out=.9)
# ...and how far the recorder gets its way. A cupboard is over at once whatever recorded it; only somewhere long or big hangs on.
HOLD = dict(Tiny=0., Room=.12, Corridor=.6, Hall=.55, Out=.5)
SPACES = dict(                                  # size (m), seconds to die away below 120 / 400 / 2000 / 6000 / above, how deep it booms, how long that lasts, how long the file is
    Tiny=((1.9, 2.4, 2.4), (.34, .28, .22, .17, .11), .7, .06, .55), Room=((5.2, 6.4, 2.9), (.80, .68, .55, .40, .22), .35, .12, 1.1),
    Corridor=((31., 2.2, 2.6), (1.9, 1.6, 1.25, .85, .38), .45, .35, 2.2), Hall=((44., 26., 8.5), (2.9, 2.6, 2.1, 1.3, .5), .45, .6, 3.2), Out=(None, None, .35, .5, 3.0))
def rumble(sec, tau):
    n = int(sec * SR); t = np.arange(n) / SR; z = filt(filt(noise(n * 2).reshape(n, 2), 24, 85), 24, 85); return z / z.std() * (np.clip(t / (.25 * tau), 0, 1) ** 1.3 * np.exp(-t / tau))[:, None]
def ride(b, curve, stretch, how=1.):
    """the same sound with its slow fall replaced by the recorder's"""
    e = rms(b, 45); e = np.convolve(np.pad(e, 2, "edge"), np.ones(5) / 5, "valid"); t = np.arange(len(b)) / SR; now = np.interp(t, (np.arange(len(e)) + .5) * .045, 20 * np.log10(e + 1e-9))
    want = np.interp(t / stretch, *curve); return b * 10 ** (how * np.clip(want - (now - now[:int(.05 * SR)].mean()), -30, 60) / 20)[:, None]
def tail(name, k):
    L, rt, boom, tau, sec = SPACES[name]; h = outside(sec) if L is None else shoebox(np.array(L) * R.uniform(.94, 1.06, 3), rt, (.4 + .1 * R.rand(), .5, .55), sec=sec)
    x = blast(k); x = np.stack([x, x], 1); y = np.stack([fftconvolve(x[:, c], h[:, c])[:int(sec * SR)] for c in (0, 1)], 1); y /= np.sqrt((y[:int(.25 * SR)] ** 2).mean()) + 1e-9
    q = int(.25 * SR); z = np.zeros_like(y)
    for (lo, hi), db in zip(BANDS, TONE[name]): b = ride(filt(filt(y, lo, hi), lo, hi), HANG[BANDS.index((lo, hi))], STRETCH[name], HOLD[name]); z += b * 10 ** (db / 20) / (np.sqrt((b[:q] ** 2).mean()) + 1e-12)
    # pressure that goes on moving about after the sound has gone: it comes up as the rest goes down
    z += boom * 10 ** (-15 / 20) * rumble(sec, tau); z = np.tanh(z * 3.2) / 2.2                                          # the capsule bottoming out
    z = agc(z, -24, dict(Tiny=2, Room=2.5, Corridor=5, Hall=4, Out=4)[name], .002, dict(Tiny=.22, Room=.32, Corridor=.55, Hall=.6, Out=.4)[name]); return fade(filt(z, 26), .003, .38 * sec)
for q in SPACES: save("SW_Shot_" + q, [tail(q, k) for k in range(4)], -4)
# ---------------------------------------------------------------- the camera on a man
def thump(k, hard):
    """a heel landing, felt through ribs and strap by a microphone pinned to them"""
    n = int(.22 * SR); t = t_(.22); f0 = R.uniform(48, 72); y = np.sin(2 * np.pi * np.cumsum(f0 + 45 * np.exp(-t / .012)) / SR) * np.exp(-t / (.032 + .012 * hard))
    y += .30 * filt(noise(n), 120, 900) * np.exp(-t / .012); add(y, filt(noise(int(.03 * SR)), 900, 4500) * np.exp(-t_(.03) / .006), .004 + .006 * R.rand(), .05 + .10 * hard)      # and the housing ticks against its clip
    if hard: add(y, metal(1.0, 5, .05, .006, 1800, 6000), .012 + .02 * R.rand(), .035)
    return fade(np.tanh(y * (1.2 + 1.6 * hard)), .001, .07)
save("SW_Mic_Step", [thump(k, 0) for k in range(8)], -20); save("SW_Mic_Thump", [thump(k, 1) for k in range(8)], -14)
def rub(sec):
    """fingers on a plastic case, right against the capsule"""
    n = int(sec * SR); t = np.arange(n) / SR; e = np.zeros(n)
    for _ in range(int(9 * sec) + 3): a = R.uniform(0, sec * .85); w = R.uniform(.03, .14); e += R.uniform(.3, 1) * np.exp(-((t - a) / w) ** 2)
    y = filt(noise(n), 180, 2600) * e; y += 1.8 * filt(noise(n), 30, 160) * e ** 1.5
    for _ in range(4): add(y, filt(noise(int(.01 * SR)), 400, 5000) * np.exp(-t_(.01) / .002), R.uniform(.02, sec * .8), R.uniform(1., 3.))
    return fade(np.tanh(y * .9), .01, .12)
save("SW_Mic_Rub", [rub(s) for s in (.75, .8, .9, .7, .85)], -13)
def wind(side, sec=11.):
    """air breaking over the grille: nearly all of it under 400 Hz, in gusts, one ear at a time"""
    n = int(sec * SR); x = 1.
    y = filt(filt(noise(n), 28, 230), 28, 330) + .10 * filt(noise(n), 250, 900); f = np.fft.rfftfreq(n, 1 / SR)
    G = np.fft.irfft(np.fft.rfft(noise(n)) * np.where((f > .15) & (f < 9), 1 / np.maximum(f, .3) ** .8, 0), n); G = np.exp(.75 * G / G.std()); y = y / y.std() * G; y = np.tanh(y / 2.2)
    m = int(1.2 * SR); w = np.sin(np.linspace(0, np.pi / 2, m)); y = np.concatenate([y[-m:] * np.cos(np.linspace(0, np.pi / 2, m)) + y[:m] * w, y[m:-m]]) if n > 2 * m else y
    o = .13 * np.roll(y, 211); return np.stack([y, o] if side == 0 else [o, y], 1)
save("SW_Mic_WindL_Loop", [wind(0)], -17); save("SW_Mic_WindR_Loop", [wind(1)], -17)
# ---------------------------------------------------------------- bare feet changing their mind
def scuff(sec, lo, hi, grit, squeak=0., body=0.):
    n = int(sec * SR); t = np.arange(n) / SR; e = np.clip(t / .018, 0, 1) * (1 - t / sec) ** 1.4; y = filt(noise(n), lo, hi) * e * (1 + .5 * np.sin(2 * np.pi * R.uniform(35, 60) * t))
    for _ in range(int(grit * sec * 260)): add(y, filt(noise(90), 1800, 12000) * np.exp(-np.arange(90) / 14.), R.uniform(0, sec * .8), R.uniform(.5, 2.4))
    if squeak: f = R.uniform(620, 900) * (1 + .12 * np.sin(2 * np.pi * 7 * t) - .25 * t / sec); y += squeak * np.tanh(4 * np.sin(2 * np.pi * np.cumsum(f) / SR)) * e * np.clip((t - .03) / .03, 0, 1)
    if body: y += body * filt(noise(n), 60, 260) * e
    return fade(y, .003, .06)
save("SW_Foot_Scuff_Concrete", [scuff(R.uniform(.16, .27), 700, 6000, .55) for k in range(6)], -21); save("SW_Foot_Scuff_Tile", [scuff(R.uniform(.13, .22), 900, 8000, .06, .10 if k % 2 else .05) for k in range(6)], -21)
save("SW_Foot_Scuff_Wood", [scuff(R.uniform(.15, .25), 350, 3800, .15, 0, .8) for k in range(6)], -21); save("SW_Foot_Scuff_Metal", [scuff(R.uniform(.15, .24), 900, 7500, .3, 0, .4) + .10 * fit(metal(4, 8, .24, .05, 1200, 6000), 1 << 20)[:1] for k in range(5)], -20)
save("SW_Foot_Scuff_Carpet", [scuff(R.uniform(.18, .3), 250, 2200, 0, 0, .5) for k in range(5)], -24); save("SW_Foot_Scuff_Dirt", [scuff(R.uniform(.18, .3), 300, 5000, 1.5, 0, .6) for k in range(6)], -20)
# floors there was no sound for: the bare-foot recordings again, on something else
pats = [src(29), src(28)] if os.path.exists(os.path.join(RAW, "028.wav")) else [src(29)]; hands = [(q, a) for q in pats for a in events(q, .12, 18)]
def foot(k, s=.8, lo=None, hi=None, tau=.05):
    q, a = hands[(k * 5 + 1) % len(hands)]; x = speed(q[int(max(a - .004, 0) * SR):int((a + .3) * SR)], s); x = filt(x, lo, hi); return pk(x * np.exp(-np.maximum(np.arange(len(x)) / SR - .025, 0) / tau), 0)
heel = lambda k: pk(np.sin(2 * np.pi * np.cumsum(70 + 60 * np.exp(-t_(.12) / .008)) / SR) * np.exp(-t_(.12) / .022), 0)
def step(k, slap, hl, extra_, sec=.36, **kw):
    y = np.zeros(int(sec * SR)); add(y, foot(k, **kw), 0, slap); add(y, heel(k), 0, hl); add(y, foot(k + 3, 1.3, 900), .055 + .01 * (k % 3), .22 * slap); add(y, extra_, .0, 1.); return fade(y, .001, .12)
save("SW_Footstep_Tile", [step(k, 1., .5, .10 * fit(filt(noise(int(.2 * SR)), 1500, 9000) * np.exp(-t_(.2) / .03), 1 << 14), s=.86, tau=.055, lo=130) for k in range(10)], -19)
save("SW_Footstep_Carpet", [step(k, .55, .8, .28 * filt(noise(int(.16 * SR)), 200, 1500) * np.exp(-t_(.16) / .035), s=.7, hi=1500, tau=.04) for k in range(8)], -24)
def splash(k):
    n = int(.34 * SR); t = t_(.34); y = .5 * filt(noise(n), 500, 7000) * np.exp(-t / .05) * np.clip(t / .006, 0, 1)
    for _ in range(26): f = R.uniform(500, 2600); d = R.uniform(.008, .03); q = t_(.09); add(y, np.sin(2 * np.pi * np.cumsum(f * (1 + 6 * q)) / SR) * np.exp(-q / d), R.uniform(.01, .2), R.uniform(.05, .28))
    return y
save("SW_Footstep_Wet", [step(k, .9, .5, splash(k), .5, s=.8) for k in range(8)], -18)
def crunch(k):
    y = np.zeros(int(.3 * SR))
    for _ in range(60): m = int(R.uniform(.001, .006) * SR); add(y, filt(noise(m + 40), R.uniform(700, 3000), 11000) * np.exp(-np.arange(m + 40) / (m * .4 + 1)), abs(R.normal(.02, .055)), R.exponential(.5))
    return y
save("SW_Footstep_Debris", [step(k, .6, .6, .55 * crunch(k), .4, s=.78) for k in range(8)], -19)
# ---------------------------------------------------------------- the pistol, one noise at a time
latch = extra("b01.wav"); belt = extra("b06.wav"); snap = extra("b05.wav"); case = extra("b03.wav"); cock = extra("b04.wav")
def rec(x, k, sec, lo=250, s=1.):
    if x is None: return np.zeros(int(sec * SR))
    E = events(x, .12, 16, lo); a = E[k % len(E)]; y = filt(speed(x[int(max(a - .003, 0) * SR):int((a + sec * 1.6) * SR)], s), lo); return pk(fade(fit(y, int(sec * SR)), .0005, sec * .5), 0)
def part(sec, *L):
    y = np.zeros(int(sec * SR)); [add(y, x, a, g) for x, a, g in L]; return fade(np.tanh(y * 1.2), .0005, sec * .35)
slidey = lambda sec, lo, hi: filt(noise(int(sec * SR)), lo, hi) * np.sin(np.linspace(0, np.pi, int(sec * SR))) ** .7
K = range(4)
save("SW_Mag_Release", [part(.12, (metal(.8, 7, .08, .008, 1800, 9000), 0, .6), (rec(snap, k, .08, 800), 0, .7), (metal(1.4, 6, .07, .010, 900, 5000), .018, .5)) for k in K], -20)
save("SW_Mag_Out", [part(.26, (slidey(.15, 900, 6500), 0, .22), (metal(2.2, 9, .12, .014, 600, 5000), .13, .6), (rec(belt, k + 2, .18, 400), .02, .4)) for k in K], -20)
save("SW_Mag_In", [part(.22, (metal(1.8, 8, .1, .010, 700, 5200), 0, .45), (slidey(.13, 700, 5500), .02, .25), (metal(1.6, 6, .08, .012, 900, 5000), .10, .3)) for k in K], -20)
save("SW_Mag_Seat", [part(.24, (rec(latch, k, .18, 200), 0, .8), (metal(1.6, 10, .14, .016, 500, 7000), .003, 1.), (.7 * np.sin(2 * np.pi * 110 * t_(.08)) * np.exp(-t_(.08) / .014), 0, .9), (filt(noise(int(.05 * SR)), 300, 2500) * np.exp(-t_(.05) / .009), 0, .5)) for k in K], -15)
save("SW_Slide_Release", [part(.26, (metal(1.0, 6, .05, .006, 2000, 9000), 0, .5), (metal(1.5, 12, .18, .020, 600, 8000), .024, 1.2), (rec(cock, k, .2, 250, 1.15), .012, .6), (.8 * np.sin(2 * np.pi * 150 * t_(.06)) * np.exp(-t_(.06) / .01), .024, .7)) for k in K], -13)
save("SW_Gun_Handle", [part(.3, (.5 * slidey(.16, 200, 2200), 0, .5), (metal(1.2, 6, .06, .006, 1600, 7000), R.uniform(.02, .1), .20), (metal(1.6, 5, .06, .007, 1000, 6000), R.uniform(.08, .2), .14), (rec(case, k, .2, 500), .05, .10)) for k in range(8)], -27)
save("SW_Gun_Raise", [part(.34, (slidey(.24, 160, 1500), 0, .5), (metal(1.3, 5, .06, .006, 1500, 6000), .2, .16)) for k in K], -29)
save("SW_Gun_Dry", [part(.14, (metal(.9, 8, .1, .009, 1500, 9000), 0, 1.), (rec(snap, k + 1, .08, 700), .002, .6)) for k in K], -20)
print("\n".join("%-28s %.2f" % q for q in sorted(made.items()))); print(len(made), "sounds")
