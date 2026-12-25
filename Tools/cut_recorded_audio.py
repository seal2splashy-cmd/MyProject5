"""cut_recorded_audio.py - turns the downloaded recordings into the game's sounds.

Source: Sonniss GDC 2021-2023 bundle (https://sonniss.com/gameaudiogdc/), 105 files numbered in the order of
Tools/recorded_audio_sources.txt. The licence lets a game use and edit them but not pass them on as sounds, so
neither the sources nor what this writes goes into git: only this recipe does.

    python cut_recorded_audio.py <folder with 000.wav ...> <output folder> <Assets/Audio>

Every sound is levelled to match the generated one it replaces, so the game's mix stays put.
"""
import sys, os, subprocess, numpy as np
from scipy.signal import butter, sosfilt, sosfiltfilt, resample_poly
from fractions import Fraction
SR = 44100
RAW, OUT, OLD = (sys.argv + ["raw", "out", "old"])[1:4] if len(sys.argv) > 3 else ("raw", "out", "/home/claude/mp5/Assets/Audio")
R = np.random.RandomState(11); _c = {}; made = {}

def ff(path, ch):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", str(ch), "-ar", str(SR), "-f", "f32le", "-"], capture_output=True).stdout
    return np.frombuffer(r, np.float32).reshape(-1, ch).astype(np.float64)
def src(i, ch=1):
    if (i, ch) not in _c: _c[i, ch] = ff(os.path.join(RAW, "%03d.wav" % i), ch)
    return _c[i, ch]
def cut(i, a=0, b=None, ch=1): x = src(i, ch); return x[int(a * SR):None if b is None else int(b * SR)].copy()
def speed(x, s):
    """tape speed: slower = lower and longer, like a bigger thing doing it"""
    if abs(s - 1) < .004: return x
    f = Fraction(1 / s).limit_denominator(60); return resample_poly(x, f.numerator, f.denominator, axis=0)
def filt(x, lo=None, hi=None, o=2):
    if lo: x = sosfilt(butter(o, lo / (SR / 2), "high", output="sos"), x, axis=0)
    if hi: x = sosfilt(butter(o, min(hi / (SR / 2), .98), "low", output="sos"), x, axis=0)
    return x
def env(x, ms=5): n = int(SR * ms / 1000); k = len(x) // n; return np.sqrt((x[:k * n] ** 2).mean(1).reshape(k, n).mean(1) + 1e-14), n
def trim(x, thr=-38, pre=.004):
    """starts right on the sound: a footstep that's 30 ms late feels like lag"""
    e, n = env(x); d = 20 * np.log10(e / e.max()); on = np.where(d > thr)[0]
    return x[max(0, on[0] * n - int(pre * SR)): min(len(x), (on[-1] + 2) * n)]
