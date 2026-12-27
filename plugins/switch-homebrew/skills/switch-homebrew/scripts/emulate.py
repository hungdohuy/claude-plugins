#!/usr/bin/env python3
"""Runs a Switch game on a PC without a console and without console files: the real ARM code of the game, libnx's C library and the console's graphics driver.
The console's services are replaced by small stand-ins, found by function name, so it needs the .elf with its symbols, not the .nro. It draws no picture.

    [VAR=value ...] python3 emulate.py build/NAME.elf romfs <frames>          about 20 seconds for a small game

What it finds: crashes in the start-up, too little memory, OpenGL errors, a stack that is too small, shaders the console's compiler refuses.
What it cannot find: speed, pictures, faults of the graphics chip itself (for one kind of those: SHADERS=... with check-shaders.py), real services.

    HEAP=0xCC00000      memory for the game in bytes. Try 0xCC00000 (204 MB, what is left when opened from the album) and 0x40000000 (1 GB, installed)
    APPLET=2            opened from the album (0: full memory)        NSO=1      started like an installed .nsp
    DOCK=1              on a television, 1920x1080                    PRESS=4    four controllers join and play
    SHADERS=folder      writes every compiled shader                  CRASH=1    a crash in frame 2, to see the game's crash report
    GPUDEAD=3           the chip refuses work from frame 3            MEM=1      names whoever asks for much memory
    KEYS=1              five kinds of controller press every button one after the other (40 frames), checks what the starter's poll() puts into pads
    STACK=0x100000      size of the main stack     LIM=50             seconds before it gives up

Lines with | are what the game writes to its log on the SD card. Good: it ends with "END exit", "gl errors 0", and "missing" lists nothing you use.
A service without a stand-in ends the run with "IPC not faked, from <function>": add a hook for the libnx function that called it (see @hook below)."""
import sys, os, struct, time, bisect, subprocess
try: from unicorn import *; from unicorn.arm64_const import *; from elftools.elf.elffile import ELFFile
except ImportError: sys.exit('First: pip install unicorn pyelftools')
if len(sys.argv) != 4: sys.exit(__doc__)
elf, romfs, frames = sys.argv[1], sys.argv[2], int(sys.argv[3]); romfs = romfs.rstrip('/') + '/'; OUT = os.environ.get('SHADERS', ''); OUT and os.makedirs(OUT, exist_ok=True); LIM = float(os.environ.get('LIM', '50')); STACK = int(os.environ.get('STACK', '0x100000'), 0); HEAP = int(os.environ.get('HEAP', '0x40000000'), 0); PRESS = os.environ.get('PRESS', '')
B = int(os.environ.get('BASE', '0x8000000'), 0); e = ELFFile(open(elf, 'rb')); mu = Uc(UC_ARCH_ARM64, UC_MODE_ARM); mu.ctl_set_cpu_model(UC_CPU_ARM64_A57)
for s in e.iter_segments():
    if s['p_type'] == 'PT_LOAD': a = B + s['p_vaddr']; n = (s['p_memsz'] + 0xfff + (a & 0xfff)) & ~0xfff; mu.mem_map(a & ~0xfff, n); mu.mem_write(a, s.data())
END = B + max(s['p_vaddr'] + s['p_memsz'] for s in e.iter_segments() if s['p_type'] == 'PT_LOAD')
sym = {}; tab = []
for s in e.get_section_by_name('.symtab').iter_symbols():
    if s['st_info']['type'] in ('STT_FUNC', 'STT_NOTYPE') and s['st_shndx'] != 'SHN_UNDEF' and not s.name.startswith('$'): sym.setdefault(s.name, s['st_value']); tab.append((s['st_value'], s.name, s['st_size']))
    elif s['st_info']['type'] == 'STT_OBJECT': sym.setdefault(s.name, s['st_value']); PADSIZE = s['st_size'] if s.name == 'pads' else globals().get('PADSIZE', 0)
