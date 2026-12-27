#!/usr/bin/env python3
"""Makes an installable game (.nsp) from any homebrew .nro, with the keys of your own Switch.

    python3 make-nsp.py path/to/prod.keys path/to/game.nro [folder or file.nsp to save to] [--id 05XXXXXXXXXX0000]

Name, version, tile, game files and title ID all come from the .nro. --id is for a .nro that was built without a title ID; keep the same one for
every version of a game, the console knows the game by it. Works offline and needs only Python 3.8 or newer. The keys are read, used here and
never stored, shown or sent. The console needs signature patches that match its Atmosphere version, because Nintendo did not sign the package."""
import base64, hashlib, math, os, re, struct, sys

NPDM = base64.b64decode("""
TUVUQQAAAAAAAAAABwAsAAAAAAAAAAAAAAAAAAAAEABTa3lSYWlkZXJzAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADADAACUAAAA
gAAAAKQCAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAEFDSUSkAQAAAAAAAAEAAAAAAERSWUtTBQAARFJZS1MFQAIAACwAAABwAgAAAgAAAIACAAAkAAAAAAAAAAAAAAABAAAA//////////8AAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAKgAAAAAAAAAAAAAAAAAAt3MAAs///x/v//8njwcARA/AAGD/XwAA/z8YAP9/AAL//wAAAAAAAAAAAAAAAAAAQUNJMAAAAAAAAAAAAAAAAAAARFJZS1MF
AAAAAAAAAABAAAAAHAAAAGAAAAACAAAAcAAAACQAAAAAAAAAAAAAAAEAAAD//////////xwAAAAAAAAAHAAAAAAAAAAAAAAAACoAAAAAAAAAAAAAAAAAALdzAALP//8f7///J48HAEQPwABg/18AAP8/GAD/fwAC
//8AAA==""") # what a game may use on the console: made by npdmtool, tested on a real console; its name and title ID are filled in below
sha = lambda *p: hashlib.sha256(b"".join(p)).digest()
pad = lambda b, n: b + bytes(-len(b) % n)
random = os.urandom

# ---- AES-128, encryption only. Every step runs on all blocks together (one string for each of the 16 byte places), so it is quick without libraries. ----
double = lambda v: (v << 1 ^ (0x11B if v & 128 else 0)) & 255
def substitution():
    box = [99] * 256; p = q = 1
    while True:
        p ^= double(p); q ^= q << 1; q ^= q << 2; q ^= q << 4; q &= 255; q ^= 9 if q & 128 else 0
        box[p] = q ^ 99 ^ (q << 1 | q >> 7) & 255 ^ (q << 2 | q >> 6) & 255 ^ (q << 3 | q >> 5) & 255 ^ (q << 4 | q >> 4) & 255
        if p == 1: return bytes(box)
S = substitution(); S2 = bytes(double(v) for v in S); S3 = bytes(a ^ b for a, b in zip(S, S2))
def xor(*parts):
    r = 0
    for p in parts: r ^= int.from_bytes(p, "little")
    return r.to_bytes(len(parts[0]), "little")