def fade(x, i=.002, o=.03):
    x = x.copy(); a, b = min(int(i * SR), len(x) // 3), min(int(o * SR), len(x) // 2)
    if a: x[:a] *= np.linspace(0, 1, a)[:, None]
    if b: x[-b:] *= np.cos(np.linspace(0, np.pi / 2, b))[:, None] ** 2
    return x
def hit(x, pre=.005, lo=None, frac=.4):
    """starts at the blow itself, so layers land together"""
    e, n = env(filt(x, lo or 60), 2); k = np.argmax(e > e.max() * frac); return x[max(0, int(k * n - pre * SR)):]
def clip(x, sec, out=None): x = x[:int(sec * SR)]; return fade(x, .0008, min(out or sec * .6, len(x) / SR * .9))
def die(x, tau, hold=.03):
    """dies away like a blow, taking the recording's background noise with it"""
    t = np.arange(len(x)) / SR; return x * np.exp(-np.maximum(t - hold, 0) / tau)[:, None]
def shot(i, a, b, s=1, out=.05, thr=-38, **k): return fade(filt(speed(trim(cut(i, a, b), thr), s), **k), .002, out)
def loud(x):
    """loudest 80 ms, through a rough 'how the ear hears it' filter"""
    y = filt(x, 120, 9000, 1); e, n = env(y, 80) if len(y) > int(.09 * SR) else (np.array([np.sqrt((y ** 2).mean())]), 0); return 20 * np.log10(e.max() + 1e-9)
def norm(x, db): return x * 10 ** ((db - loud(x)) / 20)
def mix(*L):
    """(sound, dB, delay s)"""
    ch = max(x.shape[1] for x, *_ in L); n = max(len(x) + int(t * SR) for x, _, t in L); y = np.zeros((n, ch))
    for x, g, t in L: o = int(t * SR); y[o:o + len(x)] += norm(x, -20) * 10 ** (g / 20)
    return y
def soft(x, drive=1.0):
    p = np.abs(x).max(); return np.tanh(x / p * drive) / np.tanh(drive) * p if p > 0 else x
def loop(x, sec, xf=2.0):
    """seamless: the end is melted into the beginning"""
    n, f = int(sec * SR), int(xf * SR); x = x[:n + f]; n = len(x) - f; y = x[:n].copy(); w = np.linspace(0, 1, f)[:, None]
    y[:f] = x[:f] * np.sqrt(w) + x[n:n + f] * np.sqrt(1 - w); return y
def even(x, win=1.0, amount=.7):
    """flattens slow level changes, so a loop doesn't have a landmark in it"""
    e, n = env(x, 50); k = int(win * 20); e = np.convolve(np.pad(e, k, mode="edge"), np.ones(2 * k + 1) / (2 * k + 1), "valid")
    g = (np.median(e) / e) ** amount; return x * np.interp(np.arange(len(x)), np.arange(len(g)) * n + n / 2, g)[:, None]
def events(i, gap=.25, thr=-34, lo=None, minlen=.05):
    x = src(i) if not lo else filt(src(i), lo); e, n = env(x, 10); e = 20 * np.log10(e); t = max(np.percentile(e, 99.7) + thr, np.percentile(e, 15) + 8)
    out, s, last = [], None, None
    for k, v in enumerate(e):
        if v > t:
            if s is None: s = k
            last = k
        elif s is not None and k - last > gap * 100: out.append((s, last)); s = None
    if s is not None: out.append((s, last))
    return [(max(0, a / 100 - .015), b / 100 + .06) for a, b in out if (b - a) / 100 >= minlen]
def old(name):
    for n in (name, name + "_01"):
        p = os.path.join(OLD, n + ".wav")
        if os.path.exists(p): return loud(ff(p, 1))
def save(name, sounds, db=None, like=None):
    """name_01, _02 ... (or just the name for a loop)"""
    db = db if db is not None else old(like or name); one = not isinstance(sounds, list)
    for k, x in enumerate([sounds] if one else sounds):
        x = norm(x, db); p = np.abs(x).max()
        if p > .97: x = np.tanh(x * 1.0) if p < 1.6 else np.tanh(x / p * 1.6) * .97; x = x * min(1, .97 / np.abs(x).max())
        n = name if one else "%s_%02d" % (name, k + 1); made[n] = x
        d = (np.clip(x + (R.rand(*x.shape) - R.rand(*x.shape)) / 32768, -1, 1) * 32767).astype("<i2")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(SR), "-ac", str(x.shape[1]), "-i", "-", os.path.join(OUT, n + ".wav")], input=d.tobytes(), check=True)

os.makedirs(OUT, exist_ok=True)
# ---------------------------------------------------------------- the body
hand, belly = events(29, .2, -30), events(30, .2, -30)
def pat(k, s=1.0, **a): L = belly + hand; i = k % len(L); return shot(30 if i < len(belly) else 29, *L[i], s=s, thr=-30, out=.04, **a)
squish = [(98, .1, .8), (98, .9, 1.7), (98, 1.8, 2.6), (99, .2, .9), (99, 1.4, 2.1), (99, 3., 3.8), (99, 4.6, 5.3), (99, 6.2, 7.)]
sq = lambda k, s=1.0, **a: shot(*squish[k % 8], s=s, out=.12, thr=-30, **a)
thump = lambda k, s=1.0, tau=.045: clip(die(hit(filt(speed(cut([2, 3][k % 2], 0, .6), s), 45, 420)), tau, .015), .22)   # a body, not a drum: it stops at once
def cracks(i, a, b, num, gap=.18):
    """the sharpest transients in a stretch of recording"""
    e, n = env(filt(cut(i, a, b), 700), 2); d = np.maximum(e[3:] - e[:-3], 0); out = []
    for k in np.argsort(-d):
        t = a + (k + 3) * n / SR
        if all(abs(t - u) > gap for u in out): out.append(t)
        if len(out) == num: break
    return out
