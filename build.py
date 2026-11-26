#!/usr/bin/env python3
"""Build the field guide: compile the C examples, then render the static site.

Usage:
    python3 build.py              # compile examples + render site/
    python3 build.py --no-compile # render only (uses last good build state)
    python3 build.py --serve      # build, then serve site/ on http://localhost:8000

The compiler step is part of "compiling the document": every C/GLSL example in
content/ is built against the pinned sokol headers and sokol-shdc before the site
is written. A compile failure aborts the build.
"""

import html
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent
CONTENT = ROOT / "content"
SITE = ROOT / "site"
BUILD = ROOT / "build"
EXAMPLES = ROOT / "examples"
ASSETS = ROOT / "assets"
VENDOR = ROOT / "vendor" / "sokol"
SHDC = ROOT / "tools" / "sokol-shdc"

CC = os.environ.get("CC", "gcc")
# Keep these flags in sync with CompileFlags in .clangd (clangd does not read
# this script, and there is no compile_commands.json).
CFLAGS = [
    "-std=c11",
    "-D_POSIX_C_SOURCE=200809L",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Wno-unused-parameter",
    f"-I{VENDOR}",
    f"-I{ROOT / 'common'}",
]
LIBS = ["-lX11", "-lGL", "-lXcursor", "-lXi", "-lm", "-ldl", "-lpthread"]

PART_ORDER = ["Start", "Foundations", "Shading", "The Frame", "Performance", "Sokol"]

EXAMPLE_INFO = {
    "01_hello_triangle": ("Hello Triangle", "Window, vertex buffer, shader, pipeline, one draw."),
    "02_uniforms": ("Uniforms and Transforms", "A rotating cube; MVP matrices in a uniform block."),
    "03_textures": ("Textures", "Image + view + sampler, UVs, checkerboard filtering."),
    "04_camera": ("Camera", "Free-fly camera, perspective, depth, a small scene."),
    "05_lighting": ("Basic Lighting", "Blinn-Phong per fragment, light cube, attenuation."),
    "06_lighting_maps": ("Lighting Maps", "Diffuse and specular maps, two texture bindings."),
    "07_multiple_lights": ("Multiple Lights", "Four point lights and a directional fill in arrays."),
    "08_framebuffers": ("Offscreen Framebuffers", "Render to a texture, then post-process it."),
    "09_skybox": ("Skybox and IBL", "Procedural cubemap, skybox pass, reflection vector."),
    "10_instancing": ("Instancing", "2,048 cubes with per-instance attributes in one draw."),
    "11_shadows": ("Shadow Mapping", "Depth from the light, PCF, comparison sampler."),
    "12_normal_mapping": ("Normal Mapping", "Tangent space, TBN, procedural normal map."),
    "13_hdr_bloom": ("HDR and Bloom", "RGBA16F targets, bright pass, separable blur, ACES."),
    "14_deferred": ("Deferred Shading", "Three G-buffer targets and a fullscreen lighting pass."),
    "15_pbr": ("Physically Based Rendering", "Cook-Torrance GGX, metals vs dielectrics."),
    "16_blending": ("Blending and Transparency", "Sorted alpha blend, alpha-tested cutouts."),
}

KEYWORDS = set(
    """
auto break case char const continue default do double else enum extern float for goto if
inline int long register restrict return short signed sizeof static struct switch typedef
union unsigned void volatile while bool true false
vec2 vec3 vec4 ivec2 ivec3 ivec4 mat2 mat3 mat4 sampler2D samplerCube sampler2DShadow
uniform in out inout layout location binding std140 flat smooth discard gl_Position
gl_VertexIndex gl_FragCoord precision highp mediump lowp texture textureCube
#define #include
""".split()
)

TYPE_WORDS = set(
    """
m4 v3 v4 rg_mesh rg_texture sg_buffer sg_image sg_view sg_sampler sg_shader sg_pipeline
sg_bindings sg_range sg_pass sg_desc sapp_desc sapp_event uint32_t uint16_t uint8_t
size_t float int void bool char
""".split()
)


# ----------------------------------------------------------------------------- text


def esc(s: str) -> str:
    return html.escape(s, quote=False)


def inline(text: str) -> str:
    """Render inline markdown, stashing code spans so bold/links can span them."""
    codes = []

    def stash(m):
        codes.append(m.group(1))
        return "\x00%d\x00" % (len(codes) - 1)

    s = re.sub(r"`([^`]+)`", stash, text)
    s = esc(s)
    s = re.sub(r"!\[([^\]]*)\]\(([^)\s]+)\)", r'<img src="\2" alt="\1" loading="lazy">', s)
    s = re.sub(r"\[([^\]]+)\]\((https?://[^)\s]+)\)", r'<a href="\2" target="_blank" rel="noopener">\1</a>', s)
    s = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", r'<a href="\2">\1</a>', s)
    s = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", s)
    s = re.sub(r"(?<![\w*])\*([^*\n]+)\*(?![\w*])", r"<em>\1</em>", s)

    def restore(m):
        return "<code>" + esc(codes[int(m.group(1))]) + "</code>"

    s = re.sub(r"\x00(\d+)\x00", restore, s)
    return s


def slugify(s: str) -> str:
    s = re.sub(r"[`*_]", "", s)
    s = re.sub(r"[^a-zA-Z0-9]+", "-", s).strip("-").lower()
    return s or "section"


