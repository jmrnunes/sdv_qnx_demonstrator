# Third-party files used by the UI programs

Small, permissively licensed files kept in the repository so that a clone builds without a network. Their notices are also in the
repository's `NOTICE`. They are not modified.

| File | What | Licence | Origin | SHA-256 |
|---|---|---|---|---|
| `stb_truetype.h` | TrueType font rasteriser, single header, version 1.28 | MIT or public domain (your choice, see the end of the file) | <https://github.com/nothings/stb> (`stb_truetype.h`, fetched 2026-11-18) | `428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f` |
| `Roboto-Regular.ttf` | Roboto font, regular weight | Apache-2.0, Copyright 2015 Google Inc. | Debian package `fonts-roboto-unhinted` 2:0~20170802-4 (`usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/`), package SHA-256 `048f1e05cfb1ad1e5cd1c283cd61f2276c6a36f75e85032ddfd65db252b4634e` | `797e35f7f5d6020a5c6ea13b42ecd668bcfb3bbc4baa0e74773527e5b6cb3174` |
| `Roboto-Medium.ttf` | Roboto font, medium weight | the same | the same | `7984aafeaf437899ce89b251d2875fc5048cb7d290152eac070239cca7ff726c` |
| `LICENSE-Apache-2.0.txt` | The Apache License 2.0 | | the standard text | |

The font data is turned into a C header at build time by `ui/build_ui.sh` (`tools/font_to_header.py`), so the programs carry the font inside
and need no font file on the target.