crk = [(5, t) for t in cracks(5, .1, 3.4, 5)] + [(4, t) for t in cracks(4, .1, 1.2, 2, .3)]
crunch = [clip(hit(filt(speed(cut(i, max(t - .02, 0), t + .5), s), 130), lo=700), .42, .25) for (i, t), s in zip(crk, (.95, .88, 1., .8, .92, .9, 1.05))]
hits = [mix((die(hit(pat(k, .62 + .03 * (k % 4))), .07), 0, 0), (thump(k, 1.05 + .06 * (k % 3), .06), -2, 0), (clip(sq(k, 1.1, lo=300), .22), -9, .012)) for k in range(8)]
hits = [fade(soft(h[:int(.5 * SR)], 1.6), .001, .2) for h in hits]
save("SW_Flesh_Hit", hits, like="SW_Melee_HitFlesh"); save("SW_Melee_HitFlesh", [speed(h, 1.08) for h in hits])
save("SW_Impact_Flesh", [fade(mix((pat(k + 3, .8), 0, 0), (clip(sq(k + 2, 1.3), .2), -4, .004))[:int(.4 * SR)], .001, .15) for k in range(5)])
save("SW_Bone_Snap", [mix((c, 0, 0), (thump(k, 1.2), -6, 0)) for k, c in enumerate(crunch)], db=-13)
peel = [shot(6, .2, 1.3, 1, .2), shot(6, 1.2, 2.3, .95, .25), shot(6, 2.2, 3.2, 1, .25), shot(6, .2, 1.6, .82, .3)]
save("SW_Flesh_Tear", [mix((peel[k % 4], 0, 0), (crunch[(k + 1) % 7], -4, .10 + .04 * k), (sq(k, .75), -5, .2)) for k in range(6)], db=-13)
save("SW_Flesh_Squeeze", [sq(k, .72 + .04 * (k % 3)) for k in range(8)], db=-20)
save("SW_Flesh_Splat", [mix((shot(58, .02, .7, .8, .2), 0, 0), (sq(1, .9), -3, .02)), mix((shot(58, .85, 2.2, .9, .3), 0, 0), (sq(4, .8), -5, 0)), clip(hit(shot(7, .35, .95, .8, .15)), .5), clip(hit(shot(7, 1.6, 2.3, .8, .25)), .7), mix((sq(6, .6), 0, 0), (shot(58, .02, .7, 1.1, .2), -4, .05))], db=-18)
save("SW_Cloth_Grab", [hit(shot(29, *hand[k], s=.8, thr=-34, out=.1), frac=.25) for k in (4, 6, 8, 10, 12)], db=-24)
drips = cracks(32, .5, 29, 10, .5)
save("SW_Blood_Drip", [clip(die(hit(filt(speed(cut(32, t - .02, t + .4), .85), 250), lo=700), .05, .02), .25) for t in drips], db=-24)
# ---------------------------------------------------------------- footsteps: bare feet
wood = events(80, .06, -26)
heel = lambda k: clip(die(hit(shot(80, *wood[k % len(wood)], s=1.0 + .05 * (k % 3), out=.08, thr=-26, lo=50, hi=700)), .03, .015), .16)
bare = lambda k, s: mix((die(hit(pat(k, s)), .045), 0, 0), (heel(k), -5, 0), (die(hit(pat(k + 7, s * 1.35, lo=900)), .03), -13, .05 + .012 * (k % 3)))   # heel and slap, then the toes
save("SW_Footstep_Concrete", [fade(bare(k, .78 + .03 * (k % 5))[:int(.4 * SR)], .001, .12) for k in range(12)])
save("SW_Footstep_Wood", [fade(mix((clip(hit(shot(80, *wood[k % len(wood)], s=.92 + .05 * (k % 4), out=.1, thr=-28)), .4), 0, 0), (die(hit(pat(k, .8)), .04), -5, 0)), .001, .1) for k in range(6)])
rat = [(87, .3, .7), (87, 1.1, 1.5), (87, 2., 2.4), (87, 2.9, 3.3), (87, 4.7, 5.1), (95, 0, .3)]
save("SW_Footstep_Metal", [fade(mix((bare(k + 2, .8), 0, 0), (hit(shot(*rat[k], s=.62, out=.25, lo=180)), -7, .002)), .001, .25) for k in range(6)])
mud = events(78, .05, -20)
save("SW_Footstep_Dirt", [clip(hit(shot(78, .1 + .47 * k, .1 + .47 * k + .46, s=.95, out=.12, thr=-30), frac=.3), .36, .15) for k in range(6)])
save("SW_Footstep_Grass", [shot(77, .05, .75, s, .12) for s in (.88, .94, 1., 1.07, 1.14)])
# ---------------------------------------------------------------- your own voice (until there's a better one)
cry, gasp = events(74, .3, -30, minlen=.6), events(73, .2, -30, minlen=.15)
save("SW_Player_Hurt", [clip(hit(shot(74, a, a + .7, .95, .1, thr=-24), .03, 150, .35), .40 + .03 * (k % 4), .24) for k, (a, b) in enumerate(cry[:12])])
def breathing():
    y = np.zeros((int(27 * SR), 1)); t = .15; k = 0
    while t < 25.5:
        a, b = gasp[(k * 7 + 3) % len(gasp)]; x = fade(filt(speed(cut(73, a - .05, b + .05), .93 + .05 * R.rand()), 90), .06, .12); x = norm(x, -20 + (0 if k % 2 else -2.5) + 1.5 * R.randn() * .6)
        o = int(t * SR); x = x[:len(y) - o]; y[o:o + len(x)] += x; t += len(x) / SR + (.12 if k % 2 == 0 else .28) + .1 * R.rand(); k += 1
    return loop(y[:int(max(t, 24) * SR)], 24, .15)
