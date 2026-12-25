#pragma once

#include <array>
#include <string>
#include <huxerui/markdown/document.h>

namespace markdown_preview {

struct Sample {
  std::string name;
  std::string source;
};

inline huxerui::markdown::ParseOptions DemoParseOptions() {
  return {.highlight = true, .insertions = true, .underline = true,
          .wiki_links = true, .admonitions = true, .footnotes = true,
          .math = true, .preserve_blank_lines = true, .spoilers = true};
}

inline const std::array<Sample, 7>& Samples() {
  static const std::array<Sample, 7> samples{{
    {"Typography", R"md(# Hello, Markdown

Read and present Markdown with native HuxerUI views.

## Rich Inline Formatting

Support for **bold**, *italic*, ***nested emphasis***, ~~strikethrough~~, and `inline code`.
Unicode text and emoji 😀 wrap and copy cleanly.

> Good reading ergonomics start with clear typography and calm contrast.
>
> Toggle dark mode, compact layout, or select text to copy.

### Line Breaks & Escapes (`SoftBreakMode`)

Ordinary line breaks merge into a paragraph.
This line continues directly after the previous one.

A trailing backslash creates a hard break.\
This starts on a new line.

\*Not italic\*, and HTML entities decode: &copy; &amp; &#x1F600;

---

Pick another sample above or edit the source for live preview. Pause Live Preview to render manually.
)md"},
    {"Lists & Tables", R"md(# Lists & Tables

## Checklist & Nested Lists

3. Ordered list with a custom starting ordinal
4. Nested containers inside list items
   - Native text and layout
   - **Emphasized** details
     - Deeper nesting level

- [x] Implement CommonMark & GFM parsing
- [x] Support light, dark, and compact themes
- [ ] Write your next document

## Release Matrix

| Feature | Status | Priority |
| :--- | :---: | ---: |
| **Attributed text** | Supported | 1 |
| Adaptive table columns with horizontal scrolling | Supported | 2 |
| Custom renderers | Opt-in | 3 |

Resize the window to scroll wide tables horizontally. Task checkboxes are read-only presentation.

> Block quotes can also contain nested lists:
>
> - First quoted item
> - Second quoted item
)md"},
    {"Links & Safety", R"md(# Links & Safety

Click [HuxerUI](https://github.com/HuxerUI/HuxerUI) to inspect the link activation event in the status bar.

Relative targets: [Read guide](../README.md) · [Anchored section](#details)

Adjacent links: [First](https://example.com/one)[Second](https://example.com/two)

Reference-style links also work: [Organization Home][org].

[org]: https://github.com/HuxerUI "HuxerUI organization"

## Policy Boundary

This [script target](javascript:alert%281%29) stays readable as plain text and is never interactive.

Raw HTML renders literally: <strong>HTML is never executed here</strong>.

Without an image loader, images display their alt text:

![Sample image alt text](https://example.com/image.png)

## details

The demo only reports link callbacks and never opens a browser or fetches network URLs.
)md"},
    {"Custom Renderers", R"md(# Custom Renderers

This sample enables custom renderers: code blocks gain language headers and line numbers, and standalone images draw via Canvas.

```cpp
#include <huxerui/markdown.h>

View Article() {
  return Markdown("# Hello\n\n**HuxerUI**");
}
```

## Local Diagram

![Mountain and sunset](demo:landscape "Drawn locally without network downloads")

The `demo:landscape` destination is recognized by the app to draw a local Canvas graphic.
Toggle Custom Renderers to compare with the built-in code block and alt-text defaults.
)md"},
    {"Long Document", [] {
      std::string text = "# Long Document\n\n20 sections for testing scrolling, virtualization, and incremental parsing. Edit near the end and watch the parse stats below.\n\n";
      for (int i = 1; i <= 20; ++i) {
        text += "## Section " + std::to_string(i) + "\n\n";
        text += "A paragraph mixing **emphasis**, *italics*, and `inline_code`. "
                "Lines wrap naturally to the available viewport width with comfortable reading line height.\n\n";
        text += "- Reuse pre-parsed snapshots across theme switches\n- Select and copy across offscreen blocks\n\n";
      }
      return text;
    }()},
    {"MD4C Extensions", R"md(# MD4C Extensions

==Highlighted text==, ++inserted text++, _underlined_, and **==nested marks==**.

Wiki link: [[docs/getting-started|Project Docs]], handled by the host application.

Spoiler: ||Click to reveal **hidden text** and [link](../spoiler.md)||; each spoiler reveals independently.

> [!NOTE]
> Admonition bodies support **bold** and ==highlights==.

> [!TIP]
> Toggle Virtualized to compare lazy mounting on long documents.

> [!IMPORTANT]
> Optional extensions are enabled explicitly through ParseOptions.

> [!WARNING]
> When underline is enabled, use asterisks for italic and bold emphasis.

> [!CAUTION]
> Wiki targets are opaque page identifiers and are never opened as URLs.

Footnote example[^note], referenced again[^note], and another footnote[^second].

[^note]: Footnotes preserve their decoded labels and number in first-reference order.
[^second]: Appended definitions can affect earlier content and trigger a full reparse.
)md"},
    {"Math & Blank Lines", R"md(# Math & Blank Lines

Mixed inline math $x^2 + y^2$ displays literal monospace LaTeX source without a TeX typesetting engine.

$$\frac{a}{b}$$

The standalone formula above routes to `standalone_math_renderer`. This card displays raw source only.


Two explicit blank lines precede this paragraph and are preserved across virtualization and copy.

`$literal inside code$` and unclosed $delimiters stay literal.
)md"},
  }};
  return samples;
}

} // namespace markdown_preview
