"""fetch_sonniss.py - gets sounds out of the official Sonniss GDC 2021-2023 zips without fetching whole zips.
  python fetch_sonniss.py list                            reads each zip's table of contents -> sonniss_index.tsv
  python fetch_sonniss.py get recorded_audio_sources.txt  fetches the files named there (part<TAB>path) into the sound folder
Only talks to downloads.sonniss.com (the official download). Licence: https://sonniss.com/gdc-bundle-license/
"""
import sys, os, io, struct, zlib, zipfile, urllib.request, time, shutil
HOST = "https://downloads.sonniss.com/Sonniss.com-GDC2023-GameAudioBundle%dof14.zip"
HERE = os.path.dirname(os.path.abspath(__file__))
DEST = os.path.normpath(os.path.join(HERE, "..", "Assets", "ThirdParty", "Sonniss"))
LOG = open(os.path.join(HERE, "sonniss.log"), "a", encoding="utf-8")
def say(*a):
    t = time.strftime("%H:%M:%S ") + " ".join(map(str, a)); print(t, flush=True); LOG.write(t + "\n"); LOG.flush()
def get(url, start=None, end=None, tries=5):
    for n in range(tries):
        try:
            h = {"User-Agent": "MyProject5-sound-fetch/1.0"}
            if start is not None: h["Range"] = "bytes=%d-%d" % (start, end)
            with urllib.request.urlopen(urllib.request.Request(url, headers=h), timeout=60) as r:
                if start is not None and r.status != 206: raise RuntimeError("server ignored the range (status %d)" % r.status)
                return r.read(), r.headers
        except Exception as e:
            say("retry", n + 1, e); time.sleep(2 + 3 * n)
    raise SystemExit("gave up on " + url)
class Remote(io.RawIOBase):
    """A zip on the server that reads like a file, a megabyte at a time."""
    BLOCK = 1 << 20
    def __init__(self, url):
        self.url, self.pos, self.cache = url, 0, {}
        _, h = get(url, 0, 0); self.size = int(h["Content-Range"].split("/")[1])
    def seekable(self): return True
    def readable(self): return True
    def tell(self): return self.pos
    def seek(self, o, w=0): self.pos = o if w == 0 else self.pos + o if w == 1 else self.size + o; return self.pos
    def read(self, n=-1):
        if n < 0: n = self.size - self.pos
        out = b""; n = min(n, self.size - self.pos)
        while n > 0:
            b = self.pos // self.BLOCK
            if b not in self.cache:
                if len(self.cache) > 24: self.cache.pop(next(iter(self.cache)))
                self.cache[b] = get(self.url, b * self.BLOCK, min((b + 1) * self.BLOCK, self.size) - 1)[0]
            o = self.pos - b * self.BLOCK; piece = self.cache[b][o:o + n]; out += piece; self.pos += len(piece); n -= len(piece)
        return out
def listing():
    with open(os.path.join(HERE, "sonniss_index.tsv"), "w", encoding="utf-8") as f:
        for p in range(1, 15):
            r = Remote(HOST % p); z = zipfile.ZipFile(r); k = 0
            for i in z.infolist():
                if not i.is_dir(): f.write("%d\t%d\t%s\n" % (p, i.file_size, i.filename)); k += 1
            f.flush(); say("part", p, "%.2f GB" % (r.size / 1e9), k, "files")
    say("LIST DONE, free space %.0f GB" % (shutil.disk_usage(HERE).free / 1e9))
def fetch(picks):
    want = {}
    for line in open(os.path.join(HERE, picks), encoding="utf-8"):
        if line.strip(): p, name = line.rstrip("\n").split("\t"); want.setdefault(int(p), []).append(name)
    done = bad = 0
    for p, names in sorted(want.items()):
        url = HOST % p; z = zipfile.ZipFile(Remote(url))
        for name in names:
            i = z.getinfo(name)
            # keep only plain sound files, inside the sound folder, whatever the zip says
            safe = [c for c in name.replace("\\", "/").split("/") if c not in ("", ".", "..") and ":" not in c]
            out = os.path.join(DEST, *safe)
            doc = name in ("License.pdf", "Readme.txt")
            if not (doc or out.lower().endswith(".wav")) or not os.path.normpath(out).startswith(DEST): say("skipped", name); continue
            if os.path.exists(out) and os.path.getsize(out) == i.file_size: done += 1; continue
            os.makedirs(os.path.dirname(out), exist_ok=True)
            head, _ = get(url, i.header_offset, i.header_offset + 29); a, b = struct.unpack("<HH", head[26:30])
            s = i.header_offset + 30 + a + b; data, _ = get(url, s, s + i.compress_size - 1) if i.compress_size else (b"", 0)
            if i.compress_type == 8: data = zlib.decompress(data, -15)
            elif i.compress_type != 0: say("odd compression", name); bad += 1; continue
            if zlib.crc32(data) != i.CRC or (not doc and data[:4] not in (b"RIFF", b"RF64")): say("damaged", name); bad += 1; continue
            with open(out + ".part", "wb") as f: f.write(data)
            os.replace(out + ".part", out); done += 1
            if done % 25 == 0: say(done, "files so far, part", p)
    say("GET DONE", done, "files,", bad, "bad")
if sys.argv[1] == "list": listing()
else: fetch(sys.argv[2])