def highlight(code: str, lang: str) -> str:
    """Small, dependency-free syntax highlighter for C/GLSL/bash/text."""
    if lang not in ("c", "glsl", "bash", "sh"):
        return esc(code)
    out = []
    i, n = 0, len(code)
    line_start = True
    while i < n:
        c = code[i]
        if c == "/" and i + 1 < n and code[i + 1] == "/":
            j = code.find("\n", i)
            if j < 0:
                j = n
            out.append('<span class="tok-com">' + esc(code[i:j]) + "</span>")
            i = j
            continue
        if c == "/" and i + 1 < n and code[i + 1] == "*":
            j = code.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append('<span class="tok-com">' + esc(code[i:j]) + "</span>")
            i = j
            continue
        if c == '"' or c == "'":
            q = c
            j = i + 1
            while j < n:
                if code[j] == "\\":
                    j += 2
                    continue
                if code[j] == q:
                    j += 1
                    break
                j += 1
            out.append('<span class="tok-str">' + esc(code[i:j]) + "</span>")
            i = j
            continue
        if line_start and c == "#":
            j = code.find("\n", i)
            if j < 0:
                j = n
            out.append('<span class="tok-pre">' + esc(code[i:j]) + "</span>")
            i = j
            line_start = False
            continue
        if c.isalpha() or c == "_":
            j = i + 1
            while j < n and (code[j].isalnum() or code[j] == "_"):
                j += 1
            word = code[i:j]
            if word in KEYWORDS:
                out.append('<span class="tok-kw">' + esc(word) + "</span>")
            elif word in TYPE_WORDS:
                out.append('<span class="tok-typ">' + esc(word) + "</span>")
            else:
                out.append(esc(word))
            i = j
            line_start = False
            continue
        if c.isdigit():
            j = i + 1
            while j < n and (code[j].isalnum() or code[j] in ".xX_"):
                j += 1
            out.append('<span class="tok-num">' + esc(code[i:j]) + "</span>")
            i = j
            line_start = False
            continue
        if c == "\n":
            line_start = True
        elif not c.isspace():
            line_start = False
        out.append(esc(c))
        i += 1
    return "".join(out)


# ------------------------------------------------------------------------ markdown


def parse_front_matter(text: str):
    meta = {}
    body = text
    if text.startswith("---\n"):
        end = text.find("\n---", 4)
        if end >= 0:
            block = text[4:end]
            body = text[end + 4 :].lstrip("\n")
            for line in block.splitlines():
                if ":" in line:
                    k, v = line.split(":", 1)
                    meta[k.strip()] = v.strip()
    return meta, body


def render_table(lines):
    rows = []
    for line in lines:
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        rows.append(cells)
    if len(rows) < 2:
        return "<p>" + inline(" ".join(lines)) + "</p>"
    header = rows[0]
    body = rows[2:] if re.match(r"^:?-{2,}", rows[1][0] or "") else rows[1:]
    out = ['<div class="table-wrap"><table><thead><tr>']
    for c in header:
        out.append("<th>" + inline(c) + "</th>")
    out.append("</tr></thead><tbody>")
    for r in body:
        out.append("<tr>")
        for c in r:
            out.append("<td>" + inline(c) + "</td>")
        out.append("</tr>")
    out.append("</tbody></table></div>")
    return "".join(out)


def render_blocks(lines, page_ctx):
    out = []
    i = 0
    n = len(lines)
    headings = []

    def flush_paragraph(buf):
        if buf:
            out.append("<p>" + inline(" ".join(buf)) + "</p>")
            buf.clear()

    para = []
    while i < n:
        line = lines[i]
        stripped = line.strip()

        if stripped.startswith("```"):
            flush_paragraph(para)
            lang = stripped[3:].strip() or "text"
            i += 1
            code = []
            while i < n and not lines[i].strip().startswith("```"):
                code.append(lines[i])
                i += 1
            i += 1
            out.append(
                f'<div class="code-block"><div class="code-lang">{esc(lang)}</div>'
                f'<pre class="code"><code>{highlight(chr(10).join(code), lang)}</code></pre></div>'
            )
            continue

        if stripped.startswith(":::"):
            flush_paragraph(para)
            head = stripped[3:].strip()
            bits = head.split(" ", 1)
            kind = bits[0].lower() if bits else "note"
            title = bits[1] if len(bits) > 1 else ""
            i += 1
            body = []
            while i < n and lines[i].strip() != ":::":
                body.append(lines[i])
                i += 1
            i += 1
            inner = render_blocks(body, page_ctx)
            out.append(
                f'<aside class="callout callout-{esc(kind)}">'
                f'<div class="callout-label">{esc(kind.upper())}'
                + (f"<span>{inline(title)}</span>" if title else "")
                + f'</div><div class="callout-body">{inner}</div></aside>'
            )
            continue

        m = re.match(r"^(#{2,4})\s+(.*)$", stripped)
        if m:
            flush_paragraph(para)
            level = len(m.group(1))
            text = m.group(2).strip()
            hid = slugify(text)
            base = hid
            k = 2
            while hid in page_ctx["ids"]:
                hid = f"{base}-{k}"
                k += 1
            page_ctx["ids"].add(hid)
            if level == 2:
                headings.append((text, hid))
            out.append(
                f'<h{level} id="{hid}">{inline(text)}<a class="anchor" href="#{hid}" aria-hidden="true">#</a></h{level}>'
            )
            i += 1
            continue

        if stripped.startswith("|"):
            flush_paragraph(para)
            tlines = []
            while i < n and lines[i].strip().startswith("|"):
                tlines.append(lines[i])
                i += 1
            out.append(render_table(tlines))
            continue

        if stripped.startswith("- "):
            flush_paragraph(para)
            items = []
            while i < n and re.match(r"^\s*-\s+", lines[i]):
                items.append(re.sub(r"^\s*-\s+", "", lines[i]).strip())
                i += 1
            out.append("<ul>" + "".join("<li>" + inline(x) + "</li>" for x in items) + "</ul>")
            continue

        if re.match(r"^\d+\.\s+", stripped):
            flush_paragraph(para)
            items = []
            while i < n and re.match(r"^\d+\.\s+", lines[i].strip()):
                items.append(re.sub(r"^\d+\.\s+", "", lines[i].strip()))
                i += 1
            out.append("<ol>" + "".join("<li>" + inline(x) + "</li>" for x in items) + "</ol>")
            continue

        if stripped.startswith(">"):
            flush_paragraph(para)
            quote = []
            while i < n and lines[i].strip().startswith(">"):
                quote.append(lines[i].strip()[1:].strip())
                i += 1
            out.append("<blockquote>" + inline(" ".join(quote)) + "</blockquote>")
            continue

        if stripped == "{{diagram}}":
            flush_paragraph(para)
            svg = (ASSETS / "pipeline.svg").read_text()
            svg = re.sub(r"<\?xml[^>]*\?>", "", svg).strip()
            out.append('<figure class="diagram">' + svg + "</figure>")
            i += 1
            continue

        if stripped.startswith("{{figure:"):
            flush_paragraph(para)
            inner = stripped[len("{{figure:") :]
            if inner.endswith("}}"):
                inner = inner[:-2]
            parts = inner.split("|")
            path = parts[0].strip()
            caption = parts[1].strip() if len(parts) > 1 else ""
            credit = parts[2].strip() if len(parts) > 2 else ""
            out.append(render_figure(path, caption, credit))
            i += 1
            continue

        m = re.match(r"^\{\{example:([a-zA-Z0-9_]+)\}\}$", stripped)
        if m:
            flush_paragraph(para)
            out.append(render_example(m.group(1)))
            i += 1
            continue

        if stripped in ("---", "***"):
            flush_paragraph(para)
            out.append("<hr>")
            i += 1
            continue

        if stripped == "":
            flush_paragraph(para)
            i += 1
            continue

        para.append(stripped)
        i += 1

    flush_paragraph(para)
    page_ctx["headings"].extend(headings)
    return "\n".join(out)


