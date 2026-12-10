# Layout and text

Flexbox comes from a vendored pure-C Yoga. Text comes from `native/text`, which shapes, measures and breaks paragraphs and rasterizes glyphs with stb_truetype into an 8-bit atlas the renderer owns. The two only meet in the caller's measure function.

## Layout

The layout engine is Yoga itself, used through its own API (`native/vendor/yoga/Yoga.h`). `native/layout/layout.ts` exports `layoutSources` and `layoutIncludeDirs` for builds.

`YGNodeNew()` already has React Native's defaults: column direction, `flexShrink: 0`, `alignContent: flex-start`, results rounded to whole pixels.

A text view sets a measure function and marks the node as text, so Yoga rounds its box up instead of to nearest and a measured line never loses its last pixel:

```c
static YGSize measure_text(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
  const View* view = YGNodeGetContext(node);
  TextSize size = text_measure(view->runs, view->runCount, widthMode == YGMeasureModeUndefined ? NAN : width, view->numberOfLines);
  return (YGSize){size.width, size.height};
}

YGNodeSetMeasureFunc(node, measure_text);
YGNodeSetNodeType(node, YGNodeTypeText);
```

Call `YGNodeMarkDirty(node)` when the text or its style changes. Yoga caches measurements of clean nodes.

### Vendored Yoga

| | |
| --- | --- |
| Source | `facebook/yoga` commit `15231c330427ea876bf1174794dc8bcbdeb553f7` (2017-11-21), the last commit before `yoga/*.c` became C++. It is tag `1.7.0` plus two commits (logging through `YGLog`, removal of the unused `YGSetMemoryFuncs`). |
| License | BSD 3-clause with Facebook's additional patent grant (`LICENSE`, `PATENTS`). Yoga only became MIT in February 2018, after the C++ conversion, so this copy is not MIT. |
| Files | `Yoga.c`, `Yoga.h`, `Yoga-internal.h`, `YGEnums.c`, `YGEnums.h`, `YGMacros.h`, `YGNodeList.c`, `YGNodeList.h` |
| Patches | `native/vendor/yoga/rnx.patch`, a diff against the upstream files |

The patch does three things:

1. **`gap`, `rowGap`, `columnGap`.** Adds `YGGutter` (`YGGutterColumn = 0`, `YGGutterRow = 1`, `YGGutterAll = 2`), `YGNodeStyleSetGap(node, gutter, points)` and `YGNodeStyleGetGap`. It is a port of upstream's 2022 implementation (`582533db`) with its later fixes folded in: the gap counts toward main-axis overflow (`8166c811`), no gap after the last item of a line (`c60050d0`), an absolutely positioned or hidden first child does not earn a gap (`07cabca5`), negative gaps clamp to zero (`b03a8218`). Gaps are points only; percentage gaps are not supported.
2. **`justifyContent: 'space-evenly'`.** Adds `YGJustifySpaceEvenly = 5`.
3. **One warning.** Parenthesizes a split string literal that trips `-Wstring-concatenation`.

Checked once on the host against upstream's own fixtures, with each gtest `TEST` body compiled as a C function: all 229 generated layout tests of the vendored commit still pass, and so do the 23 gap tests and the 6 `space-*` justify tests from Yoga v2.0.0. Those fixtures are not in this repo.

### Where it differs from current React Native

- Percentages on an absolutely positioned child (`left: '50%'`, `width: '100%'`) resolve against the parent's content box, without its padding, as older React Native versions did. Pixel insets and `top/left/right/bottom: 0` behave as today.
- No `position: 'static'`, `display: 'contents'`, `boxSizing`, percentage gaps or `alignContent: 'space-evenly'`.
- Text has no baseline function, so `alignItems: 'baseline'` aligns text by its bottom edge.

## Text

`native/text/text.h` is the whole API. `native/text/text.ts` exports `textSources`, `textIncludeDirs` and `fontFiles`.

```c
bool text_init(uint8_t* atlasPixels, uint32_t atlasPitch, uint32_t atlasWidth, uint32_t atlasHeight);
bool text_register_font(const char* family, uint16_t weight, bool italic, const uint8_t* ttf);
uint16_t text_font_weight(const char* fontWeight);
TextSize text_measure(const TextRun* runs, uint32_t runCount, float maxWidth, uint32_t numberOfLines);
TextLayout text_layout(const TextRun* runs, uint32_t runCount, float width, uint32_t numberOfLines, TextQuad* quads, uint32_t quadCapacity);
bool text_atlas_take_dirty_rect(TextAtlasRect* rect);
uint32_t text_atlas_generation(void);
```

