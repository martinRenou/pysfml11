# Third-party licenses

The wheels published on PyPI bundle the libraries below. Their notices are included in the wheels, next to pysfml11's own license. They must be updated along with the version of SFML in `pyproject.toml`.

| Library | Version | License |
| --- | --- | --- |
| [SFML](https://www.sfml-dev.org) | 3.0.2 | [zlib](SFML.txt) |
| [FreeType](https://freetype.org) | 2.13.2 | [FreeType License](FreeType.txt), and [MIT](FreeType-BDF-PCF.txt) for the BDF and PCF drivers |
| [FLAC](https://xiph.org/flac) | 1.4.3 | [BSD](FLAC.txt) |
| [Ogg](https://xiph.org/ogg) | 1.3.5 | [BSD](Ogg.txt) |
| [Vorbis](https://xiph.org/vorbis) | 1.3.7 | [BSD](Vorbis.txt) |
| Khronos headers, through glad | | [MIT](Khronos.txt) |

Portions of this software are copyright © 2023 The FreeType Project (www.freetype.org). All rights reserved.

SFML also includes miniaudio, minimp3 and stb_image, which are in the public domain.

## Linux only

The Linux wheels also bundle these shared libraries, unmodified, from the packages of AlmaLinux 8. Their sources are available from [AlmaLinux](https://repo.almalinux.org/vault/).

| Library | Version | License |
| --- | --- | --- |
| libXcursor | 1.1.15 | [MIT](linux/libXcursor.txt) |
| libXfixes | 5.0.3 | [MIT](linux/libXfixes.txt) |
| libXi | 1.7.10 | [MIT](linux/libXi.txt) |
| libXrandr | 1.5.2 | [MIT](linux/libXrandr.txt) |
| libudev (systemd) | 239 | [LGPL 2.1 or later](linux/libudev.txt) |
| libmount, libblkid (util-linux) | 2.32.1 | [LGPL 2.1 or later](linux/libmount-libblkid.txt) |
| libuuid (util-linux) | 2.32.1 | [BSD](linux/libuuid.txt) |
| libselinux | 2.9 | [Public domain](linux/libselinux.txt) |
| PCRE2 | 10.32 | [BSD](linux/pcre2.txt) |

## Windows only

The Windows wheels also bundle `msvcp140.dll`, from the Microsoft Visual C++ Redistributable, under the [Microsoft Visual Studio license terms](https://visualstudio.microsoft.com/license-terms/).
