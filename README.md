# The Rendering Field Guide

A single, distilled resource that combines three sources:

- **Real-Time Rendering, 4th edition** (Akenine-Möller et al.) — the theory and vocabulary.
- **[LearnOpenGL](https://learnopengl.com/)** — the canonical OpenGL 3.3 recipes.
- **[sokol](https://github.com/floooh/sokol)** — the implementation: single-file C headers, plus `sokol-shdc`.

The output is a 24-page static HTML book with 16 compiled C examples. The site ships with a Dracula dark theme and its Alucard light counterpart. It is meant to be
*less* reading than the three sources separately, not a replacement for the depth in RTR.

The published guide is at **<https://nofxboy1234.github.io/gpu-field-guide/>**.

## Build

Requirements: Python 3, GCC, X11/GL development headers, and the Linux `sokol-shdc`
binary in `tools/` (already included).

```bash
python3 build.py              # compile all examples, then render site/
python3 build.py --no-compile # render only
python3 build.py --serve      # build, then serve http://localhost:8000
```

`build.py` is the document compiler. It:

1. Runs `tools/sokol-shdc` on every `examples/*/shader.glsl` to generate a C shader header.
2. Compiles and links every `examples/*/main.c` against `vendor/sokol/` and `common/`.
3. Renders `content/*.md` into `site/`, inlining example source into the chapters.

A C or shader compile failure aborts the build. There are 16 examples; all are expected
to build on Linux with `-lX11 -lGL -lXcursor -lXi -lm -ldl -lpthread`.

## Editor setup

The tree ships with project-local tooling, so Neovim's LSP, linter, and formatter work
without a `compile_commands.json`:

- `.clangd` gives clangd the same flags as `build.py` (C11, the `vendor/sokol/` and
  `common/` include paths, `-Wall -Wextra`) and enables a small clang-tidy set. Go to
  definition, hover, diagnostics, and code actions work in `examples/*/main.c` and
  `common/*.h`.
- `.clang-format` is the house style: 4-space indent, attached braces, left-aligned
  pointers, 140 columns, includes left in their meaningful order. `<leader>f` formats
  the current C buffer.
- `.clang-format-ignore` keeps `vendor/sokol/` and generated `shader.glsl.h` files
  untouched.
- `pyproject.toml` configures Ruff (format and lint) and Pyright for `build.py` and
  `scripts/*.py`, so the Python tooling has a project root and consistent rules.

The `.glsl` files are sokol-shdc multi-stage shaders (`@vs`/`@fs` blocks), which
`glsl_analyzer` cannot parse, so they are deliberately not wired to an LSP.

If you change `CFLAGS` in `build.py`, change the matching `CompileFlags` in `.clangd`
too; clangd cannot read the Python build script.

## Deploy to GitHub Pages

`.github/workflows/pages.yml` builds `site/` and deploys it to GitHub Pages on every push
to `main`. The workflow runs `build.py --no-compile`, so the Pages job needs Python only;
the example binaries are not part of the site.

One-time setup: open **Settings → Pages → Build and deployment**, and set **Source** to
**GitHub Actions**. After that, push to `main` or run **Deploy the guide** from the
Actions tab. All links in the site are relative, so it works from the project subpath.

The generated `site/` directory is committed too, so the guide can be served locally
without CI (`python3 build.py --serve`). `build.py` writes `site/.nojekyll` so Pages does
not run the output through Jekyll.

## Layout

```
content/           24 chapters, numbered 00-23 (Markdown + front matter)
examples/          16 standalone sokol programs: main.c + shader.glsl
common/            shared math, geometry, camera, and sokol helpers
vendor/sokol/      pinned sokol headers (commit 09558a1, 21 Nov 2026)
tools/sokol-shdc   shader compiler / code generator
build.py           compile examples + render the site
assets/            diagrams and figure plates (assets/lo/ holds credited LearnOpenGL images)
site/              generated HTML (open site/index.html)
docs/              outline, style guide, and sokol API notes used to write the book
```

## The examples

| # | Program | Ports |
|---|---|---|
| 01 | Hello Triangle | LearnOpenGL Hello Triangle |
| 02 | Uniforms and Transforms | Transformations |
| 03 | Textures | Textures |
| 04 | Camera | Camera |
| 05 | Basic Lighting | Basic Lighting |
| 06 | Lighting Maps | Materials / Lighting maps |
| 07 | Multiple Lights | Multiple Lights |
| 08 | Offscreen Framebuffers | Framebuffers |
| 09 | Skybox and IBL | Cubemaps |
| 10 | Instancing | Instancing |
| 11 | Shadow Mapping | Shadow Mapping |
| 12 | Normal Mapping | Normal Mapping |
| 13 | HDR and Bloom | HDR / Bloom |
| 14 | Deferred Shading | Deferred Shading |
| 15 | PBR | PBR Theory / Lighting |
| 16 | Blending | Blending |

Run any of them with `./build/<name>`; Esc quits.

## Notes on the sokol API

The headers are pinned to a 2026 commit. The API is not the one in most tutorials:
images, views, and samplers are separate; `sg_update_buffer`/`sg_append_buffer` are gone;
buffers are immutable unless created for writing. See `docs/sokol-api-notes.md` and the
header comments themselves.

## Licensing and provenance

- sokol headers and `sokol-shdc` are zlib-licensed, © Andre Weissflog; see the license
  block at the top of each header.
- LearnOpenGL text and code are by Joey de Vries, licensed CC BY-NC 4.0; this guide
  paraphrases and re-implements the techniques rather than copying the text.
- LearnOpenGL images are licensed CC BY 4.0. Reused figures are credited in the
  caption with the author, article, and license link; files live in `assets/lo/`.
- *Real-Time Rendering* is © CRC Press; this guide summarizes concepts and does not
  reproduce the book. Figures marked "after RTR" are original diagrams drawn for this
  guide, not scans or copies of the book's artwork.
- The prose, examples, and site generator in this repository are provided as-is for
  personal learning.
