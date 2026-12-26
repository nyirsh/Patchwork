# The Patchwork app's licence

The rest of this repository (the plugin) is licensed under the GPLv3: see [LICENSE.md](../LICENSE.md).
The app is not, because it is built with scetool, whose files are released under the GPLv2 only, and
the GPLv3 and the GPLv2 only can't be combined in one program.

- **The app's own code** (everything in this folder written for it, and the plugin's TOML parser,
  `src/toml/`, which it builds too) is licensed under the GNU General Public License, version 2, or
  (at your option) any later version: see [LICENSE-GPL-2.0.txt](LICENSE-GPL-2.0.txt). "Or any later
  version" keeps it usable in the GPLv3 plugin.
- **The app as built** (`patchwork-app.pkg`'s program) combines it with scetool, and so is
  distributed under the GPLv2 only. Its source is this repository at the release's tag, with the
  scetool sources it names: libscetool-go at the commit pinned in [CMakeLists.txt](CMakeLists.txt),
  changed as [cmake/patch-scetool.cmake](cmake/patch-scetool.cmake) says.

Built in, each under its own licence:

| What | Licence |
| --- | --- |
| [scetool](https://github.com/HugeSpaceship/libscetool-go) (naehrwert, Youness Alaoui, flatz and others) | GPLv2 only, as its files say: [LICENSE-GPL-2.0.txt](LICENSE-GPL-2.0.txt) |
| SPRXPatcher's loader (`src/hook.c`, NotNite) | MIT: [LICENSE-SPRXPatcher](LICENSE-SPRXPatcher) |
| [zlib](https://zlib.net) (Jean-loup Gailly and Mark Adler) | zlib: [LICENSE-zlib.txt](LICENSE-zlib.txt) |
| [PS3DK](https://github.com/FirebirdTA01/PS3DK)'s libraries | MIT: [LICENSE-PS3DK.txt](LICENSE-PS3DK.txt) |

The package also carries the plugin, `patchwork.sprx`: a separate program, under the GPLv3. The
licence texts are in the package too, in the app's `USRDIR/licenses`.
