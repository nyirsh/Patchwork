# Patchwork

> TLDR: if you're looking to play LBP online, _safely_.
> Check out the latest version of [Refresher](https://github.com/LittleBigRefresh/Refresher/releases/latest),
> Bonsai's official patcher.

Patchwork is an SPRX module that patches the LittleBigPlanet series of games
to fix some of the many security vulnerabilities the games have.

## Contents

- [Current Fixes](#current-fixes)
- [Future Fixes](#future-fixes)
- [Supported Games](#supported-games)
  - [LittleBigPlanet](#littlebigplanet)
  - [LittleBigPlanet 2](#littlebigplanet-2)
  - [LittleBigPlanet 3](#littlebigplanet-3)
- [Adding a Game Version](#adding-a-game-version)
  - [Check whether your release is already supported](#check-whether-your-release-is-already-supported)
  - [Port Patchwork to a new build](#port-patchwork-to-a-new-build)
- [Building](#building)
- [Installation](#installation)
- [Licence](#licence)
- [Credits](#credits)

## Current Fixes

1. **Disabling P2P script syncing**

   Removes remote script downloading between clients;  
   patching the ability to send malicious scripts to joined players.

2. **Join Request verification**

   Improves logic around the handling of join requests;  
   patching force-join by disallowing auto-join for those not explicitly invited.

3. **Custom XXTea key for packets** (Optional)

   Sets a custom key used to encrypt network packets;  
   prevents anyone without the same key from being able to join/be joined by others.

Additional features include being able to patch the game's server URL and digest key.

At startup, Patchwork also asks GitHub for its latest release over HTTPS, and the popup it shows
through webMAN MOD says when a newer one is out. It downloads nothing. To turn the check off, set
`enable_updates = false` under `[updates]` in the game's config, or Update check Off in the app.

## Future Fixes

> [!NOTE]
> All known major security vulnerabilities are addressed by Patchwork.

If you identify new vulnerabilities, please follow the steps in [SECURITY.MD](/SECURITY.MD) or [Report an Advisory](https://github.com/HugeSpaceship/Patchwork/security/advisories/new).

## Supported Games

Patchwork patches the game's code at fixed addresses, so it supports exact builds of each game: the
last update of each one. Update your game to that version before using Patchwork. On any other build
it patches nothing and shows "Failed to detect game, your online is not safe!".

Every release of a game shares the same last build, whatever its region or edition, except
LittleBigPlanet 3 in Japan, which stopped at 01.21 and has a build of its own:

| Game                   | Version | Decrypted EBOOT SHA-256                                            |
| ---------------------- | ------- | ------------------------------------------------------------------ |
| LittleBigPlanet        | 01.30   | `686ad6a29d92cf71e7eca9a18765018580a0a3baa89e2f6b24c76c1a98c70ab9` |
| LittleBigPlanet 2      | 01.33   | `afcec8515419fc51c29bf9e6d0a4925c3cac2522554e1877c4eb5b4366ad0a4a` |
| LittleBigPlanet 3      | 01.26   | `a47db1ffa542afeb06ce6939a7c85fd6b274a675d2bcc68f523ded6fa23e1dc1` |
| LittleBigPlanet 3 (JP) | 01.21   | `71204fb7e4a6bf14a5d7c7d6008d08d3aa908eda19ab565f9dade71357b1bea4` |

Per release:

- **Verified** means its last update was decrypted and is byte-for-byte that build.
- **Expected** means its last update is the same version, but couldn't be decrypted (digital releases need their license) to 100% verify it.
- **Unknown** means Sony's server has no update for it, so its build can only be checked from the disc.

### LittleBigPlanet

| Title ID  | Region        | Edition          | Format  | Status   |
| --------- | ------------- | ---------------- | ------- | -------- |
| BCUS98148 | North America | Standard         | Disc    | Verified |
| BCUS98208 | North America | Game of the Year | Disc    | Verified |
| NPUA80472 | North America | Standard         | Digital | Verified |
| BCES00141 | Europe        | Standard         | Disc    | Verified |
| BCES00611 | Europe        | Game of the Year | Disc    | Verified |
| NPEA00241 | Europe        | Standard         | Digital | Verified |
| BCAS20058 | Asia          | Standard         | Disc    | Verified |
| BCAS20078 | Asia          | Game of the Year | Disc    | Verified |
| BCJS30018 | Japan         | Standard         | Disc    | Verified |
| NPJA00052 | Japan         | Standard         | Digital | Expected |
| NPHA80092 | Korea         | Standard         | Digital | Expected |
| BCKS10059 | Korea         | Standard         | Disc    | Unknown  |
| BCUS98199 | North America | Standard         | Disc    | Unknown  |

### LittleBigPlanet 2

| Title ID  | Region         | Edition             | Format  | Status   |
| --------- | -------------- | ------------------- | ------- | -------- |
| BCUS98245 | North America  | Standard            | Disc    | Verified |
| BCUS98372 | North America  | Special Edition     | Disc    | Verified |
| NPUA80662 | North America  | Standard            | Digital | Verified |
| BCES00850 | Europe         | Standard            | Disc    | Verified |
| BCES01345 | Europe         | Special Edition     | Disc    | Verified |
| BCES01693 | Europe         | Extras Edition      | Disc    | Verified |
| NPEA00324 | Europe         | Standard            | Digital | Verified |
| NPEA00437 | Europe         | Extras Edition      | Digital | Expected |
| BCES01086 | United Kingdom | Standard            | Disc    | Verified |
| BCES01346 | United Kingdom | Special Edition     | Disc    | Verified |
| BCES01694 | United Kingdom | Extras Edition      | Disc    | Verified |
| BCAS20113 | Asia           | Standard            | Disc    | Verified |
| BCAS20201 | Asia           | Special Edition     | Disc    | Verified |
| NPHA80161 | Asia           | Standard            | Digital | Expected |
| BCJS30058 | Japan          | Standard            | Disc    | Verified |
| BCUS98249 | North America  | Collector's Edition | Disc    | Unknown  |
| BCUS90260 | North America  | Special Edition     | Disc    | Unknown  |
| BCKS10150 | Korea          | Standard            | Disc    | Unknown  |

### LittleBigPlanet 3

| Title ID  | Region         | Edition  | Format  | Status           |
| --------- | -------------- | -------- | ------- | ---------------- |
| BCUS98362 | North America  | Standard | Disc    | Verified         |
| BCUS81138 | Latin America  | Standard | Disc    | Verified         |
| NPUA81116 | North America  | Standard | Digital | Verified         |
| BCES01663 | Europe         | Standard | Disc    | Verified         |
| BCES02068 | United Kingdom | Standard | Disc    | Verified         |
| NPEA00515 | Europe         | Standard | Digital | Verified         |
| BCAS20322 | Asia           | Standard | Disc    | Verified         |
| NPHA80277 | Asia           | Standard | Digital | Expected         |
| BCJS30095 | Japan          | Standard | Disc    | Verified (01.21) |
| NPJA00123 | Japan          | Standard | Digital | Expected (01.21) |

> [!NOTE]
> **Own an Unknown or Expected release?** You can finish checking it:
>
> - **Unknown discs:** Sony never published an update under their title IDs. Most likely the disc
>   carries another title ID inside, and gets that one's update, or it already holds a final build.
>   Only the disc can tell.
> - **Expected digital releases:** their last update is the right version, but decrypting it needs
>   the game's license, which only an owner has.
>
> Please follow
> [Check whether your release is already supported](#check-whether-your-release-is-already-supported)
> and open an issue with what you find.

## Adding a Game Version

If your release is **Unknown**, **Expected** or missing from these lists, you can check it from your own console, and if
it turns out to be a different build, port Patchwork to it.

### Check whether your release is already supported

You need the game on your PS3 with its updates installed (start it once while online), a way to copy
files off the console, and [RPCS3](https://rpcs3.net) on your computer to decrypt the executable.

1. **Find where the game runs from.** Once an update is installed, the PS3 runs the game from
   `/dev_hdd0/game/<TITLE ID>/`, and digital releases always live there. The folder's name is the title
   ID the game takes its updates from, which for a disc isn't always the one printed on it: note both.
   A disc with no folder there, or one without `USRDIR/EBOOT.BIN` in it (only installed game data),
   has no update installed, and runs from the disc itself: `/dev_bdvd/PS3_GAME/`.
2. **Copy two files from that folder:** `PARAM.SFO` and `USRDIR/EBOOT.BIN`. On a console with custom
   firmware or HEN, the FTP server of webMAN MOD or multiMAN is the easiest way; a file manager such as
   multiMAN can also copy them to a USB stick.
3. **Read the version.** `PARAM.SFO` holds `TITLE_ID` and `APP_VER`; any PARAM.SFO viewer shows them.
4. **Decrypt the executable** with RPCS3:
   `rpcs3 --decrypt EBOOT.BIN`, which writes `EBOOT.elf` next to it. A digital release also needs its
   license: export it as a `.rap` from your console (Apollo Save Tool can) and put it in RPCS3's
   `dev_hdd0/home/00000001/exdata` first.
5. **Hash it:** `shasum -a 256 EBOOT.elf` (or `Get-FileHash EBOOT.elf` on Windows).

Then open an issue with the title ID on the disc or case, the folder's title ID, `APP_VER` and the hash.
If the hash is in the table above, your release is supported as it is, and it can be listed here and in
`lbpdefs/`. If it isn't, it's a different build: see below.

### Port Patchwork to a new build

If the hash isn't in the table, the build is different, and Patchwork needs its own addresses for it.
Put the decrypted executable in `dumps/<TITLE ID>/EBOOT.elf` (it's ignored by git: never commit Sony's
code), along with one of a supported build, and compare the code around each patch with
`tools/ppcdis.py`:

```
python3 tools/ppcdis.py dumps/BCUS98148/EBOOT.elf 0x81b80 0x81bd0
```

For each address in [src/offsets.h](src/offsets.h), find the same code or data in the new build: strings
(server URLs, digest key, user agent) can be found by searching for their text, and code by its
instructions around the patch. Then:

1. Add the new build's addresses to `src/offsets.h`, as a block of its own.
2. Add its patch list to `src/hooks/patches.c`, a `GameBuild` for it in `src/globals.h` (and which
   game it is to `GameSeries`), a check that recognises it to `GetLBPGameBuild`, and a `case` for it
   in `start()` in `src/prx.c`.
3. Add its script blocker to `src/hooks/script-block.s` and its force-join fix to
   `src/hooks/forcejoin-patch.s`. Their branch targets are absolute addresses in the game's code,
   so they have to be redone for the new build, not copied.
4. Add a definition to `lbpdefs/`, used to generate the RPCS3 patch. Its `ppu_hash` is the key RPCS3
   picks the patch by; `tools/ppuhash.py` prints it:

   ```
   python3 tools/ppuhash.py dumps/<TITLE ID>/EBOOT.elf
   ```

5. Test it in RPCS3 and, if you can, on a PS3: the game should connect to your server, and
   `/dev_hdd0/plugins/patchwork/patchwork.log` should say which patches were applied.

Then open a pull request.

## Building

Patchwork builds with [PS3DK](https://github.com/FirebirdTA01/PS3DK), an open-source PS3 SDK with
the official SDK's API. The easiest way is the `nyirsh/vitals-ps3-sdk` image, which has PS3DK, on any
computer with Docker (x86-64 or ARM):

```sh
docker run --rm -v "$PWD":/src -w /src nyirsh/vitals-ps3-sdk \
    sh -c 'scripts/install-make-sprx.sh && PS3DEV=/opt/ps3dk-src/stage/ps3dev make'
```

Elsewhere, set `PS3DEV` to where PS3DK is installed. `scripts/install-make-sprx.sh` (Debian or Ubuntu,
as root) builds PSL1GHT's `make_sprx` as `psl1ght-make_sprx`, which signs the plugin like a game's
module: PS3DK's own `make_sprx` can't.

`make` builds `patchwork-signed.sprx`, the plugin, and `patchwork.prx`, the unsigned module that
`make patches` (with Go installed) turns into the RPCS3 patch, `patchwork-rpcs3-patch.yml`. It no
longer builds a fake-signed `.sprx`.
`tests/run.sh` runs the plugin's tests on your computer, with any C compiler.

On GitHub, pushing a tag (or starting the Build workflow by hand) builds all three; they're in the run's artifacts.

`make app` (in the same image) builds the PS3 app as well, `app/build/patchwork-app.pkg`, carrying the
plugin. It patches games' EBOOTs on the console itself, with scetool, so its build downloads two
sources at pinned versions, checked against their SHA-256: zlib, and scetool from
[libscetool-go](https://github.com/HugeSpaceship/libscetool-go) (Refresher's). scetool's sources
carry the PS3's keys: they stay in `app/build/`, which git ignores, and in the app built from them,
never in this repository.

## Installation

As mentioned previously, the easiest and most recommended way of installing or configuring Patchwork is via
[Refresher](https://github.com/LittleBigRefresh/Refresher/releases/latest).

On a PS3 with custom firmware, the Patchwork app does it all on the console: install
`patchwork-app.pkg`, then select each game in it to patch its EBOOT (the game's own is kept in
`EBOOT.BIN.ORIG`, and can be restored from the app), and choose its server, lobby password and update
check on the same screen. A digital
game's licence is read from the console: a `.rap` in `/dev_hdd0/exdata`, or the `.rif` of the account
that bought it, with the console's IDPS from webMAN MOD.

The following instructions are intended for advanced users only.

Note that Refresher can still be used to install Patchwork with your own build. Just put your `patchwork.sprx` file next to the Refresher executable
and Refresher should say 'Found custom patchwork.sprx next to exe, uploading that instead` when (re)patching.

The game's EBOOT needs to be patched to allow it to load the SPRX.
[SPRXPatcher](https://github.com/NotNite/SPRXPatcher) is a tool that enables this quite well.

Once you've patched your EBOOT, all you need to do is put the SPRX file in the same place you specified when running SPRXPatcher.
Generally, this location should be `/dev_hdd0/plugins/patchwork.sprx` but you can put it elsewhere if desired.

The plugin reads a game's settings from `/dev_hdd0/plugins/patchwork/<TITLE ID>.toml`, such as
`BCUS98148.toml` (`src/patchwork.toml` shows every key), which the app writes. A game without one reads no
settings: it shows an error, and plays on its own server with Patchwork's fixes. The file must be readable by everyone: a game can't open one only its owner can read.

## Licence

Patchwork is licensed under the GPLv3 ([LICENSE.md](LICENSE.md)). The app in `app/`, and the TOML
parser it shares with the plugin (`src/toml/`), are licensed under the GPLv2 or any later version,
because the app is built with scetool, which is GPLv2 only: see [app/LICENSE.md](app/LICENSE.md).

## Credits

[jvyden](https://github.com/jvyden) For helping me get set up with the SDK, providing emotional support, and testing.

[jackcaver](https://github.com/jackcaver) For helping to test HEN, and for figuring out a race condition with SPRX loading.

[ennuo](https://github.com/ennuo) For knowing what libraries don't work in SPRXs.

[aldostools](https://github.com/aldostools) For making notifications relatively easy to display,
and for having a workable example of reading/writing process memory using various syscalls.

[WebMAN-MOD](https://github.com/aldostools/webMAN-MOD) For having a printf library with all the stuff that doesn't work cut out

Media Molecule, for making games worth patching.
