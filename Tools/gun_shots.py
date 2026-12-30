"""gun_shots.py - the five other guns through the same cheap microphone.   python gun_shots.py <raw folder> <output folder> <extra folder>
Same recipe as bodycam_sound.py's pistol (it borrows that file's tools), with each gun's own numbers: how long the pressure lasts, how much
gas follows the bullet out and for how long, how deep it pushes, whether what left was faster than sound, and what its works do afterwards.
The same rule goes for what comes out: made with the Sonniss recordings, so never in git. AHMicComponent::Shot looks for them by name."""
import os
_here = os.path.dirname(os.path.abspath(__file__)); _code = open(os.path.join(_here, "bodycam_sound.py"), encoding="utf-8").read()
exec(compile(_code[:_code.index('save("SW_Shot_Close"')], "bodycam_sound.py", "exec"))
R = np.random.RandomState(11)
#            pressure ms, its size, gas: (level, ms) sharp and rough, push: (from Hz, to Hz, ms, level), crack of a fast bullet, recording's share, drive, length s
GUNS = dict(Revolver=(.52, 3.1, (1.7, 5.2), (.75, 22), (165, 62, 34, .8), .35, .9, 6.6, .44),
            Pump=(.95, 3.4, (1.1, 6.), (1.15, 42), (130, 42, 62, 1.5), .0, .8, 7.5, .60),
            SMG=(.34, 2.1, (1.5, 3.2), (.42, 11), (210, 85, 18, .42), .15, 1.0, 5.0, .26),
            Sawn=(1.05, 4.2, (1.5, 9.), (1.6, 60), (120, 38, 80, 1.9), .0, .8, 9.0, .75),
            Carbine=(.44, 3.3, (2.3, 5.5), (.95, 20), (180, 66, 26, .7), 1.1, .9, 7.6, .40))
def bang(g, k):
    ms, big, (gs, gt), (rs, rt), (f0, f1, pt, pl), fast, share, drive, sec = GUNS[g]
    n = int((sec + .1) * SR); t = t_(sec + .1)[:n]; v = R.uniform(.9, 1.12)
    tp = ms * .001 * v; f = (1 - t / tp) * np.exp(-1.3 * t / tp); y = big * f
    y += gs * filt(noise(n), 900) * np.exp(-t / (gt * .001)) + rs * filt(noise(n), 160, 4200) * np.exp(-t / (rt * .001)) * (1 - np.exp(-t / .0012))
    y += pl * np.sin(2 * np.pi * np.cumsum(f1 + (f0 - f1) * np.exp(-t / (pt * .0005))) / SR) * np.exp(-t / (pt * .001))
    if fast:                                                                # the bullet's own bang, a moment apart from the gun's: an N, very sharp
        m = int(.00035 * SR) + 2; N = np.concatenate([np.linspace(1, -1, m), -np.exp(-np.arange(40) / 9.)]); add(y, filt(N, 1200), .0011 + .0006 * R.rand(), 2.2 * fast); add(y, filt(noise(500), 3000) * np.exp(-np.arange(500) / 90.), .0014, .6 * fast)
    y += share * fit(speed(crack(k), dict(Pump=.72, Sawn=.66, Revolver=.88).get(g, 1.)), n) * np.exp(-t / (.07 + rt * .001))
    if fat: a = int((fat[k % len(fat)] - .002) * SR); y += (.9 if g in ("Pump", "Sawn") else .45) * fit(pk(filt(speed(flint[a:a + n], .85), 45), 0), n) * np.exp(-t / (.1 + 2 * rt * .001))
    return y