tab.sort(); keys = [t[0] for t in tab]
def where(a):
    if not B <= a < END: return hex(a)
    i = bisect.bisect_right(keys, a - B) - 1; return f'{tab[i][1]}+{a - B - tab[i][0]:#x}'
HP = int(os.environ.get('HP', '0x100000000'), 0); mu.mem_map(HP, HEAP); ST = 0x80000000; mu.mem_map(ST, STACK); TLS = 0x70000000; mu.mem_map(TLS, 0x1000); ENV = 0x70010000; mu.mem_map(ENV, 0x1000); SH = 0x70100000; mu.mem_map(SH, 0x80000); RET = 0x70020000; mu.mem_map(RET, 0x1000); mu.mem_write(RET, b'\x00\x00\x20\xd4')
r32 = lambda a: struct.unpack('<I', mu.mem_read(a, 4))[0]; r64 = lambda a: struct.unpack('<Q', mu.mem_read(a, 8))[0]; w32 = lambda a, v: mu.mem_write(a, struct.pack('<I', v & 0xffffffff)); w64 = lambda a, v: mu.mem_write(a, struct.pack('<Q', v & (1 << 64) - 1))
X = [UC_ARM64_REG_X0 + i for i in range(29)]; x = lambda i: mu.reg_read(X[i])
def cs(a): 
    o = b''
    while True:
        c = mu.mem_read(a + len(o), 1); 
        if c == b'\0': return o.decode('latin1')
        o += c
q = ENV; 
for k, a, b in ((1, 0x1234, 0), (3, HP, HEAP), (6, (1 << 64) - 1, (1 << 64) - 1), (7, 0, 1), (14, 123, 456), (16, 22 << 16 | 5 << 8, 0x41544d4f53504852), (0, 0, 0)): mu.mem_write(q, struct.pack('<IIQQ', k, 0, a, b)); q += 24
files = {}; state = {'frames': 0, 'last': '', 'why': None, 'h': 100, 'va': 0x500000000, 'slot': 0, 'dock': int(os.environ.get('DOCK', '0'))}; t0 = time.time(); calls = {}
def log(*a): print(f'[{time.time() - t0:6.2f}]', *a, flush=True)
def stop(why): state['why'] = why; mu.emu_stop()
H = {}; SOUND = next((n for n in sym if n.startswith('_Z6appMix')), None)
def hook(name):
    def d(f):
        for n in name.split(): H[n] = f
        return f
    return d
@hook('''__appInit __appExit appletSetCpuBoostMode hidSetSupportedNpadIdType hidSetSupportedNpadStyleSet hidSetNpadJoyHoldType hidInitializeNpad hidInitialize hidSendVibrationValues hidInitializeVibrationDevices audoutInitialize audoutStartAudioOut audoutAppendAudioOutBuffer audoutStopAudioOut audoutExit
 threadCreate threadStart threadWaitForExit threadClose romfsMountSelf romfsUnmount nwindowSetCrop nwindowSetSwapInterval nwindowConfigureBuffer nwindowReleaseBuffers nwindowQueueBuffer nwindowCancelBuffer nvInitialize nvExit nvMapInit nvMapExit nvGpuInit nvGpuExit nvFenceInit nvFenceExit nvFenceWait nvMultiFenceWait
 nvClose nvQueryEvent eventWait eventClear eventClose nvioctlNvhostAsGpu_BindChannel nvioctlNvhostAsGpu_UnmapBuffer nvioctlNvhostAsGpu_InitializeEx nvioctlNvmap_Alloc nvioctlNvmap_Free nvioctlChannel_SetNvmapFd nvioctlChannel_ZCullBind nvioctlChannel_SetErrorNotifier nvioctlChannel_SetPriority
 nvioctlNvhostCtrl_EventRegister nvioctlNvhostCtrl_EventUnregister nvioctlNvhostCtrl_EventSignal armDCacheFlush armDCacheClean armICacheInvalidate __libnx_init_time smInitialize''')
