# Third-party notices

dux is © 2026 stykharev production, released under the MIT License (see `LICENSE`).
It includes or downloads the following third-party components.

| Component | Used for | License |
|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) © 2014-2025 Omar Cornut | GUI toolkit (downloaded at build time) | MIT |
| [GLFW](https://www.glfw.org) © 2002-2006 Marcus Geelnard, © 2006-2019 Camilla Löwy | Windows, input, OpenGL context (downloaded at build time) | zlib/libpng |
| [Inter](https://github.com/rsms/inter) © 2016-2023 The Inter Project Authors | UI font (subset, embedded) | SIL OFL 1.1 — `assets/fonts/OFL-Inter.txt` |
| [Montserrat](https://github.com/JulietaUla/Montserrat) © The Montserrat Project Authors | Logo font (ExtraBold instance, subset, embedded) | SIL OFL 1.1 — `assets/fonts/OFL-Montserrat.txt` |
| [Anonymous Pro](https://www.marksimonson.com/fonts/view/anonymous-pro) © 2009 Mark Simonson | Monospace font of the Phosphor theme (embedded, unmodified) | SIL OFL 1.1 — `assets/fonts/OFL-AnonymousPro.txt` |

The fonts are subsets of the original files, created with fontTools (`pyftsubset`). Under the
OFL they may be bundled with software; they must stay under the OFL and must not be sold on
their own.

At runtime the desktop app may also load fonts that are already installed on the computer
(Segoe UI / Microsoft YaHei on Windows, Arial Unicode on macOS, DejaVu / Noto CJK on Linux) so
that file names in other scripts render. Those fonts are not distributed with dux.
