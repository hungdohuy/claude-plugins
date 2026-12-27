#!/usr/bin/env python3
"""Downloads the Switch compiler (devkitA64, libnx, Mesa, portlibs) without installing anything.

    python3 get-toolchain.py <folder> [--latest]        then: export DEVKITPRO=<folder>/opt/devkitpro

For machines where pkg.devkitpro.org or apt.devkitpro.org are blocked but Docker Hub is not. It takes devkitPro's official image
devkitpro/devkita64 layer by layer, checks every SHA-256, and unpacks only what a Switch game needs (about 700 MB to download, 750 MB on disk).
Without --latest it takes the image that is known to work: gcc 15.2.0, libnx 4.12.0, Mesa 20.1."""
import concurrent.futures, hashlib, json, os, sys, tarfile, urllib.request

REPO, KNOWN = "devkitpro/devkita64", "sha256:82575ea78651b530b2e232bb3799cfd1fe331514e053d5f724bb4b28191fb79d"
WANT = tuple("opt/devkitpro/" + n for n in ("devkitA64", "libnx", "portlibs", "tools", "examples/switch", "licenses", "cmake", "switchvars.sh", "devkita64.sh", "portlibs_prefix.sh"))
KINDS = "application/vnd.oci.image.index.v1+json, application/vnd.docker.distribution.manifest.list.v2+json, application/vnd.oci.image.manifest.v1+json, application/vnd.docker.distribution.manifest.v2+json"

class NoToken(urllib.request.HTTPRedirectHandler): # the registry forwards to a storage host that must not get the token
    def redirect_request(self, *a):
        r = super().redirect_request(*a); r.headers.pop("Authorization", None); r.unredirected_hdrs.pop("Authorization", None); return r
web = urllib.request.build_opener(NoToken)
def get(path):
    token = json.load(web.open(f"https://auth.docker.io/token?service=registry.docker.io&scope=repository:{REPO}:pull"))["token"]
    return web.open(urllib.request.Request(f"https://registry-1.docker.io/v2/{REPO}/{path}", headers={"Authorization": "Bearer " + token, "Accept": KINDS}))
def manifest(name):
    raw = get("manifests/" + name).read()
    if name.startswith("sha256:") and hashlib.sha256(raw).hexdigest() != name[7:]: sys.exit("The image list is damaged. Try again.")
    m = json.loads(raw)
    if "manifests" in m: return manifest(next(x["digest"] for x in m["manifests"] if x["platform"]["architecture"] == "amd64" and x["platform"]["os"] == "linux"))
    return m
def layer(d, folder):
    path = os.path.join(folder, d[7:] + ".tgz"); h = hashlib.sha256()
    with get("blobs/" + d) as r, open(path, "wb") as o:
        while True:
            b = r.read(1 << 20)
            if not b: break
            o.write(b); h.update(b)
    if h.hexdigest() != d[7:]: sys.exit("A part arrived damaged. Try again.")
    print("downloaded", d[7:19], flush=True); return path

if len(sys.argv) < 2 or sys.argv[1].startswith("-"): sys.exit(__doc__)
root = os.path.abspath(sys.argv[1]); os.makedirs(root, exist_ok=True); m = manifest("latest" if "--latest" in sys.argv else KNOWN)
with concurrent.futures.ThreadPoolExecutor(4) as pool: files = list(pool.map(lambda l: layer(l["digest"], root), m["layers"]))
for f in files: # in order: later layers replace files of earlier ones
    with tarfile.open(f) as t:
        t.extractall(root, members=(x for x in t if x.name.startswith(WANT) and not os.path.basename(x.name).startswith(".wh.")), filter="tar")
    os.remove(f)
kit = os.path.join(root, "opt/devkitpro"); need = ("devkitA64/bin/aarch64-none-elf-g++", "libnx/switch.specs", "tools/bin/elf2nro", "portlibs/switch/lib/libEGL.a")
missing = [n for n in need if not os.path.exists(os.path.join(kit, n))]
if missing: sys.exit(f"Incomplete, these are missing: {missing}")
print("Ready. Now run:\n    export DEVKITPRO=" + kit)