def aes(key, data):
    k = [list(key[i:i + 4]) for i in range(0, 16, 4)]; r = 1
    for i in range(4, 44):
        t = k[i - 1]
        if i % 4 == 0: t = [S[t[1]] ^ r, S[t[2]], S[t[3]], S[t[0]]]; r = double(r)
        k.append([a ^ b for a, b in zip(k[i - 4], t)])
    with_key = lambda table, i: bytes(v ^ k[i // 4][i % 4] for v in table) # i counts through the round keys
    s = [data[i::16].translate(with_key(range(256), i)) for i in range(16)]
    for n in range(1, 11):
        old = s; s = []
        for i in range(16):
            a, b, c, d = (old[(i // 4 * 4 + 5 * ((i + j) % 4)) % 16] for j in range(4))
            s.append(a.translate(with_key(S, 16 * n + i)) if n == 10 else xor(a.translate(with_key(S2, 16 * n + i)), b.translate(S3), c.translate(S), d.translate(S)))
    out = bytearray(len(data))
    for i in range(16): out[i::16] = s[i]
    return bytes(out)
def ctr(key, high, at, data): # counter: the section's number, then the place in the file
    n = len(data) // 16; c = bytearray(high + bytes(8)) * n
    for i in range(8): c[8 + i::16] = bytes((at // 16 + b >> 8 * (7 - i)) & 255 for b in range(n))
    return xor(data, aes(key, bytes(c)))
def xts(key, data): # sectors of 512 bytes, numbered from 0 with the highest byte first
    t = b""
    for s in range(len(data) // 512):
        v = int.from_bytes(aes(key[16:], s.to_bytes(16, "big")), "little")
        for _ in range(32): t += v.to_bytes(16, "little"); v = v << 1 ^ ((1 << 128 | 0x87) if v >> 127 else 0)
    return xor(aes(key[:16], xor(data, t)), t)

# ---- A throwaway signing key: the game's permissions carry one half, the program's header is signed with the other ----
SMALL = math.prod(p for p in range(3, 2000) if all(p % q for q in range(2, int(p ** .5) + 1)))
def prime():
    while True:
        p = int.from_bytes(random(128), "big") | 3 << 1022 | 1
        if math.gcd(p, SMALL) > 1 or p % 65537 == 1: continue
        d, s = p - 1, 0
        while d % 2 == 0: d //= 2; s += 1
        for _ in range(12):
            x = pow(int.from_bytes(random(127), "big") + 2, d, p)
            if x in (1, p - 1): continue
            for _ in range(s - 1):
                x = x * x % p
                if x == p - 1: break
            else: break
        else: return p
def new_key(): p, q = prime(), prime(); return p * q, pow(65537, -1, (p - 1) * (q - 1))
def sign(key, data): # RSA-2048 PSS with SHA-256
    salt = random(32); h = sha(bytes(8), sha(data), salt); mask = b"".join(sha(h, struct.pack(">I", c)) for c in range(7))[:223]
    db = bytearray(xor(bytes(190) + b"\1" + salt, mask)); db[0] &= 127; return pow(int.from_bytes(bytes(db) + h + b"\xbc", "big"), key[1], key[0]).to_bytes(256, "big")

# ---- Containers ----
def pfs0(files):
    names = b"".join(n.encode() + b"\0" for n, _ in files); head = 16 + 24 * len(files); names += bytes(-(head + len(names)) % 32); table = b""; at = name = 0
    for n, d in files: table += struct.pack("<QQII", at, len(d), name, 0); at += len(d); name += len(n) + 1
    return b"PFS0" + struct.pack("<III", len(files), len(names), 0) + table + names + b"".join(d for _, d in files)
def header(kind, hashing, info, slot): return (struct.pack("<HBBB3x", 2, kind, hashing, 3) + info).ljust(0x140, b"\0") + struct.pack("<II", 0, slot + 1) + bytes(0xB8)
def partition(image, slot, block=0x10000): # files checked by one table of hashes
    table = b"".join(sha(image[i:i + block]) for i in range(0, len(image), block)); start = len(pad(table, 0x200)); info = sha(table) + struct.pack("<IIQQQQ", block, 2, 0, len(table), start, len(image))
    return header(1, 2, info, slot), pad(pad(table, 0x200) + image, 0x200)
def tree(image, slot, block=0x4000): # files checked by a tree of hashes
    levels = [image]
    while len(levels) < 6: d = pad(levels[0], block); levels.insert(0, pad(b"".join(sha(d[i:i + block]) for i in range(0, len(d), block)), block))
    assert len(levels[0]) == block; info = b"IVFC" + struct.pack("<III", 0x20000, 0x20, 7); at = 0
    for d in levels: info += struct.pack("<QQII", at, len(d), 14, 0); at += len(pad(d, block))
    return header(0, 3, info + bytes(0x20) + sha(levels[0]), slot), b"".join(pad(d, block) for d in levels)
def folder(files): # one flat folder in the console's read-only file format
    NONE = 0xFFFFFFFF; files = sorted(files); size = 3 # three chains to search by name are plenty for two files
    chain = [NONE] * size; table = b""; body = b""; spots = [sum(32 + len(pad(n.encode(), 4)) for n, _ in files[:i]) for i in range(len(files))]
    for i, (n, d) in enumerate(files):
        h = 123456789
        for c in n.encode(): h = (h >> 5 | h << 27) & NONE ^ c
        body = pad(body, 16); table += struct.pack("<IIQQII", 0, spots[i + 1] if i + 1 < len(files) else NONE, len(body), len(d), chain[h % size], len(n)) + pad(n.encode(), 4); chain[h % size] = spots[i]; body += d
    parts = [struct.pack("<III", 0, NONE, NONE), struct.pack("<IIIIII", 0, NONE, NONE, 0, NONE, 0), struct.pack(f"<{size}I", *chain), table]; at = 0x200 + len(body) + -len(body) % 4; head = struct.pack("<Q", 0x50)
    for p in parts: head += struct.pack("<QQ", at, len(p)); at += len(p)
    return (head + struct.pack("<Q", 0x200)).ljust(0x200, b"\0") + pad(body, 4) + b"".join(parts)

# ---- The game ----
def read_game(path): # the .nro holds the program, the tile, the name and version, and the game's files
    if not os.path.isfile(path): sys.exit(f"There is no file at {path}")
    with open(path, "rb") as f: b = f.read()
    try:
        if b[0x10:0x14] != b"NRO0": raise ValueError
        size, = struct.unpack_from("<I", b, 0x18); text, texts, ro, ros, data, datas, bss = struct.unpack_from("<7I", b, 0x20)
        if b[size:size + 4] != b"ASET": raise ValueError
        icon, nacp, files = (b[size + a:size + a + n] if size + a + n <= len(b) and n else None for a, n in struct.iter_unpack("<QQ", b[size + 8:size + 56])); name = nacp[:0x200].split(b"\0")[0].decode()
        if None in (icon, files) or len(nacp) != 0x4000: raise ValueError
    except (ValueError, TypeError, struct.error): sys.exit(f"{path} is not a complete .nro file. Copy it again.")
    code = [bytes(b[text:text + 0x10] + bytes(0x70) + b[text + 0x80:text + texts]), b[ro:ro + ros], b[data:data + datas]] # an installed program has no .nro header at its start
    main = struct.pack("<4sIII", b"NSO0", 0, 0, 0x38); at = 0x101; sizes = b"" # 0x38: the console checks the three parts, which are not compressed
    for d, place, more in zip(code, (text, ro, data), (0x100, 1, bss)): main += struct.pack("<IIII", at, place, len(d), more); at += len(d); sizes += struct.pack("<I", len(d))
    main = (main + b[0x40:0x60] + sizes).ljust(0xA0, b"\0") + b"".join(map(sha, code)) + b"\0" + b"".join(code); return name, main, nacp, icon, files
def prepare(TITLE, name, main, nacp, icon, files): # everything that needs no console keys: version, signing key, and the parts of each package
    key = new_key(); npdm = bytearray(NPDM); acid, = struct.unpack_from("<I", npdm, 0x78); assert npdm[acid + 0x200:acid + 0x204] == b"ACID"; npdm[acid + 0x100:acid + 0x200] = key[0].to_bytes(256, "big")
    aci, = struct.unpack_from("<I", npdm, 0x70); assert npdm[aci:aci + 4] == b"ACI0"; npdm[0x20:0x30] = re.sub(r"[^A-Za-z0-9]", "", name).encode()[:15].ljust(16, b"\0"); struct.pack_into("<Q", npdm, aci + 0x10, TITLE); struct.pack_into("<QQ", npdm, acid + 0x210, TITLE, TITLE)
    nacp = bytearray(nacp); put = lambda at, f, v: struct.pack_into("<" + f, nacp, at, v)
    put(0x3025, "B", 0); put(0x302C, "I", 1); put(0x3036, "B", 0); put(0x3038, "Q", TITLE); put(0x3070, "Q", TITLE + 0x1000); put(0x3078, "Q", TITLE); put(0x30F1, "B", 0) # no account question, one language, the console handles the logo
    nacp[0x3080:0x30A0] = bytes(0x20); version = nacp[0x3060:0x3070].split(b"\0")[0].decode(); control = folder([("control.nacp", bytes(nacp)), ("icon_AmericanEnglish.dat", icon)])
    return version, key, [(0, 1, [partition(pfs0([("main", main), ("main.npdm", bytes(npdm))]), 0), tree(files, 1)]), (2, 3, [tree(control, 0)])]
def file_name(TITLE, name, version): return re.sub(r'[<>:"/\\|?*]+', "", f"{name} {version} [{TITLE:016X}][v0].nsp") # v0 is the console's own update number: 0 for a full game
def nca(TITLE, keys, sign_key, kind, sections):
    h = bytearray(0xC00); key = random(16); put = lambda at, f, *v: struct.pack_into("<" + f, h, at, *v); at = 0xC00; body = []
    put(0x200, "4sBBBBQQ", b"NCA3", 0, kind, 0, 0, 0xC00 + sum(len(d) for _, d in sections), TITLE); put(0x21C, "I", 0x000C1100)
    for i, (head, d) in enumerate(sections):
        put(0x240 + i * 16, "IIB", at // 512, (at + len(d)) // 512, 1); h[0x400 + i * 512:0x600 + i * 512] = head; h[0x280 + i * 32:0x2A0 + i * 32] = sha(head)
        body.append(ctr(key, struct.pack(">II", *struct.unpack_from("<II", head, 0x140)[::-1]), at, d)); at += len(d)
    h[0x300:0x340] = aes(keys[1], bytes(32) + key + bytes(16))
    if kind == 0: h[0x100:0x200] = sign(sign_key, bytes(h[0x200:0x400]))
    return b"".join([xts(keys[0], bytes(h))] + body)
def build(TITLE, keys, sign_key, parts):
    made = [(record, nca(TITLE, keys, sign_key, kind, sections)) for kind, record, sections in parts]
    listing = struct.pack("<QIBBHHHI8xQ8x", TITLE, 0, 0x80, 0, 16, len(made), 0, 0, TITLE + 0x1000) # the list of contents
    for record, f in made: listing += sha(f) + sha(f)[:16] + struct.pack("<IHBB", len(f), 0, record, 0)
    image = pfs0([(f"Application_{TITLE:016x}.cnmt", listing + bytes(32))]); meta = nca(TITLE, keys, sign_key, 1, [partition(image, 0, 4096)])
    return pfs0([(sha(meta)[:16].hex() + ".cnmt.nca", meta)] + [(sha(f)[:16].hex() + ".nca", f) for _, f in made])

# ---- Command ----
def read_keys(path):
    if os.path.isdir(path): path = os.path.join(path, "prod.keys")
    if not os.path.isfile(path): sys.exit(f"There is no file at {path}")
    if os.path.getsize(path) > 1e6: sys.exit("That does not look like a prod.keys file. It should be a small text file.")
    found = {}; out = []
    for line in open(path, encoding="utf-8", errors="replace"):
        m = re.match(r"\s*(\w+)\s*[=,]\s*([0-9a-fA-F]+)\s*$", line.lstrip("\ufeff"))
        if m: found[m[1].lower()] = m[2]
    for name, size in (("header_key", 64), ("key_area_key_application_00", 32)):
        if name not in found: sys.exit(f'This file has no "{name}". Use the prod.keys file from your own console.')
        if len(found[name]) != size: sys.exit(f'"{name}" in this file is damaged ({len(found[name])} characters, expected {size}).')
        out.append(bytes.fromhex(found[name]))
    return out
def title_id(text, nacp, name):
    ID = struct.unpack_from("<Q", nacp, 0x3038)[0] if text is None else int(text, 16) if re.fullmatch(r"(0x)?[0-9a-fA-F]{16}", text) else 0
    if not ID: sys.exit(f"{name} has no title ID of its own. Add one, for example --id 05{sha(name.encode()).hex()[:10].upper()}0000, and keep it for every later version.")
    if ID >> 56 != 5 or ID & 0xFFFF: sys.exit("The title ID has to look like 05XXXXXXXXXX0000, so it can never be the ID of a real game.")
    return ID
def main(args):
    if "-h" in args or "--help" in args: print(__doc__); return
    ID = None
    if "--id" in args[:-1]: i = args.index("--id"); ID = args[i + 1]; args = args[:i] + args[i + 2:]
    if not 2 <= len(args) <= 3: print(__doc__); sys.exit(2)
    keyfile, game, out = [os.path.expanduser(a) for a in args + ["."]][:3]
    if not os.path.isdir(out) and not out.lower().endswith(".nsp"): sys.exit(f"There is no folder {out}. Give a folder that exists, or a file name that ends with .nsp")
    keys = read_keys(keyfile); parts = read_game(game); name = parts[0]; ID = title_id(ID, parts[2], name)
    version, sign_key, packages = prepare(ID, *parts); print(f"Making {name} {version}, title ID {ID:016X}...", flush=True); nsp = build(ID, keys, sign_key, packages)
    if os.path.isdir(out): out = os.path.join(out, file_name(ID, name, version))
    try:
        with open(out, "wb") as f: f.write(nsp)
    except OSError as e: sys.exit(f"Could not save the file: {e}")
    print(f"Ready: {os.path.abspath(out)} ({len(nsp) / 1e6:.1f} MB)")
if __name__ == "__main__": main(sys.argv[1:])