def render_example(name: str) -> str:
    d = EXAMPLES / name
    if not d.is_dir():
        return f'<p class="build-error">Missing example {esc(name)}</p>'
    title, blurb = EXAMPLE_INFO.get(name, (name, ""))
    files = []
    for fn, lang in (("main.c", "c"), ("shader.glsl", "glsl")):
        p = d / fn
        if p.exists():
            files.append((fn, lang, p.read_text()))
    if not files:
        return f'<p class="build-error">No sources in {esc(name)}</p>'
    tabs = "".join(
        f'<button class="tab{" is-active" if k == 0 else ""}" data-tab="ex-{esc(name)}-{k}">{esc(fn)}</button>'
        for k, (fn, _, _) in enumerate(files)
    )
    panes = "".join(
        f'<pre class="code example-code" id="ex-{esc(name)}-{k}" data-lang="{lang}"'
        f"{' hidden' if k else ''}><code>{highlight(code, lang)}</code></pre>"
        for k, (fn, lang, code) in enumerate(files)
    )
    num = name.split("_", 1)[0]
    return (
        f'<details class="example" id="example-{esc(name)}">'
        f'<summary><span class="example-num">{esc(num)}</span>'
        f'<span class="example-title">{esc(title)}</span>'
        f'<span class="example-blurb">{esc(blurb)}</span>'
        f'<span class="example-built">compiled</span></summary>'
        f'<div class="tabs">{tabs}</div>{panes}'
        f'<p class="example-foot">Files: '
        f'<a href="examples/{esc(name)}/main.c">main.c</a> &middot; '
        f'<a href="examples/{esc(name)}/shader.glsl">shader.glsl</a> &middot; '
        f"built by <code>python3 build.py</code>.</p></details>"
    )


def render_figure(path: str, caption: str, credit: str) -> str:
    """Render a plate: raster images become <img>, SVGs are inlined so they theme."""
    if not path:
        return '<p class="build-error">Figure directive without a path</p>'
    alt = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", caption)
    alt = re.sub(r"[`*_]", "", alt)
    cred = f'<span class="fig-credit">{inline(credit)}</span>' if credit else ""
    cap = (
        f'<figcaption><span class="fig-caption">{inline(caption)}</span>{cred}</figcaption>'
        if caption or credit
        else ""
    )
    if path.endswith(".svg"):
        svg_file = ASSETS / path
        if not svg_file.exists():
            return f'<p class="build-error">Missing figure {esc(path)}</p>'
        svg = svg_file.read_text()
        svg = re.sub(r"<\?xml[^>]*\?>", "", svg).strip()
        return f'<figure class="diagram plate">{svg}{cap}</figure>'
    if not (ASSETS / path).exists():
        return f'<p class="build-error">Missing figure {esc(path)}</p>'
    return (
        f'<figure class="plate"><div class="plate-frame">'
        f'<img src="assets/{esc(path)}" alt="{esc(alt)}" loading="lazy" decoding="async">'
        f"</div>{cap}</figure>"
    )


# -------------------------------------------------------------------------- pages