def zero(): return 0
@hook('nvOpen')
def _(): state['h'] += 1; log('nvOpen', cs(x(1))); w32(x(0), state['h']); return 0
@hook('nvioctlNvmap_Create nvioctlNvmap_GetId')
def _(): state['h'] += 1; w32(x(2), state['h']); return 0
@hook('nvioctlNvhostAsGpu_MapBufferEx')
def _():
    sp = mu.reg_read(UC_ARM64_REG_SP); fixed = x(1) & 1; v = x(5) if fixed else state['va']; 
    if not fixed: state['va'] += (x(6) + 0x3ffff) & ~0x1ffff
    w64(r64(sp), v); return 0
@hook('nvioctlChannel_AllocObjCtx')
def _(): w64(x(3), 1); return 0
@hook('nvioctlChannel_AllocGpfifoEx2')
def _(): w32(x(7), 1); w32(x(7) + 4, 0); return 0
@hook('nvioctlChannel_SubmitGpfifo nvioctlChannel_KickoffPb')
def _():
    if os.environ.get('GPUDEAD') and state['frames'] >= int(os.environ['GPUDEAD']): return 0x1f5d # the console refuses work after a fault
    state['f'] = state.get('f', 0) + 1; w32(x(4), 1); w32(x(4) + 4, state['f']); return 0
@hook('nvGpuGetZcullCtxSize')
def _(): return 0x20000
@hook('nvGpuGetCharacteristics')
def _(): return SH + 0x70000
@hook('nvc0_screen_fence_update')
def _(): return r32(x(0) + 0x1c8)
@hook('nwindowIsValid')
def _(): return 1
@hook('nwindowSetDimensions')
def _(): state['w'], state['hh'] = x(1) & 0xffffffff, x(2) & 0xffffffff; return 0
@hook('nwindowGetDimensions')
def _(): w32(x(1), state.get('w', 1920)); w32(x(2), state.get('hh', 1080)); return 0
@hook('nwindowDequeueBuffer')
def _(): w32(x(1), state['slot']); state['slot'] = (state['slot'] + 1) % 2; x(2) and w32(x(2), 0); return 0
@hook('hidGetSharedmemAddr')
def _(): return SH
@hook('appletGetOperationMode')
def _(): return state['dock']
@hook('appletGetAppletType')
def _(): return int(os.environ.get('APPLET', '0'))
@hook('appletGetFocusState')
def _(): return 1
@hook('appletMainLoop')
def _():
    if SOUND and state['frames'] >= 1: # the sound thread's work, before every frame
        if 'back' not in state:
            state['back'] = mu.reg_read(UC_ARM64_REG_X30); state['songs'] = state.get('songs', 0) + 1
            mu.reg_write(X[0], HP + HEAP - 0x10000); mu.reg_write(X[1], 512); mu.reg_write(UC_ARM64_REG_X30, B + sym['appletMainLoop']); mu.reg_write(UC_ARM64_REG_PC, B + sym[SOUND]); return 'pc'
        mu.reg_write(UC_ARM64_REG_X30, state.pop('back'))
    state['frames'] += 1; f = state['frames']
    if KEYS: lookkeys(f - 1)
    if f <= 3 or f % 10 == 0: log('frame', f)
    if f == 2 and os.environ.get('CRASH'): # what the console does when the program touches a bad address
        d = SH + 0x50000; mu.mem_write(d, bytes(0x400)); w32(d, 0x101); [w64(d + 16 + 8 * i, x(i)) for i in range(29)]; o = 16 + 29 * 8; sp = mu.reg_read(UC_ARM64_REG_SP); lr = mu.reg_read(UC_ARM64_REG_X30)
        for v in (0xabc, lr, sp, B + 0x1234): w64(d + o, v); o += 8
        w32(d + o + 8 + 512 + 12, 0x92000046); w64(d + o + 8 + 512 + 16, 0xdead0000); mu.reg_write(UC_ARM64_REG_SP, B + sym['__nx_exception_stack'] + 0x8000); mu.reg_write(X[0], d); mu.reg_write(UC_ARM64_REG_X30, RET); mu.reg_write(UC_ARM64_REG_PC, B + sym['__libnx_exception_handler']); return 'pc'
    return int(f <= frames)