Everything runs on one thread and keeps its scratch buffers between calls.

### Fonts

`native/assets/fonts` holds Inter 4.1 Regular, Medium, SemiBold and Bold (static TTFs from `extras/ttf` of the release zip) and JetBrains Mono 2.304 Regular, both under the SIL Open Font License 1.1 (`Inter-LICENSE.txt`, `JetBrainsMono-OFL.txt`).

`text_register_font` keeps a pointer to the TTF bytes, so they must outlive the engine. Up to 16 faces. The family of the first registered face is the default: a style whose `family` is `NULL` or unknown uses it.

`text_font_weight` turns a React Native `fontWeight` string into a number: `'100'`–`'900'`, `'normal'` (400), `'bold'` (700) and the named weights (`'thin'`, `'ultralight'`, `'light'`, `'regular'`, `'medium'`, `'semibold'`, `'heavy'`, `'black'`). Anything else is 400.

A style picks the face of its family nearest to its weight, by the CSS rule: 400–500 look upward to 500 first, lighter weights look lighter first, heavier weights look heavier first. With the bundled faces 100–400 give Regular, 500 Medium, 600 SemiBold and 700–900 Bold. An italic style with no italic face gets the upright one; there is no synthetic slant.

### Paragraphs

A paragraph is a list of `TextRun`, each a UTF-8 slice with its own `TextStyle`, which is how nested `<Text>` maps onto the engine. `textAlign` is read from the first run.

- **Width.** `maxWidth` is the wrap width; `NAN` means no wrapping. `text_measure` returns the widest line rounded up to a whole pixel, and laying out at that width gives the same lines.
- **Line height.** Ascent, descent and line gap come from the font's `hhea` table, each rounded to a pixel, so baselines sit on whole pixels and lines are evenly spaced. `lineHeight` replaces that sum and the difference is split above and below the glyphs. A line with runs of several sizes is as tall as its tallest run.
- **Breaks.** Lines break at spaces, at `\n`, at a zero-width space, and after a hyphen between letters. A word wider than the line breaks between glyphs. Spaces at a wrap are dropped and never count toward the width; a trailing space on the last line does count, so `"Name: "` keeps its space next to a sibling.
- **Truncation.** With `numberOfLines`, the last allowed line is cut and ends in `…` (three periods if the font has no ellipsis). `TextSize.isTruncated` reports it.
- **Alignment.** Left, center, right, inside the `width` given to `text_layout`.
- **Kerning.** Pair kerning from GPOS or `kern`, through stb_truetype, cached per pair. Inter only ships GPOS.
- **UTF-8.** Invalid bytes decode to U+FFFD. A codepoint the face lacks is looked up in the other registered faces in registration order (box drawing in an Inter paragraph comes from JetBrains Mono), and if none has it the face's `.notdef` box is drawn. Tabs are a space; other control characters, soft hyphens and variation selectors are skipped.
- **Empty text** measures 0 × 0.

Not handled: emoji, ligatures and other GSUB features, right-to-left and complex scripts, CJK line breaking, justification, underline and strikethrough.

### Quads

`text_layout` writes one `TextQuad` per visible glyph: `x`, `y` are the top-left pixel relative to the paragraph's box, `width` × `height` is the size on screen and in the atlas (texels map 1:1), `atlasX`, `atlasY` is the top-left texel inside the region given to `text_init`, and `color` is the run's `0xRRGGBBAA`. The atlas value is coverage: multiply it by the color's alpha.

`TextLayout.quadCount` is the number of quads the paragraph has. When it is larger than `quadCapacity` only the first `quadCapacity` were written; call again with a bigger buffer. The byte length of the runs plus 2 is always enough.

### Atlas

The caller owns the atlas memory and passes pointer, pitch, width and height, so the renderer can hand over GPU memory or a strip of a shared texture. `text_init` clears it.