CSS = r"""
:root {
  /* Alucard: the light counterpart to Dracula */
  --bg: #fffbeb;
  --bg-soft: #f1e9d2;
  --panel: #fffdf5;
  --ink: #1f1f1f;
  --ink-soft: #3a3730;
  --muted: #6c664b;
  --line: #ded3b6;
  --accent: #a3144d;
  --accent-2: #14710a;
  --btn-bg: #644ac9;
  --btn-ink: #fffbeb;
  --code-bg: #f2ead6;
  --code-ink: #1f1f1f;
  --shadow: 0 1px 2px rgba(31, 31, 31, .05), 0 8px 30px rgba(31, 31, 31, .07);
  --callout-theory: #644ac9;
  --callout-practice: #14710a;
  --callout-sokol: #a34d14;
  --callout-warn: #cb3a2a;
  --callout-tryit: #036a96;
  --tok-com: #6c664b;
  --tok-str: #846e15;
  --tok-kw: #a3144d;
  --tok-typ: #036a96;
  --tok-num: #644ac9;
  --tok-pre: #a34d14;
  --d-ink: #1f1f1f;
  --d-muted: #6c664b;
  --d-line: #ded3b6;
  --d-cpu: #f1e9d2;
  --d-gpu: #e7f2ee;
  --d-display: #f7e6ee;
  --serif: "Iowan Old Style", "Palatino Linotype", Palatino, Georgia, serif;
  --sans: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
  --mono: ui-monospace, SFMono-Regular, "SF Mono", Menlo, Consolas, monospace;
}
[data-theme="dark"] {
  /* Dracula */
  --bg: #282a36;
  --bg-soft: #21222c;
  --panel: #2b2d3a;
  --ink: #f8f8f2;
  --ink-soft: #d9d9d2;
  --muted: #8f9bd1;
  --line: #44475a;
  --accent: #ff79c6;
  --accent-2: #50fa7b;
  --btn-bg: #bd93f9;
  --btn-ink: #21222c;
  --code-bg: #21222c;
  --code-ink: #f8f8f2;
  --shadow: none;
  --callout-theory: #bd93f9;
  --callout-practice: #50fa7b;
  --callout-sokol: #ffb86c;
  --callout-warn: #ff5555;
  --callout-tryit: #8be9fd;
  --tok-com: #6272a4;
  --tok-str: #f1fa8c;
  --tok-kw: #ff79c6;
  --tok-typ: #8be9fd;
  --tok-num: #bd93f9;
  --tok-pre: #ffb86c;
  --d-ink: #f8f8f2;
  --d-muted: #8f9bd1;
  --d-line: #44475a;
  --d-cpu: #44475a;
  --d-gpu: #343746;
  --d-display: #3d3247;
}
* { box-sizing: border-box; }
::selection { background: var(--accent); color: var(--bg); }
.diagram { margin: 26px 0; padding: 14px 14px 8px; background: var(--panel);
  border: 1px solid var(--line); border-radius: 10px; }
.diagram svg { display: block; width: 100%; height: auto; }
.diagram text { font-family: var(--sans); fill: var(--d-ink); }
.diagram .muted { fill: var(--ink-soft); }
.diagram .strong { font-weight: 700; }
.diagram .box { stroke: var(--d-line); }
.diagram .cpu { fill: var(--d-cpu); }
.diagram .gpu { fill: var(--d-gpu); }
.diagram .display { fill: var(--d-display); }
.diagram .arrow-line { stroke: var(--d-muted); stroke-width: 1.6; }
.diagram .arrowhead { fill: var(--d-muted); }
.plate { margin: 28px 0; }
.plate-frame { padding: 10px; background: #fbfaf4; border: 1px solid var(--line);
  border-radius: 10px; }
[data-theme="dark"] .plate-frame { background: #ece9df; }
.article .plate img { display: block; width: 100%; height: auto; margin: 0; border: 0;
  border-radius: 4px; background: #fff; }
.plate figcaption, .diagram figcaption { margin: 10px 2px 0; display: flex; flex-wrap: wrap;
  gap: 4px 10px; color: var(--muted); font-size: 12.5px; line-height: 1.5; }
.plate .fig-caption { color: var(--ink-soft); }
.plate .fig-credit { font-size: 11.5px; }
.plate .fig-credit a { color: var(--muted); text-decoration: underline; }
figure.diagram.plate { padding: 14px 14px 12px; }
html { scroll-behavior: smooth; }
body {
  margin: 0; background: var(--bg); color: var(--ink);
  font-family: var(--sans); font-size: 17px; line-height: 1.65;
  -webkit-font-smoothing: antialiased;
}
a { color: var(--accent); text-decoration: none; }
a:hover { text-decoration: underline; }
.layout { display: flex; min-height: 100vh; }
.sidebar {
  width: 292px; flex: 0 0 292px; background: var(--bg-soft);
  border-right: 1px solid var(--line); padding: 26px 18px 60px;
  position: sticky; top: 0; height: 100vh; overflow-y: auto;
}
.brand { display: block; margin: 0 8px 22px; color: var(--ink); }
.brand b { font-family: var(--serif); font-size: 21px; letter-spacing: -.2px; display: block; }
.brand span { color: var(--muted); font-size: 12.5px; letter-spacing: .02em; }
.nav-part { margin: 22px 8px 6px; font-size: 11px; letter-spacing: .12em;
  text-transform: uppercase; color: var(--muted); font-weight: 700; }
.nav a { display: flex; gap: 10px; align-items: baseline; padding: 6px 9px;
  border-radius: 6px; color: var(--ink-soft); font-size: 14.5px; line-height: 1.35; }
.nav a:hover { background: var(--panel); text-decoration: none; color: var(--ink); }
.nav a.active { background: var(--panel); color: var(--ink); box-shadow: inset 3px 0 0 var(--accent); }
.nav .num { color: var(--muted); font-family: var(--mono); font-size: 11px; min-width: 20px; }
.main { flex: 1; min-width: 0; display: flex; justify-content: center; }
.shell { width: 100%; max-width: 1180px; padding: 0 44px 90px; display: flex; gap: 48px; }
.article { max-width: 760px; flex: 1; min-width: 0; padding-top: 44px; }
.topbar { display: flex; align-items: center; justify-content: space-between; gap: 12px;
  margin-bottom: 34px; }
.topbar .crumb { color: var(--muted); font-size: 12.5px; letter-spacing: .08em; text-transform: uppercase; }
.tools { display: flex; gap: 8px; }
button, .btn { font: inherit; cursor: pointer; }
.tool-btn { background: var(--panel); border: 1px solid var(--line); color: var(--ink-soft);
  border-radius: 8px; padding: 7px 11px; font-size: 13px; }
.tool-btn:hover { border-color: var(--accent); color: var(--ink); }
h1 { font-family: var(--serif); font-size: clamp(34px, 4.4vw, 46px); line-height: 1.08;
  letter-spacing: -.8px; margin: 8px 0 16px; font-weight: 700; }
.article img { max-width: 100%; height: auto; display: block; margin: 26px 0; border-radius: 10px; border: 1px solid var(--line); background: var(--panel); }
h2 { font-family: var(--serif); font-size: 28px; line-height: 1.2; letter-spacing: -.3px;
  margin: 46px 0 14px; padding-top: 8px; }
h3 { font-size: 18px; margin: 30px 0 8px; letter-spacing: -.1px; }
p { margin: 0 0 17px; }
.lede { font-family: var(--serif); font-size: 20.5px; line-height: 1.5; color: var(--ink-soft);
  margin: 0 0 18px; }
.meta { color: var(--muted); font-size: 12.5px; border-top: 1px solid var(--line);
  border-bottom: 1px solid var(--line); padding: 10px 0; margin: 0 0 30px;
  display: flex; gap: 18px; flex-wrap: wrap; }
.meta b { color: var(--ink-soft); font-weight: 600; }
.anchor { opacity: 0; margin-left: 8px; color: var(--muted); font-size: .7em; }
h2:hover .anchor, h3:hover .anchor { opacity: 1; }
ul, ol { margin: 0 0 18px; padding-left: 24px; }
li { margin: 5px 0; }
blockquote { margin: 22px 0; padding: 2px 20px; border-left: 3px solid var(--line);
  color: var(--ink-soft); font-family: var(--serif); font-size: 18px; }
hr { border: 0; border-top: 1px solid var(--line); margin: 34px 0; }
.table-wrap { overflow-x: auto; margin: 22px 0; border: 1px solid var(--line); border-radius: 10px; }
table { border-collapse: collapse; width: 100%; font-size: 14.5px; background: var(--panel); }
th { text-align: left; font-size: 11px; letter-spacing: .07em; text-transform: uppercase;
  color: var(--muted); padding: 10px 13px; border-bottom: 1px solid var(--line); white-space: nowrap; }
td { padding: 9px 13px; border-bottom: 1px solid var(--line); vertical-align: top; }
tr:last-child td { border-bottom: 0; }
td code, p code, li code, th code { background: var(--bg-soft); border: 1px solid var(--line);
  padding: 1px 5px; border-radius: 5px; font-family: var(--mono); font-size: .84em; }
.code-block { margin: 22px 0; border-radius: 10px; overflow: hidden; background: var(--code-bg);
  border: 1px solid var(--line); box-shadow: var(--shadow); position: relative; }
.code-lang { position: absolute; right: 10px; top: 8px; font-family: var(--mono);
  font-size: 10.5px; color: var(--tok-com); text-transform: uppercase; letter-spacing: .08em; }
pre.code { margin: 0; padding: 18px 18px 16px; overflow-x: auto; color: var(--code-ink);
  font-family: var(--mono); font-size: 13px; line-height: 1.55; tab-size: 4; }
pre.code code { font-family: inherit; }
.tok-com { color: var(--tok-com); font-style: italic; }
.tok-str { color: var(--tok-str); }
.tok-kw { color: var(--tok-kw); }
.tok-typ { color: var(--tok-typ); }
.tok-num { color: var(--tok-num); }
.tok-pre { color: var(--tok-pre); }
.callout { margin: 26px 0; border: 1px solid var(--line); border-left: 4px solid var(--muted);
  border-radius: 8px; background: var(--panel); padding: 15px 18px 14px; }
.callout-label { font-size: 10.5px; letter-spacing: .11em; font-weight: 800; color: var(--muted);
  margin-bottom: 7px; display: flex; gap: 9px; align-items: baseline; flex-wrap: wrap; }
.callout-label span { letter-spacing: 0; text-transform: none; font-weight: 600; color: var(--ink-soft); font-size: 12.5px; }
.callout-body p:last-child { margin-bottom: 2px; }
.callout-body p { font-size: 15.5px; }
.callout-theory { border-left-color: var(--callout-theory); }
.callout-theory .callout-label { color: var(--callout-theory); }
.callout-practice { border-left-color: var(--callout-practice); }
.callout-practice .callout-label { color: var(--callout-practice); }
.callout-sokol { border-left-color: var(--callout-sokol); }
.callout-sokol .callout-label { color: var(--callout-sokol); }
.callout-warn { border-left-color: var(--callout-warn);
  background: color-mix(in srgb, var(--callout-warn) 7%, var(--panel)); }
.callout-warn .callout-label { color: var(--callout-warn); }
.callout-tryit { border-left-color: var(--callout-tryit); }
.callout-tryit .callout-label { color: var(--callout-tryit); }
.toc { width: 210px; flex: 0 0 210px; padding-top: 52px; font-size: 13px; }
.toc-title { font-size: 10.5px; letter-spacing: .11em; text-transform: uppercase; color: var(--muted);
  font-weight: 700; margin-bottom: 10px; }
.toc a { display: block; color: var(--muted); padding: 3px 0 3px 10px; border-left: 2px solid var(--line); line-height: 1.4; }
.toc a:hover, .toc a.active { color: var(--ink); border-left-color: var(--accent); text-decoration: none; }
.prevnext { display: flex; justify-content: space-between; gap: 18px; margin-top: 58px;
  border-top: 1px solid var(--line); padding-top: 22px; }
.prevnext a { display: block; max-width: 46%; color: var(--ink); }
.prevnext span { display: block; color: var(--muted); font-size: 11px; letter-spacing: .08em; text-transform: uppercase; margin-bottom: 4px; }
.prevnext .next { text-align: right; margin-left: auto; }
.footer { color: var(--muted); font-size: 12px; margin-top: 40px; }
.example { margin: 24px 0; border: 1px solid var(--line); border-radius: 10px; background: var(--panel); overflow: hidden; }
.example summary::after { content: "+"; color: var(--muted); font-size: 18px; margin-left: 4px; }
.example[open] summary::after { content: "\2212"; }
.example summary { display: flex; gap: 10px; align-items: baseline; padding: 13px 16px; cursor: pointer; list-style: none; flex-wrap: wrap; }
.example summary::-webkit-details-marker { display: none; }
.example-num { font-family: var(--mono); font-size: 11px; color: var(--bg); background: var(--accent-2);
  padding: 2px 6px; border-radius: 4px; }
.example-title { font-weight: 700; }
.example-blurb { color: var(--muted); font-size: 13px; flex: 1; min-width: 180px; }
.example-built { font-size: 10px; letter-spacing: .09em; text-transform: uppercase; color: var(--accent-2); border: 1px solid var(--accent-2); padding: 1px 6px; border-radius: 999px; }
.tabs { display: flex; gap: 0; border-top: 1px solid var(--line); border-bottom: 1px solid var(--line); background: var(--bg-soft); }
.tab { background: none; border: 0; padding: 8px 14px; font-family: var(--mono); font-size: 12px; color: var(--muted); }
.tab.is-active { color: var(--ink); background: var(--panel); box-shadow: inset 0 -2px 0 var(--accent); }
.example-code { border-radius: 0; max-height: 560px; overflow: auto; }
.example-foot { margin: 0; padding: 9px 15px; border-top: 1px solid var(--line); font-size: 12px; color: var(--muted); }
.hero { padding: 52px 0 30px; }
.hero .kicker { color: var(--accent); font-weight: 700; font-size: 12px; letter-spacing: .14em; text-transform: uppercase; }
.hero h1 { font-size: clamp(40px, 6vw, 62px); max-width: 820px; }
.hero p { font-size: 20px; color: var(--ink-soft); max-width: 680px; font-family: var(--serif); }
.hero-actions { display: flex; gap: 12px; flex-wrap: wrap; margin-top: 24px; }
.hero-actions .btn { background: var(--btn-bg); color: var(--btn-ink); padding: 10px 16px; border-radius: 8px; font-size: 14px; font-weight: 600; }
.hero-actions .btn.ghost { background: transparent; color: var(--ink); border: 1px solid var(--line); }
.cards { display: grid; grid-template-columns: repeat(auto-fill, minmax(240px, 1fr)); gap: 14px; margin: 34px 0; }
.card { border: 1px solid var(--line); background: var(--panel); border-radius: 10px; padding: 16px; color: var(--ink); display: block; }
.card:hover { border-color: var(--accent); text-decoration: none; transform: translateY(-1px); }
.card .part { color: var(--muted); font-size: 10.5px; letter-spacing: .1em; text-transform: uppercase; }
.card b { display: block; margin: 5px 0 4px; font-family: var(--serif); font-size: 19px; }
.card span { color: var(--muted); font-size: 12.5px; line-height: 1.4; display: block; }
.search-overlay { position: fixed; inset: 0; background: rgba(10,12,16,.55); display: none; z-index: 50; padding-top: 10vh; }
.search-overlay.open { display: block; }
.search-box { max-width: 640px; margin: 0 auto; background: var(--panel); border: 1px solid var(--line); border-radius: 12px; box-shadow: 0 30px 80px rgba(0,0,0,.3); overflow: hidden; }
.search-box input { width: 100%; border: 0; padding: 16px 18px; font: inherit; font-size: 17px; background: transparent; color: var(--ink); outline: none; border-bottom: 1px solid var(--line); }
.search-results { max-height: 55vh; overflow-y: auto; }
.search-results a { display: block; padding: 12px 18px; border-bottom: 1px solid var(--line); color: var(--ink); }
.search-results a:hover { background: var(--bg-soft); text-decoration: none; }
.search-results b { display: block; font-size: 14.5px; }
.search-results span { color: var(--muted); font-size: 12.5px; }
.search-empty { padding: 18px; color: var(--muted); font-size: 14px; }
.menu-btn { display: none; }
@media (max-width: 1080px) {
  .toc { display: none; }
  .shell { padding: 0 30px 80px; }
}
@media (max-width: 840px) {
  .sidebar { position: fixed; z-index: 40; transform: translateX(-100%); transition: transform .2s; box-shadow: var(--shadow); }
  body.nav-open .sidebar { transform: none; }
  .menu-btn { display: inline-block; }
  .shell { padding: 0 18px 70px; }
  .article { padding-top: 24px; }
  body { font-size: 16px; }
  h1 { font-size: 34px; }
  .prevnext { flex-direction: column; }
  .prevnext a { max-width: 100%; }
}
@media print {
  :root, [data-theme="dark"] {
    --bg: #ffffff; --bg-soft: #f4f4f4; --panel: #ffffff;
    --ink: #111111; --ink-soft: #222222; --muted: #555555; --line: #cccccc;
    --accent: #111111; --accent-2: #111111;
    --code-bg: #ffffff; --code-ink: #111111;
    --callout-theory: #333333; --callout-practice: #333333;
    --callout-sokol: #333333; --callout-warn: #333333; --callout-tryit: #333333;
    --d-ink: #111111; --d-muted: #444444; --d-line: #bbbbbb;
    --d-cpu: #f2f2f2; --d-gpu: #f2f2f2; --d-display: #f2f2f2;
  }
  .sidebar, .topbar, .toc, .prevnext, .search-overlay { display: none !important; }
  .shell { display: block; padding: 0; }
  .article { max-width: none; }
  body { font-size: 11pt; background: #fff; }
  a { color: #000; }
  .callout, table, pre, .plate, .diagram { break-inside: avoid; }
  .code-block, .code-block pre, .code-block code { background: #fff !important; color: #111 !important; }
  .tok-com { color: #6c664b !important; } .tok-str { color: #846e15 !important; }
  .tok-kw { color: #a3144d !important; } .tok-typ { color: #036a96 !important; }
  .tok-num { color: #644ac9 !important; } .tok-pre { color: #a34d14 !important; }
}
"""

