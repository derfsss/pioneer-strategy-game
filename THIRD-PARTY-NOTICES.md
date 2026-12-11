# Third-party notices

Pioneer Strategy Game is distributed under the BSD 3-Clause License (see
`LICENSE`). The release packages also contain, or are linked with, the
following third-party software, each under its own licence.

## All systems

- **SDL 3** (Simple DirectMedia Layer): zlib License.
  <https://www.libsdl.org/> · <https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt>
  - Windows: shipped as `SDL3.dll`.
  - Linux: the system's `libSDL3.so.0` is used; it is not shipped.
  - AmigaOS 4: linked statically into the program.
- **DejaVu Sans** fonts, rendered into the font atlases in `assets/` (from
  tabletop-kit, `kit/assets/` in the source): Bitstream Vera licence, with
  the DejaVu changes in the public domain. See `assets/FONT-LICENSE.txt` and <https://dejavu-fonts.github.io/License.html>.

## Windows package only

The Windows package includes these runtime libraries from MSYS2 (UCRT64),
unmodified and dynamically linked:

| File | Project | Licence |
|---|---|---|
| `libgcc_s_seh-1.dll`, `libstdc++-6.dll` | GCC runtime libraries | GPL-3.0 with the GCC Runtime Library Exception |
| `libwinpthread-1.dll` | mingw-w64 winpthreads | MIT and BSD-style licences |
| `libiconv-2.dll` | GNU libiconv | LGPL-2.1-or-later |

The source code of these libraries is available from their projects
(<https://gcc.gnu.org/>, <https://www.mingw-w64.org/>,
<https://www.gnu.org/software/libiconv/>) and from MSYS2
(<https://packages.msys2.org/>). Because `libiconv-2.dll` is a separate,
dynamically linked library, it may be replaced with a compatible build.