- Glyphs are cached by face, size, glyph and horizontal subpixel offset. Sizes are quantized to 1/4 px and pen positions to 1/4 px, which keeps spacing even at body sizes for at most four bitmaps per glyph.
- Packing is by shelves whose heights are multiples of 4 px. Every glyph has a 1-texel transparent gutter, so bilinear sampling of a scaled quad does not bleed.
- `text_atlas_take_dirty_rect` returns the bounding box of everything rasterized since the last call and clears it. Upload that rectangle.
- When the atlas or the 8192-entry glyph table is full, the engine clears the atlas and starts over. `text_atlas_generation()` changes when that happens (and on `text_init`): **quads from an older generation point at stale texels and must be laid out again.** A glyph that cannot fit an empty atlas is skipped without clearing.

Memory besides the atlas: about 3 KB per face, 164 KB for the glyph table, 49 KB for the kerning cache, and a scratch buffer of 24 bytes per byte of the longest paragraph.

### Vendored stb_truetype

`native/vendor/stb/stb_truetype.h`, v1.28, from `nothings/stb` master at commit `9f755b604db3492df2cbeb39bf84b81e3e3932e3`, unmodified (sha256 `428cfe93…67ec5f`). Public domain or MIT. It reads fonts byte by byte, so it needs nothing for big-endian. `native/text/stb-truetype.c` is its only implementation unit.

## What the target needs from libc

`malloc`, `calloc`, `realloc`, `free`, `memcpy`, `memset`, `memcmp`, `strcmp`, `strlen`, `floor`, `ceil`, `sqrt`, `pow`, `fmod`, `cos`, `acos`, `fabs`, `floorf`, `ceilf`, `fmaxf`, `fminf`, `fmodf`, `isnan`, and for Yoga's logger and assertions `vsnprintf`, `snprintf`, `vprintf`, `vfprintf`, `stderr`, `abort`. `native/libc` provides all of them.

## Embedding files

`toolchain/embed-files.ts` exports `embedFiles({ files, outDir, name })`. It writes `<name>.S`, one `.incbin` per file in its own `.rodata` section, and `<name>.h` declaring each as `extern const uint8_t symbol[size]`. Add the returned `source` to the build's sources and `includeDir` to its include directories; `build-native.ts` is unchanged.

```ts
const fonts = embedFiles({ files: fontFiles, outDir: join(outDir, "generated"), name: "fonts" });
```

```c
#include "fonts.h"
text_register_font("Inter", 400, false, font_inter_regular);
```

The five fonts add 1.9 MB to the image.

## Tests

`bun toolchain/test-host.ts` compiles and runs both suites on the host with AddressSanitizer and UBSan. Pass `layout-test` or `text-test` to run one.

- `native/layout/layout-test.c`: a row with `flex` children, column defaults with padding, margin and border, centered content, an absolute overlay, wrapping, gaps (with flex, in an auto-sized column, in a wrapped grid, with `space-between` and `space-evenly`), scroll content taller than its parent, percentages with min, max and aspect ratio, and text measured by the real text engine inside a column and a row.
- `native/text/text-test.c`: weights and face matching, metrics, wrapping, long words, truncation, alignment, UTF-8 and fallback glyphs, runs, and the atlas (dirty rectangle, caching, overflow). It also renders `build/test/text-sample.png` and the atlas to `build/test/text-atlas.pgm` for a visual check.

## Example

`examples/native-text` draws a sidebar and a main column with a title, a wrapped paragraph of four runs, a monospace line and three cards into the CPU framebuffer, with Yoga for positions and a small software blit of the atlas.

```
bun examples/native-text/build.ts
RNX_DISPLAY=:79 RNX_RUN_DIR=build/run-text bun toolchain/run-xenia.ts build/text/text.xex 10 7
```

### Timings

Guest time measured inside Xenia (JIT, x86-64 host) with `clock_gettime`. Not measured on a console. The "first" numbers include Xenia translating the code the first time it runs, so they overstate the cost.

| | |
| --- | --- |
| `text_init` with a 2048 × 2048 atlas, plus 5 fonts | 10.7 ms |
| Layout of the screen, 31 nodes of which 18 are text, all text re-measured | 59 ms first, 0.3–0.6 ms after |
| Drawing the screen, 684 glyph quads; the first pass rasterizes its glyphs | 21 ms first, 2–5 ms after |
| Rasterizing 62 new glyphs at 23 px | 1.3 ms (about 20 µs per glyph) |
| Measuring the 4-run, 3-line paragraph at 928 px | 20 µs |

On the host (x86-64, `-O2`) a 256-character paragraph measures in 2.7 µs and lays out in 5 µs once its glyphs are cached; its first layout, which rasterizes them, takes 0.25 ms.