JS = r"""
(function () {
  var root = document.documentElement;
  var saved = null;
  try { saved = localStorage.getItem('rfg-theme'); } catch (e) {}
  if (/[?&]theme=dark/.test(location.search)) saved = 'dark';
  if (/[?&]theme=light/.test(location.search)) saved = 'light';
  if (saved) root.setAttribute('data-theme', saved);
  var themeBtn = document.getElementById('theme-toggle');
  if (themeBtn) themeBtn.addEventListener('click', function () {
    var next = root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark';
    root.setAttribute('data-theme', next);
    try { localStorage.setItem('rfg-theme', next); } catch (e) {}
  });

  var menuBtn = document.getElementById('menu-toggle');
  if (menuBtn) menuBtn.addEventListener('click', function () {
    document.body.classList.toggle('nav-open');
  });

  document.querySelectorAll('.example').forEach(function (ex) {
    ex.querySelectorAll('.tab').forEach(function (tab) {
      tab.addEventListener('click', function () {
        ex.querySelectorAll('.tab').forEach(function (t) { t.classList.remove('is-active'); });
        ex.querySelectorAll('.example-code').forEach(function (p) { p.hidden = true; });
        tab.classList.add('is-active');
        var pane = document.getElementById(tab.dataset.tab);
        if (pane) pane.hidden = false;
      });
    });
  });

  var overlay = document.getElementById('search-overlay');
  var input = document.getElementById('search-input');
  var results = document.getElementById('search-results');
  var index = window.SEARCH_INDEX || [];

  function openSearch() {
    if (!overlay) return;
    overlay.classList.add('open');
    setTimeout(function () { input.focus(); }, 20);
  }
  function closeSearch() { if (overlay) overlay.classList.remove('open'); }

  document.querySelectorAll('[data-search]').forEach(function (b) {
    b.addEventListener('click', openSearch);
  });
  document.addEventListener('keydown', function (e) {
    if ((e.metaKey || e.ctrlKey) && e.key === 'k') { e.preventDefault(); openSearch(); }
    if (e.key === 'Escape') closeSearch();
  });
  if (overlay) overlay.addEventListener('click', function (e) {
    if (e.target === overlay) closeSearch();
  });

  function render(q) {
    q = q.trim().toLowerCase();
    if (!q) { results.innerHTML = '<div class="search-empty">Type to search titles, headings, and body text.</div>'; return; }
    var hits = [];
    index.forEach(function (page) {
      var hay = (page.t + ' ' + page.h.join(' ') + ' ' + page.x).toLowerCase();
      var pos = hay.indexOf(q);
      if (pos < 0) return;
      var score = page.t.toLowerCase().indexOf(q) === 0 ? 0 : (pos < 200 ? 1 : 2);
      hits.push({ page: page, score: score, pos: pos });
    });
    hits.sort(function (a, b) { return a.score - b.score; });
    if (!hits.length) { results.innerHTML = '<div class="search-empty">No matches.</div>'; return; }
    results.innerHTML = hits.slice(0, 12).map(function (h) {
      var raw = (h.page.t + ' ' + h.page.h.join(' ') + ' ' + h.page.x);
      var low = raw.toLowerCase();
      var at = low.indexOf(q);
      var start = Math.max(0, at - 60), end = Math.min(raw.length, at + q.length + 90);
      var snip = (start > 0 ? '&hellip;' : '') + raw.slice(start, end).replace(/[<>]/g, '') + (end < raw.length ? '&hellip;' : '');
      return '<a href="' + h.page.u + '"><b>' + h.page.t + '</b><span>' + h.page.p + ' &middot; ' + snip + '</span></a>';
    }).join('');
  }
  function pagePart(p) { return (p.h[0] || '').replace(/[<>]/g, ''); }
  if (input) {
    input.addEventListener('input', function () { render(input.value); });
    render('');
  }

  var headings = Array.prototype.slice.call(document.querySelectorAll('.article h2[id]'));
  var tocLinks = Array.prototype.slice.call(document.querySelectorAll('.toc a'));
  if (headings.length && tocLinks.length) {
    var obs = new IntersectionObserver(function (entries) {
      entries.forEach(function (en) {
        if (!en.isIntersecting) return;
        tocLinks.forEach(function (a) {
          a.classList.toggle('active', a.getAttribute('href') === '#' + en.target.id);
        });
      });
    }, { rootMargin: '-20% 0px -70% 0px' });
    headings.forEach(function (h) { obs.observe(h); });
  }
})();
"""