def works(g):
    y = np.zeros(int(.3 * SR))
    if g == "SMG": add(y, metal(1.5, 12, .06, .008, 900, 7000), .014, .9); add(y, metal(1.9, 12, .08, .012, 600, 6000), .055, 1.2)
    if g == "Carbine": add(y, metal(1.7, 10, .07, .009, 800, 6500), .020, .8); add(y, metal(2.1, 12, .10, .015, 500, 6000), .068, 1.1); s = t_(.2); add(y, np.sin(2 * np.pi * 1130 * s) * np.exp(-s / .06), .07, .10)      # the spring in the stock sings
    if g == "Revolver": add(y, metal(1.0, 6, .04, .005, 2000, 8000), .0, .4)
    return pk(y, 0) if np.abs(y).max() > 0 else y
def near_(g, k):
    drive, sec = GUNS[g][7], GUNS[g][8]; y = bang(g, k); dry = np.tanh(y * drive); dry = agc(dry, -14, 3, .001, .12 + .1 * (sec > .5)); dry = add(dry, works(g), 0, .20 if g in ("SMG", "Carbine") else .12)
    n = int(sec * SR); return fade(mic(filt(pk(np.tanh(dry * 1.6), 0), 34))[:n], .0002, sec * .6)
for g in GUNS: save("SW_Shot_" + g, [near_(g, k) for k in range(6)], None)
# ---------------------------------------------------------------- working them
latch = extra("b01.wav"); belt = extra("b06.wav"); snap = extra("b05.wav"); case = extra("b03.wav"); cock = extra("b04.wav")
exec(compile(_code[_code.index("def rec(x, k, sec"):_code.index("K = range(4)")], "bodycam_sound.py", "exec"))
thud = lambda f, sec, tau: np.sin(2 * np.pi * f * t_(sec)) * np.exp(-t_(sec) / tau)
def pump(k):
    j = lambda a: a + R.normal(0, .006)
    return part(.62, (slidey(.10, 500, 5200), 0, .30), (rec(cock, k, .16, 200, .82), .02, .5), (metal(2.4, 14, .16, .022, 380, 5200), j(.105), 1.1), (thud(120, .08, .014), .105, .9), (rec(latch, k + 1, .16, 200, .85), .108, .5),
                (slidey(.09, 500, 5600), .20, .34), (metal(2.0, 14, .20, .026, 420, 6200), j(.305), 1.25), (thud(150, .08, .012), .305, 1.), (rec(latch, k, .18, 200, .95), .308, .7))
save("SW_Pump", [pump(k) for k in range(4)], -15)
save("SW_Shell_In", [part(.34, (rec(case, k, .1, 500), 0, .18), (slidey(.16, 700, 4200), .05, .26), (metal(1.3, 7, .07, .008, 900, 5200), .19 + .01 * R.randn(), .55), (rec(snap, k, .08, 700, .9), .21, .55), (thud(190, .05, .008), .20, .35)) for k in range(6)], -19)
save("SW_Break_Open", [part(.42, (rec(latch, k, .18, 200, .9), 0, .7), (metal(1.6, 9, .1, .012, 700, 6000), .01, .7), (slidey(.16, 250, 2600), .05, .25), (metal(2.8, 12, .2, .03, 320, 4200), .20, .9), (thud(95, .09, .018), .20, .8)) for k in range(4)], -17)
save("SW_Break_Shut", [part(.40, (slidey(.10, 250, 2600), 0, .2), (metal(3.0, 14, .24, .032, 280, 5200), .10, 1.3), (thud(105, .1, .018), .10, 1.2), (rec(latch, k + 2, .18, 200), .104, .8)) for k in range(4)], -14)
save("SW_Rod", [part(.36, (metal(.9, 7, .06, .007, 1600, 9000), 0, .5), (slidey(.07, 1200, 7000), .01, .25)) + part(.36, *[(metal(.45, 5, .14, .03, 2600, 11000), .06 + .022 * i + .006 * R.randn(), .35 * R.uniform(.5, 1.1)) for i in range(6)]) for k in range(4)], -18)
print("\n".join("%-28s %.2f" % q for q in sorted(made.items()))); print(len(made), "sounds")