save("SW_Breath_Heavy_Loop", breathing())
# ---------------------------------------------------------------- them
subj = [(18, .05, 2.85), (19, .05, 2.8), (20, .05, 1.2), (21, .05, 2.5)]
save("SW_Enemy_Idle", [shot(*subj[k % 4], s=[1, .86, .93, .8][k // 4], out=.25, thr=-34) for k in range(12)] + [shot(52, 0, None, .7, .2)], db=-22)
save("SW_Enemy_Alert", [shot(49, 0, None, .85, .15), mix((shot(14, 0, None, .8, .1), 0, 0), (shot(20, .05, 1.2, .8, .2), -3, .05)), shot(20, .05, 1.2, .72, .2), mix((shot(49, 0, None, .72, .6), 0, 0), (shot(21, .05, 2.5, 1, .8), -5, .1)), shot(74, *cry[4], s=.72, out=.3)], db=-15)
save("SW_Enemy_Attack", [shot(50, 0, None, .85, .15), shot(14, 0, None, .84, .1), shot(74, cry[7][0], cry[7][0] + .7, .75, .25), shot(50, 0, None, .72, .2), shot(74, cry[9][0], cry[9][0] + .6, .82, .25)], db=-14)
ow = events(72, .25, -30, minlen=.2)
save("SW_Enemy_Hurt", [shot(72, *ow[(k * 3 + 1) % len(ow)], s=[.72, .84, .78, .9][k % 4], out=.12, thr=-30) for k in range(10)], db=-17)
save("SW_Enemy_Death", [shot(51, 0, None, .88, .4), shot(51, 0, None, .74, .5), mix((shot(21, .05, 2.5, .75, .5), 0, 0), (sq(3, .6), -6, .4))], db=-16)
save("SW_Gaunt_Scream", [mix((shot(62, .55, 5., .9, 1.), 0, 0), (shot(10, .05, 2.2, .75, .4), -4, .05)), mix((shot(10, .05, 2.4, .8, .5), 0, 0), (shot(12, 0, None, .55, .2), -3, .1))])
save("SW_Gaunt_Screech", [shot(63, .05, 2.6, .85, .5), mix((shot(12, 0, None, .7, .15), 0, 0), (shot(63, .05, 2., .7, .5), -4, .04))])
save("SW_Gaunt_Growl", [shot(34, .05, 2.5, .8, .4), shot(21, .05, 2.5, .62, .5), mix((shot(34, .05, 2.5, .66, .5), 0, 0), (shot(18, .05, 2.8, .6, .5), -4, .2))])
# ---------------------------------------------------------------- the gun: a real Glock, heard at 20 m and at 100 m
def shots(i):
    x = filt(src(i), 60); e, n = env(x, 2); d = 20 * np.log10(e); t = d.max() - 14; out = []; last = -1e9
    for k in np.where(d > t)[0]:
        if (k * n / SR) - last > .35: out.append(k * n / SR)
        last = k * n / SR
    return out
near, far = shots(70), shots(71)
def bang(k):
    a = near[k % len(near)]; b = far[k % len(far)]
    n = fade(cut(70, max(a - .003, 0), a + .5), .0008, .3); f = fade(cut(71, max(b - .003, 0), b + 1.6), .0008, .9)
    # A microphone at 20 m gets a thin crack. In your own hands it's a blow: the same shot again, slower and
    # lower, under the crack, all of it driven hard like an overloaded ear.
    low = fade(filt(speed(n, .55), 40, 900), .0005, .4); body = thump(1, 1.0, .06)
    y = mix((soft(n, 4), 0, 0), (low, 2, 0), (body, 0, 0), (f, -9, .015)); y = y / np.abs(y).max()
    return fade(np.tanh(y * 7) * .97 * np.exp(-np.maximum(np.arange(len(y)) / SR - .05, 0) / .22)[:, None], .0003, .6)
save("SW_Gun_Shot", [bang(k) for k in range(min(8, len(near)))], db=-1)
# ---------------------------------------------------------------- melee and impacts
sw = events(69, .3, -30)
save("SW_Melee_Whoosh", [shot(46, 0, None, 1, .1), shot(46, 0, None, .88, .12)] + [shot(69, *e, s=.8 + .05 * k, out=.12) for k, e in enumerate(sw[:4])])
clang = [(95, 0, .3, .8), (94, .05, .5, .8), (95, 0, .3, .62), (94, .05, .5, .66), (22, .05, .7, .7), (87, 4.7, 5.1, .7)]
save("SW_Melee_HitMetal", [mix((clip(hit(shot(a, b, c, s, .25)), .3, .2), 0, 0), (thump(k, 1.5), -8, 0)) for k, (a, b, c, s) in enumerate(clang)])
save("SW_Impact_Metal", [clip(hit(shot(a, b, c, s * 1.2, .2)), .26, .18) for a, b, c, s in clang[:5]])
tile = events(75, .3, -30)
save("SW_Impact_Concrete", [hit(shot(75, *e, s=.8, out=.2)) for e in tile[:5]] + [hit(shot(55, .05, 1.2, .8, .3))])
save("SW_Impact_Glass", [shot(36, 0, None, 1, .2), shot(37, 0, None, 1, .3), shot(38, 0, None, 1, .1), shot(41, 0, None, 1, .2)])
save("SW_Impact_Wood", [shot(48, 0, None, s, .2) for s in (.92, 1.05, 1.18)] + [hit(shot(54, .05, .9, 1, .2))])
# ---------------------------------------------------------------- doors, switches, machines
save("SW_Door_Open", [hit(shot(103, 3.35, 5.75, 1, .2), .1), clip(hit(shot(103, 13.3, 17.4, .92, .3), .25), 2., .6), clip(hit(shot(64, .05, 3.1, .9, .4), .3), 1.8, .6)])
save("SW_Door_Close", [shot(103, 11.7, 13.1, 1, .25), hit(shot(88, 1.35, 2.5, .85, .25), .12)])
save("SW_Door_Slam", [mix((hit(shot(65, 2.2, 4.2, .8, .6)), 0, 0), (thump(0, .7, .15), 0, 0)), mix((hit(shot(103, 11.7, 13.1, .8, .3)), 0, 0), (thump(1, .65, .15), 0, 0))])
save("SW_Door_Locked", [hit(shot(89, 0, None, 1, .1), .03, frac=.2), hit(shot(89, 0, None, .9, .12), .03, frac=.2)])
save("SW_BlastDoor_Open", [mix((shot(92, .05, 8.7, .85, 1.2, hi=6000)[:int(6.5 * SR)], 0, .25), (shot(65, .05, 3.9, .55, 1.), 0, 0), (shot(2, 0, 3., .6, 1.), 0, 0))])
save("SW_Torch_Click", [shot(83, 0, None, 1, .05), shot(104, 2.25, 2.6, 1, .08)])
arc = events(82, .3, -28)
save("SW_Light_Pop", [mix((shot(82, *arc[k], s=.9, out=.2, lo=160), 0, 0), (shot(38, 0, None, 1.1, .1), -4, .02)) for k in range(5)])
save("SW_LightHum_Loop", loop(even(filt(cut(43), 70, 5200)), 8, 1.5))
save("SW_Machine_Loop", loop(even(cut(27, 5, 45)), 30, 3))
# ---------------------------------------------------------------- the building
save("SW_Ambience_BodycamHiss_Loop", loop(even(filt(cut(101, 60, 125, 2), 35), 2, .85), 55, 4))     # a real empty corridor at night
save("SW_Amb_Drone_Loop", loop(even(filt(mix((cut(9, 37.5, 72, 2), 0, 0), (cut(59, 5, 39, 2), -14, 0)), 40, 900), 3, .5), 28, 5), db=-34)      # felt more than heard
save("SW_Amb_MetalGroan", [shot(66, .05, 2.6, .5, 1.2, hi=3500), shot(64, .05, 3.1, .45, 1.2, hi=3000), shot(92, .1, 4.2, .42, 1.5, hi=2600), shot(92, 4.4, 8.6, .5, 1.5, hi=2600), shot(67, .05, 4.3, .55, 1.2, hi=4000)])
knock = lambda s, T: mix(*[(shot(95, 0, .3, s * (1 + .02 * R.randn()), .15, hi=2600), -2.5 * j + R.randn(), t) for j, t in enumerate(T)])
save("SW_Amb_PipeKnock", [knock(.5, [0, .55, 1.12]), knock(.44, [0, .21, .8, 1.02]), knock(.56, [0, .9]), knock(.48, [0, .3, .61, .93, 1.3]), shot(87, .2, 2.4, .6, .8, hi=2500)])
save("SW_Amb_Creak", [shot(103, 3.35, 5.75, .6, .6, hi=4500), shot(103, 13.3, 17.4, .7, .8, hi=4500), shot(93, .8, 4., .55, .8, hi=3000)])
save("SW_Amb_Thud", [shot(k, 0, 3.5, s, 1.4, hi=900) for k, s in ((2, .75), (2, .6), (3, .8), (3, .62))])
save("SW_Amb_Debris", [shot(68, 5.5, 9.5, .95, 1.2), shot(68, 13.3, 17., .9, 1.2), shot(68, 22.2, 26., 1, 1.2), shot(53, .05, 2.2, .9, .6), shot(39, .45, 5.6, .85, 1.5)])
save("SW_Amb_Chain", [shot(a, .05, None, s, .6, hi=7000) for a, s in ((23, .85), (24, .8), (25, .85), (22, .75))], db=-20)
save("SW_Amb_Scrape", [shot(90, 1.7, 3.9, .7, .5, hi=5000), shot(90, .1, 3.9, .6, .8, hi=4500), shot(90, 1., 3.9, .82, .6, hi=5000)], db=-19)
wail = events(15, .3, -30, minlen=.8)
save("SW_Amb_Wail", [shot(15, *wail[k], s=.92, out=.5, hi=3800) for k in (0, 2, 3, 5, 7, 8)] + [shot(12, 0, None, .8, .3, hi=3000)], db=-21)
save("SW_Stinger", [mix((shot(60, 0, None, .85, 1.5), 0, 0), (shot(2, 0, 4., .7, 1.5), 0, 0)), mix((shot(11, 0, 1.6, .85, .8), 0, 0), (shot(61, .05, 5., .6, 2.), -5, .05)), mix((shot(2, 0, 3.5, .6, 1.5), 0, 0), (shot(66, .05, 2.6, .6, 1.2), -5, .1))])
# ---------------------------------------------------------------- the woman who was cut in half, and the door
wd = events(80, .06, -26)
def tek(k):                                                                # nail, then bone, on a hard floor: two clicks 9-16 ms apart, hardly any ring
    a = clip(die(hit(shot(75, *tile[k % len(tile)], s=1.55 + .09 * (k % 4), out=.05, lo=900), lo=1500), .018, .006), .10); b = clip(die(hit(shot(80, *wd[(k * 2 + 1) % len(wd)], s=1.45 + .07 * (k % 3), out=.05, lo=350)), .022, .01), .12)
    return fade(mix((a, 0, 0), (b, -1, .009 + .0035 * (k % 3)), (die(hit(pat(k, 1.3, lo=500)), .02), -10, .004))[:int(.16 * SR)], .0006, .06)
save("SW_Teke_Tap", [tek(k) for k in range(10)], db=-17)
save("SW_Teke_Scream", [mix((shot(12, 0, None, .84, .4), 0, 0), (shot(63, .05, 2.2, .7, .6), -7, .03), (shot(73, *gasp[2], s=.6, out=.2), -9, 0)), mix((shot(12, 0, None, .72, .4), 0, 0), (shot(12, 0, None, .97, .3), -4, .02), (shot(20, .05, 1.2, .8, .3), -6, .1))], db=-11)
save("SW_Teke_Attack", [mix((shot(72, *ow[k % len(ow)], s=.78 + .05 * k, out=.15, thr=-30), 0, 0), (clip(hit(shot(12, 0, None, .8 + .08 * k, .2)), .6, .35), -3, .02)) for k in range(4)], db=-13)
save("SW_Teke_Hurt", [shot(72, *ow[(k * 2 + 3) % len(ow)], s=.8 + .06 * (k % 3), out=.12, thr=-30) for k in range(5)], db=-16)
save("SW_Teke_Rasp", [mix((fade(filt(speed(cut(73, gasp[k][0] - .05, gasp[k][1] + .1), .70 + .05 * (k % 3)), 220), .08, .2), 0, 0), (sq(k, .6, lo=300), -14, .15)) for k in range(6)], db=-25)
save("SW_Teke_Death", [mix((shot(12, 0, None, .66, .8), 0, 0), (crunch[2], -2, 0), (sq(3, .6), -5, .3), (shot(73, *gasp[4], s=.55, out=.5), -8, 1.2))], db=-11)
save("SW_BlastDoor_Slam", [fade(mix((hit(shot(65, 2.2, 4.2, s, .9)), 0, 0), (thump(k, .42, .3), 2, 0), (hit(shot(95, 0, .3, .4, .25)), -4, .004), (hit(shot(94, .05, .5, .38, .4)), -5, .06), (shot(68, 13.3, 16.5, 1., 1.2), -17, .15)), .0005, .8) for k, s in ((0, .58), (1, .66))], db=-7)
def motor():
    n = int(5.9 * SR); y = np.zeros((n, 1)); run = filt(speed(cut(27, 8, 16), .8), 60, 3500)[:n]; saw = shot(92, .05, 8.7, .75, 1.)[:n]
    y[:len(run)] += norm(run, -20)[:n]; y[:len(saw)] += norm(saw, -24)
    for t in np.arange(.1, 5.6, .19): c = clip(hit(shot(*rat[int(t * 7) % len(rat)], s=.72 + .06 * R.rand(), out=.1)), .16, .1); o = int(t * SR); c = norm(c, -21 + 2 * R.randn()); m = min(len(c), n - o); y[o:o + m] += c[:m]        # chain over the sprocket
    return fade(y, .05, .25)
save("SW_BlastDoor_Motor", [motor()], db=-12)
print(len(made), "sounds;", "near shots", len(near), "far", len(far))
if __name__ == "__main__": np.save("/tmp/made.npy", {k: v for k, v in made.items()}, allow_pickle=True)