SEARCH_HTML = """
<div class="search-overlay" id="search-overlay">
  <div class="search-box">
    <input id="search-input" type="search" placeholder="Search the guide..." autocomplete="off" spellcheck="false">
    <div class="search-results" id="search-results"></div>
  </div>
</div>
"""


def page_shell(title, body, nav_html, *, active=None, toc_html="", part="", crumb="", prevnext="", hero=False):
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{esc(title)} &middot; The Rendering Field Guide</title>
<meta name="description" content="A distilled, buildable guide to real-time rendering: Real-Time Rendering theory, LearnOpenGL practice, and sokol implementations.">
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'%3E%3Crect width='64' height='64' rx='12' fill='%23282a36'/%3E%3Cpath d='M14 44 L32 14 L50 44 Z' fill='none' stroke='%23bd93f9' stroke-width='4'/%3E%3C/svg%3E">
<link rel="stylesheet" href="assets/style.css">
<script>try{{var t=localStorage.getItem('rfg-theme');if(t)document.documentElement.setAttribute('data-theme',t);}}catch(e){{}}</script>
</head>
<body>
<div class="layout">
<aside class="sidebar" id="sidebar">
  <a class="brand" href="index.html"><b>The Rendering<br>Field Guide</b><span>RTR &middot; LearnOpenGL &middot; sokol</span></a>
  {nav_html}
