# EBOOT spike: patching a game's EBOOT.BIN on the PS3 itself

Can a homebrew app decrypt LittleBigPlanet's `EBOOT.BIN`, hook Patchwork into it and re-encrypt it on the console, so
that nobody needs Refresher on a PC? This folder is the test for that: a bare PPU program (no UI) that runs
scetool, ported to the PPU, and a C port of Refresher's SPRXPatcher hook. Results so far are in RPCS3 only (2026-12-24).

## What it found (RPCS3, LBP2 01.33 digital, NPUA80662)

| Step | Result on the PPU | Time in RPCS3* |
|---|---|---|
| Decrypt (NPDRM, `.rap`) | ELF byte-identical to the host decryption | 0.18 s |
| Hook (`hook.c`) | ELF byte-identical to SPRXPatcher's (Refresher's) output | 0.02 s |
| Re-encrypt, NPDRM (Refresher's options) | the host decrypts it to the same ELF; LBP2 boots from it | 1.7 s |
| Re-encrypt, disc (Refresher's options) | same; LBP2 boots from it too | 1.6 s |
| Backup + install (`EBOOT.BIN.ORIG`) | done by the program itself | 0.01 s |
| Hooked game | runs the loader, loads `/dev_hdd0/plugins/patchwork.sprx`; Patchwork 2.0 logs its version, config, LBP2 patches | |

\* RPCS3 recompiles the PPU on an Apple M-series: a real Cell will be slower, mostly in the encrypt's zlib deflate.

The crypto needs no new work: scetool is portable C and builds for the PPU with two fixes, both applied to a
copy by `build.sh`:

- **Endianness.** scetool keys its byte swaps on `LITTLE_ENDIAN`, which newlib also defines. On the PPU this
  build keys them on its own macro. It also takes `s8`/`u8`... from `ppu-types.h`.
- **A scetool bug, on every host.** `_sce_encrypt_header` encrypts with the keyset's own `riv` as the CBC IV,
  and CBC overwrites it. After one encrypt, the next decrypt of a SELF with the same key revision (0x0A) in
  the same process gets garbage and crashes. Refresher never decrypts after encrypting in one process, so it
  never hit this. The fix is to encrypt with a copy of the IV, as the decrypt does.

Three findings about the plugin and RPCS3, none of them about the EBOOT:

- **The PS3DK build of the plugin has no TOC restore after calls to imported functions.** The call site
  keeps the `nop` where `lwz r2,40(r1)` should be: `bl` to `.sceStub.text`, then `nop`. So after its first
  firmware call, the plugin runs with another module's TOC. In RPCS3 the TOC is 0 and the plugin crashes
  ("Narrowing error") right after `cellSysmoduleLoadModule`. On a console it would read the wrong memory.
  Running `sprxlinker patchwork.prx` before `make_sprx` fixes it: with that build, Patchwork 2.0 ran normally
  from the hook. The ps3-self CMake helper does this for SELFs, but the plugin's Makefile doesn't do it for
  the PRX.
- **RPCS3's LLVM recompiler can't load the PS3DK SPRX.** It reports "Unsupported relocation(1)" on the
  `sys_prx_version` variable import, fails to load the compiled object, and the game stalls. With the PPU
  decoder on "Interpreter (static)" it loads. The SDK-built 1.2 SPRX in Refresher's resources loads under LLVM.
- **RPCS3 empties `/dev_hdd0/tmp` at every boot.** That's why the jobs and the log are in `/dev_hdd0/eboot-spike/`.

What RPCS3 can't prove is in "On the console" below.

## Files

- `src/spike.c`: runs the jobs in `/dev_hdd0/eboot-spike/jobs.txt` and logs each step and its time to the TTY
  and to `/dev_hdd0/eboot-spike/spike.log`.
- `src/hook.c`: the SPRXPatcher hook in C, byte for byte. Unlike SPRXPatcher, it refuses an ELF that's
  already hooked (-4) and an entry point whose first 4 instructions branch relatively (-6).
- `CMakeLists.txt` and `build.sh`: scetool + zlib + the program, for the PPU: `eboot-spike.fake.self` and
  `eboot-spike.pkg` (EBSP00001).
- `fetch-zlib.sh`: zlib 1.3.1's sources, checksum-verified. PS3DK has no zlib.
- `host/`: the same scetool and `hook.c` for the Mac/Linux host, to check the PPU's output against.
- `LICENSE-SPRXPatcher`: SPRXPatcher's MIT licence, for the loader stub in `hook.c`.

**No keys and no Sony code here.** scetool's keys are compiled in from its `files.h`. The build copies
scetool from a `libscetool-go` checkout into `dumps/eboot-spike/` (gitignored), and builds there. Decrypted
ELFs only ever exist on the console or in RPCS3's `dev_hdd0`, and under `dumps/`.

## Build

From Patchwork's root:

```sh
sh experiments/eboot-spike/fetch-zlib.sh
docker run --rm -v "$PWD":/src -v "$PWD/../libscetool-go/scetool":/scetool:ro -w /src nyirsh/vitals-ps3-sdk \
  sh experiments/eboot-spike/build.sh
sh experiments/eboot-spike/host/build-host.sh      # optional: the host reference
```

Output goes to `dumps/eboot-spike/build/`.

## Run

Write a job list to `/dev_hdd0/eboot-spike/jobs.txt`, then start the program: in RPCS3,
`rpcs3 --no-gui dumps/eboot-spike/build/eboot-spike.fake.self`; on a console, install the `.pkg`. For example:

```
# rap <dir> is the default, RPCS3's /dev_hdd0/home/00000001/exdata. On a console, .rif + act.dat:
#   rif /dev_hdd0/home/00000001/exdata /dev_hdd0/home/00000001/exdata/act.dat
#   idps
decrypt /dev_hdd0/game/NPUA80662/USRDIR/EBOOT.BIN /dev_hdd0/eboot-spike/orig.elf
hook /dev_hdd0/eboot-spike/orig.elf /dev_hdd0/eboot-spike/hooked.elf /dev_hdd0/plugins/patchwork.sprx
encrypt-npdrm UP9000-NPUA80662_00-GLITTLEBIG000001 /dev_hdd0/eboot-spike/hooked.elf /dev_hdd0/eboot-spike/hooked.BIN
decrypt /dev_hdd0/eboot-spike/hooked.BIN /dev_hdd0/eboot-spike/check.elf
copy /dev_hdd0/game/NPUA80662/USRDIR/EBOOT.BIN /dev_hdd0/game/NPUA80662/USRDIR/EBOOT.BIN.ORIG
copy /dev_hdd0/eboot-spike/hooked.BIN /dev_hdd0/game/NPUA80662/USRDIR/EBOOT.BIN
```

For a disc game's update, use `encrypt-disc <in> <out>`.

`check.elf` is shorter than `hooked.elf`, and that's expected. scetool's decrypt writes the program headers
right after the ELF header, not at `e_phoff`, and the hook moved them. The segments are the same.

## On the console

RPCS3 checks no signatures and runs no `.rif` licences. Still to check on hardware (HEN and CFW):

- The console's loader accepts the re-encrypted SELF. The format is Refresher's: NPDRM, key revision 0x0A,
  auth ID 0x1010000001000003, FREE licence; or disc. Refresher's EBOOTs boot on both.
- `.rif` + `act.dat` + the IDPS. The IDPS comes from syscall 870 (`idps` job), which may need privileges a
  game process doesn't have.
- Time and memory on a real Cell. One step peaks around 50 MB.
- Patchwork connecting to the server. Headless, RPCS3 never reached the game's login.