PADS_ = []; KEYS = os.environ.get('KEYS'); KSTYLE = [2, 4, 1, 8, 16]; kseen = [set() for _ in KSTYLE]; kbad = 0 # handheld, pair, Pro, one left, one right
KTWO = [0, 1, 2, 3, 6, 7, 8, 9, 13, 14, 15, 12, 4, 5]; KONE = [[24, 25, 14, 15, 12, 13, 4, 6, 8], [26, 27, 3, 2, 0, 1, 5, 7, 9]] # libnx bits in the order of Pad::hold
def pressed(i, f): return f - 4 if 4 <= f < 32 and f - 4 not in (10, 11) and not 16 <= f - 4 < 24 else -1 # not + and -, which end or pause a game, nor the sticks
def colours(): # what the console keeps in the shared memory of the controllers: Pro grey, left 11FF00, right 2233AA
    for q in range(10): e = SH + 0x9A00 + 0x5000 * q; mu.mem_write(e + 8, struct.pack('<III', 0, 0x030201, 0)); mu.mem_write(e + 20, struct.pack('<IIIII', 0, 0x00FF11, 0, 0xAA3322, 0))
def lookkeys(f):
    global kbad
    if f == 0: colours()
    if not 4 <= f <= 35: return
    if 'pads' not in sym or PADSIZE % 9: sys.exit('KEYS=1 needs the pads of the starter')
    for i in range(5):
        kind, hold, down, t0, t1 = struct.unpack('<iIIII', mu.mem_read(B + sym['pads'] + PADSIZE // 9 * i + 4, 20)); b = pressed(i, f); K = KTWO if i < 3 else KONE[i - 3]; want = 1 << K.index(b) if b in K else 0; kseen[i] |= {want} - {0}; tint = [0x11FF00, 0x2233AA] if i != 2 else [0x010203] * 2
        if (kind, hold, down) != (i, want, want) or [t0, t1] != tint: kbad += 1; print('KEYS wrong: frame', f, 'controller', i, 'kind', kind, 'button', b, 'hold', bin(hold), 'expected', bin(want), 'colours', hex(t0), hex(t1))
    if f == 35: print('KEYS', 'FAILED' if kbad else 'ok', '| buttons checked on each controller', [len(s) for s in kseen])
@hook('padUpdate')
def _(): # PRESS=4: that many controllers press A one after the other, then the first presses A again and all hold the stick, A and ZR
    p = x(0); k = int(PRESS or 0)
    if p not in PADS_: PADS_.append(p)
    i = PADS_.index(p); f = state['frames']; on = i < (5 if KEYS else max(k, 1)); style = KSTYLE[i % 5] if KEYS else 1 if i else 2; b = 0
    if KEYS and on: b = pressed(i, f); b = 1 << b if b >= 0 else 0; k = 0
    if k and on: b = (1 if (i and f == 3 + i) or (not i and f == 10) else 0) | (1 << 9 if f > 14 else 0)
    old = r64(p + PO); mu.mem_write(p + 4, struct.pack('<II', style if on else 0, 1 if on else 0)); mu.mem_write(p + 3, bytes([int(on and not i)])); w64(p + PO, b); w64(p + PO + 8, old); return 0
PO = 16
@hook('_open_r')
def _():
    p = cs(x(1)); log('open', p); state['wr'] = p; 
    if p.startswith('romfs:/'): f = open(romfs + p[7:], 'rb')
    else: mu.mem_write(ERR, b'\2\0\0\0'); return (1 << 64) - 1
    n = 50 + len(files); files[n] = f; return n
@hook('_read_r')
def _(): d = files[x(1)].read(x(3)); mu.mem_write(x(2), d); return len(d)
@hook('_lseek_r')
def _(): return files[x(1)].seek(struct.unpack('<q', struct.pack('<Q', x(2)))[0], x(3) & 3) if x(1) in files else (1 << 64) - 1
@hook('_close_r')
def _(): return 0
@hook('_fstat_r _isatty_r _stat_r mkdir')
def _(): return (1 << 64) - 1
@hook('_write_r')
def _(): log('WRITE', bytes(mu.mem_read(x(2), x(3)))); return x(3)
@hook('_mesa_error')
def _(): 
    n = state['gle'] = state.get('gle', 0) + 1
    if n < 8: log('GL ERROR', hex(x(1)), cs(x(2)), 'from', where(mu.reg_read(UC_ARM64_REG_X30)))
    return None
def up(n=0x700): # callers, from the stack
    sp = mu.reg_read(UC_ARM64_REG_SP); s = struct.unpack(f'<{n // 8}Q', mu.mem_read(sp, min(n, ST + STACK - sp) // 8 * 8 if ST + STACK - sp < n else n)) if ST + STACK - sp >= n else (); T = B + e.get_section_by_name('.text')['sh_size']; r = []
    for v in s:
        if B < v < T:
            w = where(v).split('+')[0]
            if w not in r: r.append(w)
    return r
BIG = {}
@hook('nvMapCreate')
def _():
    if os.environ.get('MEM'):
        k = ('gpu', state.get('phase', ''), x(2)); 
        if x(2) >= 400000: print(f"   gpu {x(2) / 1048576:7.2f} MB after {(LOG[-1][1].split()[-1] if LOG else '')}: {' < '.join(up()[:9])}")
        BIG[LOG[-1][1].split()[-1] if LOG else ''] = BIG.get(LOG[-1][1].split()[-1] if LOG else '', 0) + x(2)
    return None
@hook('_malloc_r _memalign_r _realloc_r')
def _():
    n = {'_malloc_r': x(1), '_memalign_r': x(2), '_realloc_r': x(2)}[state['last']]
    if n >= 1000000 and os.environ.get('MEM'): print(f"   cpu {n / 1048576:7.2f} MB {state['last']}: {' < '.join(up(0x300)[:5])}")
    return None
SHN = {}
@hook('nv50_ir_generate_code')
def _():
    if OUT: state['ir'] = (x(0), mu.reg_read(UC_ARM64_REG_X30)); state.setdefault('irs', []).append(state['ir'])
    return None
@hook('nvc0_program_upload')
def _(): return None
@hook('fsFileGetSize')
def _(): w64(x(1), 0); return 0
@hook('appletGetGpuErrorDetectedSystemEvent')
def _(): return 0x1234
@hook('appletSetDelayTimeToAbortOnGpuError')
def _(): log('abort delay', x(0)); return 0
def gpubad(): return os.environ.get('GPUDEAD') and state['frames'] >= int(os.environ['GPUDEAD'])
@hook('nvioctlChannel_GetErrorNotification')
def _():
    if gpubad(): mu.mem_write(x(1), struct.pack('<QIHH', 1, 31, 0, 0xffff))
    return 0
@hook('nvioctlChannel_GetErrorInfo')
def _():
    if gpubad(): w32(x(1), 1); w32(x(1) + 4, 0xbeef)
    return 0
@hook('fsdevGetDeviceFileSystem')
def _(): return SH + 0x60000
@hook('fsFsDeleteFile fsFsCreateFile fsFsOpenFile fsFileClose')
def _(): return 0
LOG = []
@hook('fsFileWrite')
def _(): s = bytes(mu.mem_read(x(2), x(3))).decode('latin1'); LOG.append((x(1), s)); print('   |', s, end=''); return 0
@hook('diagAbortWithResult fatalThrow')
def _(): stop('ABORT result ' + hex(x(0))); return 0
@hook('eglInitialize eglChooseConfig eglCreateWindowSurface eglCreateContext eglMakeCurrent eglSwapBuffers')
def note(): return None
ERR = SH + 0x7f000; ch = SH + 0x70000
C = {'arch': (0, 0x120), 'impl': (4, 0xb), 'rev': (8, 0xa1), 'num_gpc': (12, 1)}
hooks = {}
def irret(uc, a, size, _):
    if 'ir' not in state or a != state['ir'][1]: return
    q = state.pop('ir')[0]; c, n = r64(q + 24), struct.unpack('<I', mu.mem_read(q + 32, 4))[0]; ty = mu.mem_read(q + 2, 1)[0]; nm = LOG[-1][1].split()[-1] if LOG else 'x'; i = SHN[nm, ty] = SHN.get((nm, ty), 0) + 1
    open(f"{OUT}/{nm}.{ty}.{i}.bin", 'wb').write(bytes(mu.mem_read(c, n)))
def tramp(uc, a, size, name):
    if name == 'nv50_ir_generate_code' and OUT:
        lr = mu.reg_read(UC_ARM64_REG_X30)
        if lr not in SHN: SHN[lr] = 1; mu.hook_add(UC_HOOK_CODE, irret, None, lr, lr)
    calls[name] = calls.get(name, 0) + 1; state['last'] = name; r = H[name]()
    if r is None:
      if name not in ('nv50_ir_generate_code', 'nvc0_program_upload', '_mesa_error', 'nvMapCreate', '_malloc_r', '_memalign_r', '_realloc_r') and not (name == 'eglSwapBuffers' and state['frames'] > 3): log(name, 'from', where(mu.reg_read(UC_ARM64_REG_X30)))
      return
    if r == 'pc': return
    mu.reg_write(UC_ARM64_REG_X0, r & (1 << 64) - 1); mu.reg_write(UC_ARM64_REG_PC, mu.reg_read(UC_ARM64_REG_X30))
missing = [n for n in H if n not in sym]
for n in H:
    if n in sym: a = B + sym[n]; mu.hook_add(UC_HOOK_CODE, tramp, n, a, a)
print('not in this build:', missing)
def intr(uc, no, _):
    pc = mu.reg_read(UC_ARM64_REG_PC); 
    if no != 2:
        stop('exit' if pc == RET else f'exception {no} at {where(pc)}'); return # RET: back in the homebrew menu
    k = struct.unpack('<I', mu.mem_read(pc - 4, 4))[0] >> 5 & 0xffff; r = 0
    if k == 0x29: # svcGetInfo
        i, sub = x(1), x(3); v = {2: 0x1000000000, 3: 0x100000000, 4: HP, 5: HEAP, 6: HEAP, 7: 0x4000000, 11: 777, 12: 0x8000000, 13: 0x7ff8000000, 14: 0x2000000000, 15: 0x80000000}.get(i, 0); mu.reg_write(X[1], v)
    elif k == 6:
        a = x(2); lo, hi, st = (B, END + 0xfff & ~0xfff, 3) if B <= a < END else (HP, HP + HEAP, 5) if HP <= a < HP + HEAP else (ST, ST + STACK, 11) if ST <= a < ST + STACK else (a & ~0xfff, (a & ~0xfff) + 0x10000000, 0); mu.mem_write(x(0), struct.pack('<QQIIIIII', lo, hi - lo, st, 0, 3 if st else 0, 0, 0, 0)); mu.reg_write(X[1], 0)
    elif k == 1: print('   heap asked', x(1) >> 20, 'MB'); mu.reg_write(X[1], HP)
    elif k in (0x15, 0x45): state['h'] += 1; mu.reg_write(X[1], state['h'])
    elif k == 0x26: stop('svcBreak ' + hex(x(0)) + ' ' + hex(x(1))); return
    elif k in (7, 0xa): stop('exit'); return
    elif k == 0x18: mu.reg_write(X[1], 0)
    elif k == 0x1f or k == 0x21: stop(f'IPC not faked, from {where(mu.reg_read(UC_ARM64_REG_X30))}'); return
    calls[f'svc{k:x}'] = calls.get(f'svc{k:x}', 0) + 1; mu.reg_write(X[0], r)
mu.hook_add(UC_HOOK_INTR, intr)
def bad(uc, kind, a, size, v, _): state['why'] = f'BAD MEMORY {"write" if kind in (UC_MEM_WRITE_UNMAPPED, UC_MEM_WRITE_PROT) else "fetch" if kind == UC_MEM_FETCH_UNMAPPED else "read"} at {a:#x} size {size}'; return False
mu.hook_add(UC_HOOK_MEM_INVALID, bad)
mu.reg_write(UC_ARM64_REG_CPACR_EL1, 3 << 20); mu.reg_write(UC_ARM64_REG_TPIDRRO_EL0, TLS); mu.reg_write(UC_ARM64_REG_SP, ST + STACK); mu.reg_write(X[0], 0 if os.environ.get('NSO') else ENV); mu.reg_write(X[1], 0x1234 if os.environ.get('NSO') else 0); mu.reg_write(X[1], 0xbeef if os.environ.get('NSO') else (1 << 64) - 1); mu.reg_write(UC_ARM64_REG_X30, 0 if os.environ.get('NSO') else RET)
mu.mem_write(ch, struct.pack('<4IQQ10I2IQ12I2IQQ'.replace('10I2I', '12I'), 0x120, 0xb, 0xa1, 1, 0x40000, 0, 2, 0x20, 0x20000, 0x20000, 0x1b, 0x30000, 1, 0x503, 0x503, 0x80, 0x28, 0, 0x55, 0x902d, 0xb197, 0xb1c0, 0xb06f, 0xa140, 0xb0b5, 1, 0, 2, 1, 0, 1, 0x21d70, 0, 0x6230326D67, 0)) # what the chip says about itself
mu.mem_write(ST, b'\xa5' * STACK); 
try: mu.emu_start(B, 0, timeout=int(LIM * 1e6)); 
except UcError as ex: state['why'] = (state['why'] or '') + ' ' + str(ex)
pc = mu.reg_read(UC_ARM64_REG_PC); log('END', state['why'] or 'time limit', '| pc', where(pc), hex(pc - B), '| lr', where(mu.reg_read(UC_ARM64_REG_X30)), '| frames', state['frames'], '| last fake', state['last'])
if state['why'] and state['why'] != 'exit':
    sp = mu.reg_read(UC_ARM64_REG_SP); print('regs', ' '.join(f'x{i}={x(i):x}' for i in range(29)), f'sp={sp:x} (stack used {ST + STACK - sp:#x})'); n = min(0x1800, ST + STACK - sp); s = struct.unpack(f'<{n // 8}Q', mu.mem_read(sp, n // 8 * 8)); T = B + e.get_section_by_name('.text')['sh_size']
    print('stack:', *[where(v) for v in s if B < v < T][:40], sep='\n  ')
d = bytes(mu.mem_read(ST, STACK)); u = len(d) - len(d.lstrip(b'\xa5')); print('stack peak', hex(STACK - u), 'of', hex(STACK)); hp = [i for i in range(0, HEAP, 0x10000) if any(mu.mem_read(HP + i, 16)) or any(mu.mem_read(HP + i + 0x8000, 16))]; print('gpu MB by step', {k: round(v / 1048576, 1) for k, v in BIG.items()}); print('sound blocks', state.get('songs', 0)); print('gl errors', state.get('gle', 0)); print('heap top touched', (max(hp) >> 20) if hp else 0, 'MB')
if os.environ.get('CALLS'): print({k: v for k, v in calls.items() if v > 0})