</aside>
<div class="main">
  <div class="shell">
    <article class="article">
      <div class="topbar">
        <div class="crumb">{esc(crumb)}</div>
        <div class="tools">
          <button class="tool-btn menu-btn" id="menu-toggle" aria-label="Menu">Menu</button>
          <button class="tool-btn" data-search aria-label="Search">Search <span style="opacity:.6">/</span></button>
          <button class="tool-btn" id="theme-toggle" aria-label="Toggle theme">Theme</button>
        </div>
      </div>
      {body}
      {prevnext}
      <div class="footer">Built from the pinned sokol headers, the LearnOpenGL text, and <i>Real-Time Rendering</i> 4th ed. Examples compiled by <code>build.py</code>.</div>
    </article>
    {('<nav class="toc"><div class="toc-title">On this page</div>' + toc_html + "</nav>") if toc_html else ""}
  </div>
</div>
</div>
{SEARCH_HTML}
<script src="assets/search.js"></script>
<script src="assets/app.js"></script>
</body>
</html>
"""


def build_nav(pages, current_slug):
    out = []
    by_part = {}
    for p in pages:
        by_part.setdefault(p["part"], []).append(p)
    for part in PART_ORDER:
        if part not in by_part:
            continue
        label = "Start" if part == "Start" else part
        out.append(f'<div class="nav-part">{esc(label)}</div><nav class="nav">')
        for p in by_part[part]:
            cls = "active" if p["slug"] == current_slug else ""
            href = p["url"]
            out.append(
                f'<a class="{cls}" href="{href}"><span class="num">{p["order"]:02d}</span>'
                f"<span>{esc(p['title'])}</span></a>"
            )
        out.append("</nav>")
    return "\n".join(out)


def render_pages(pages):
    search_index = []
    for idx, p in enumerate(pages):
        ctx = {"ids": set(), "headings": []}
        content_html = render_blocks(p["body"].splitlines(), ctx)
        p["headings"] = ctx["headings"]

        toc_html = "".join(f'<a href="#{hid}">{inline(text)}</a>' for text, hid in ctx["headings"])
        prevnext = ['<div class="prevnext">']
        if idx > 0:
            q = pages[idx - 1]
            prevnext.append(f'<a href="{q["url"]}"><span>Previous</span>{esc(q["title"])}</a>')
        if idx + 1 < len(pages):
            q = pages[idx + 1]
            prevnext.append(f'<a class="next" href="{q["url"]}"><span>Next</span>{esc(q["title"])}</a>')
        prevnext.append("</div>")
        prevnext_html = "".join(prevnext)

        if p["order"] == 0:
            hero = (
                '<header class="hero">'
                '<div class="kicker">One resource, three lenses</div>'
                "<h1>Real-time rendering, without the filler.</h1>"
                "<p>The theory from <i>Real-Time Rendering</i>, the concrete recipes from "
                "LearnOpenGL, and working sokol + C code. Every example in this guide is "
                "compiled when the site is built.</p>"
                '<div class="hero-actions"><a class="btn" href="' + pages[1]["url"] + '">Start reading</a>'
                '<a class="btn ghost" href="#the-map">See all 23 chapters</a></div>'
                "</header>"
            )
            body = hero + content_html
            # Strip the chapter title/meta on the landing page: the hero is the title.
            nav = build_nav(pages, p["slug"])
            html_out = page_shell(p["title"], body, nav, crumb="Start here", toc_html=toc_html, prevnext=prevnext_html)
            (SITE / "index.html").write_text(html_out)
        else:
            body = (
                f'<div class="meta"><span><b>Part</b> {esc(p["part"])}</span>'
                f"<span><b>Chapter</b> {p['order']:02d}</span>"
                f"<span><b>Sources</b> {esc(p['sources'])}</span></div>" + content_html
            )
            title_html = f"<h1>{inline(p['title'])}</h1>"
            lede = f'<p class="lede">{inline(p["summary"])}</p>'
            body = title_html + lede + body
            nav = build_nav(pages, p["slug"])
            html_out = page_shell(p["title"], body, nav, crumb=p["part"], toc_html=toc_html, prevnext=prevnext_html)
            (SITE / (p["slug"] + ".html")).write_text(html_out)

        plain = re.sub(r"<[^>]+>", " ", content_html)
        plain = re.sub(r"\s+", " ", html.unescape(plain)).strip()
        search_index.append(
            {
                "t": p["title"],
                "u": p["url"],
                "p": p["part"],
                "h": [h[0] for h in ctx["headings"]],
                "x": plain[:9000],
            }
        )
    (SITE / "assets" / "search.js").write_text(
        "window.SEARCH_INDEX=" + json.dumps(search_index, ensure_ascii=False) + ";"
    )


# ----------------------------------------------------------------------- compiler


def compile_examples(verbose=True):
    if not SHDC.exists():
        sys.exit(f"missing shader compiler: {SHDC}")
    BUILD.mkdir(exist_ok=True)
    for d in sorted(EXAMPLES.iterdir()):
        if not d.is_dir():
            continue
        shader = d / "shader.glsl"
        if shader.exists():
            cmd = [
                str(SHDC),
                "-i",
                str(shader),
                "-o",
                str(d / "shader.glsl.h"),
                "-l",
                "glsl430:hlsl5:metal_macos:wgsl",
                "-f",
                "sokol",
            ]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                sys.exit(f"shader compile failed for {d.name}:\n{r.stdout}\n{r.stderr}")
        if verbose:
            print(f"  cc {d.name}")
        cmd = [CC, *CFLAGS, f"-I{d}", str(d / "main.c"), "-o", str(BUILD / d.name), *LIBS]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit(f"C compile failed for {d.name}:\n{r.stdout}\n{r.stderr}")


# --------------------------------------------------------------------------- main


def load_pages():
    pages = []
    for path in sorted(CONTENT.glob("*.md")):
        meta, body = parse_front_matter(path.read_text())
        if "title" not in meta:
            sys.exit(f"missing front matter in {path}")
        order = int(meta.get("order", "99"))
        slug = path.stem
        pages.append(
            {
                "path": path,
                "slug": slug,
                "url": ("index.html" if order == 0 else slug + ".html"),
                "title": meta["title"],
                "part": meta.get("part", "Uncategorized"),
                "order": order,
                "summary": meta.get("summary", ""),
                "sources": meta.get("sources", ""),
                "body": body,
            }
        )
    pages.sort(key=lambda p: p["order"])
    return pages


def main():
    t0 = time.time()
    do_compile = "--no-compile" not in sys.argv
    if SITE.exists():
        shutil.rmtree(SITE)
    (SITE / "assets").mkdir(parents=True)
    (SITE / "assets" / "style.css").write_text(CSS)
    (SITE / "assets" / "app.js").write_text(JS)
    # GitHub Pages serves the site as-is; skip Jekyll processing.
    (SITE / ".nojekyll").touch()

    if do_compile:
        print("Compiling examples...")
        compile_examples()
        print(f"Compiled {len(list(BUILD.iterdir()))} binaries.")
    else:
        print("Skipping example compilation (--no-compile).")

    # Ship example sources alongside the site.
    for d in sorted(EXAMPLES.iterdir()):
        if not d.is_dir():
            continue
        dst = SITE / "examples" / d.name
        dst.mkdir(parents=True, exist_ok=True)
        for fn in ("main.c", "shader.glsl"):
            if (d / fn).exists():
                shutil.copy2(d / fn, dst / fn)

    if ASSETS.exists():
        for f in ASSETS.rglob("*"):
            if not f.is_file():
                continue
            rel = f.relative_to(ASSETS)
            dst = SITE / "assets" / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, dst)

    pages = load_pages()
    render_pages(pages)
    print(f"Wrote {len(pages)} pages to {SITE} in {time.time() - t0:.1f}s")

    if "--serve" in sys.argv:
        import http.server
        import functools

        os.chdir(SITE)
        handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(SITE))
        print("Serving http://localhost:8000 (Ctrl+C to stop)")
        http.server.ThreadingHTTPServer(("127.0.0.1", 8000), handler).serve_forever()


if __name__ == "__main__":
    main()
