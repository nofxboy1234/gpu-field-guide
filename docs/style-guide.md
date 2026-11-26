# House style for the field guide

## Who is reading
A programmer who knows C/C++ and basic graphics, has maybe made a triangle, and wants the *working model* fast. They are smart, impatient, and allergic to filler.

## Voice
- Talk like one engineer explaining to another. Second person ("you"), active voice, present tense.
- Short paragraphs: 2-4 sentences. One idea per paragraph.
- Short sentences. If a sentence has three commas, split it.
- Define a term the first time it appears, in one clause.
- Prefer concrete numbers ("8 MB of 4K RGBA8") over adjectives ("a lot of memory").
- No marketing words: powerful, robust, seamless, cutting-edge, dive deep, unleash, journey.
- No throat-clearing: never start with "In this chapter we will..." or "It is important to note that...".
- No em-dash pileups. Use a colon or a full stop.
- American spelling.

## Structure of every chapter
1. Front matter (already provided in the brief; keep the exact `title`, `part`, `order`).
2. `## The short version` — 2-4 sentences that answer "what is this and why do I care".
3. 3-6 sections with `##` headings. Headings are statements or questions, not nouns ("Depth is a test, not a buffer").
4. At least one `::: theory` block, one `::: practice` block, one `::: sokol` block (see below), placed where they help.
5. `## How the three sources fit` — explicit mapping: what Real-Time Rendering gives you (the model), what LearnOpenGL gives you (the concrete OpenGL recipe), what sokol gives you (the implementation/API), and what changed in sokol compared to GL.
6. `## If you remember one thing` — one or two sentences.

Word budget: 900-1400 words per chapter. Tables and code do not count toward the budget, but do not bloat them.

## Callout blocks
Use exactly this syntax (the build turns them into styled boxes):

```
::: theory Real-Time Rendering
The book frames X as ...
:::
```

Kinds: `theory` (Real-Time Rendering), `practice` (LearnOpenGL), `sokol` (sokol headers / API), `warn` (gotchas), `note` (side notes), `tryit` (exercise).

Keep each block to 1-3 sentences or a compact table.

## Markdown dialect
- `##`, `###` headings only (the page title comes from front matter).
- Paragraphs separated by a blank line.
- `**bold**`, `*italic*`, `` `inline code` ``.
- Fenced code with language: ```c, ```glsl, ```bash, ```text.
- Pipe tables.
- Lists with `-`; numbered lists only for sequences.
- Links: `[text](https://...)`.
- No raw HTML except `<kbd>` if truly needed.
- Figures: `{{figure:path|caption|credit}}`. Paths resolve under `assets/`; `.svg` files are inlined so they follow the theme. Any third-party image must carry a caption and a credit with the author, source link, and license link.
- No LaTeX. Write math in words, or in a `text` code block using ASCII/Unicode: `N·L`, `F0`, `roughness²`.
- Reference compiled examples by name only, e.g. "see example 11 (shadow mapping)"; the build owns the code. Never paste a 60-line example into prose.
- If you show a short API snippet, use the exact identifiers from `docs/sokol-api-notes.md`.

## Accuracy rules
- Real-Time Rendering claims: use the chapter text in `.cache/pdf/`. Do not invent page numbers. Cite chapter/section in prose ("Chapter 9 makes the point that...").
- LearnOpenGL claims: use `.cache/learnopengl/*.txt`. Do not claim it covers something it does not.
- sokol claims: ONLY from `docs/sokol-api-notes.md` and the headers in `vendor/sokol/`. The API changed in 2026; old tutorials are wrong. If unsure, say less.
- Do not invent benchmark numbers. Use ranges and label them as typical.

## Relating the three (the whole point)
Every major concept should be triangulated at least once:
- Theory: the general model, the math, why it works, the tradeoffs.
- Practice: the canonical OpenGL implementation from LearnOpenGL, including the exact trick it uses.
- Sokol: how the same idea is expressed through a pipeline object, bindings, views/samplers, a pass, or a generated shader header. Point out where sokol removes OpenGL global state.
