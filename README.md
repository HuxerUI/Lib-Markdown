# Lib-Markdown

The 0.3 API removes the editing surface and keeps parsing plus read-only rendering.

Native Markdown content for [HuxerUI](https://github.com/HuxerUI/HuxerUI), with a
CommonMark parser, configurable GFM extensions, and ordinary declarative views.

- C++20; header `<huxerui/markdown.h>`, namespace `huxerui::markdown`
- CMake target `HuxerUI::Markdown` (`huxerui_markdown`)
- Headings, paragraphs, nested lists, quotes, rules, fenced and indented code
- Bold, italic, nested emphasis, inline code, strikethrough, and reference links
- GFM tables with alignment and horizontal scrolling, read-only task lists, autolinks
- Opt-in highlight, insertion, underline, Wiki links, GitHub-style admonitions and footnotes
- Optional math AST/source fallback, standalone math renderer integration and explicit blank lines
- Native attributed text with Unicode-safe ranges and application-owned link activation
- Selection/copy through `SelectionArea`, ambient light/dark themes, custom code/image renderers
- Immutable documents that can be parsed on a worker and reused across recompositions
- Stateful incremental parsing with UTF-8 edits, safe prefix reuse and parse statistics
- Arbitrary-byte UTF-8 streaming and optional measured top-level block virtualization
- Read-only rendering only; source editing and rich-text editing are not part of this library
- Click-to-reveal spoilers, separate URL/email/WWW autolinks and explicit syntax presets
- Vendored MIT-licensed MD4C; no runtime download, WebView, JavaScript, or HTML rendering

The component uses HuxerUI's platform-neutral views and supports its Windows,
macOS, Linux, Android, iOS, and Web backends. The initial native build and runtime
tests were verified on Windows; CI also checks the parser on Linux and macOS.

## Showcase

![Markdown source and its native preview show a table, a task list, and a fenced C++ block in light and dark themes](docs/showcase/field-notes.webp)

Follow the observing plan as the app updates the Markdown source on the left. The read-only preview
on the right reflects the new exposure time and completed task, then switches to the dark theme.

## Quick start

```cmake
# After huxerui_add_app(your_app ...):
huxerui_use_library(your_app
    TARGET HuxerUI::Markdown
    PATH "/path/to/Lib-Markdown")
```

```cpp
#include <huxerui/huxerui.h>
#include <huxerui/markdown.h>

using namespace huxerui;
using namespace huxerui::markdown;

View Article() {
  return ScrollView(Markdown("# Hello\n\n**Native** Markdown.")
    .On<MarkdownEvents::LinkActivated>([](const MarkdownLinkActivation& event) {
      // Navigate using your application's routing policy.
      // event.destination preserves the original decoded address.
    }));
}
```

`Markdown` returns content without vertical scrolling. Wrap it in a bounded
`ScrollView` as appropriate for your layout. Tables scroll horizontally on their own.

## Reuse a prepared document

```cpp
// May run on a worker; source storage is copied into an owned syntax tree.
auto document = ParseMarkdown(source);

// UI composition; retaining document avoids parsing on each recomposition.
return Markdown(document);
```

`MarkdownDocument::Root()` exposes a read-only syntax tree; `PlainText()` extracts
visible text. `MarkdownDocument` is a value handle: copies share immutable storage,
and equality compares snapshot identity. Default construction creates a valid empty
document; moving leaves the source valid and sharing the same snapshot. Access nodes
with `document.Root()`, retaining an owner while using borrowed node references.
The parser-only public API is `<huxerui/markdown/document.h>` and
does not depend on HuxerUI. `ParseOptions` can disable individual extensions,
make soft line breaks hard, or lower the input/depth limits.

The source overload of `Markdown` uses default parsing. For custom parsing, prepare
the document explicitly; display options never contain ignored parse settings:

```cpp
auto document = ParseMarkdown(source, {
  .soft_break_mode = SoftBreakMode::LineBreak,
});
return Markdown(document);
```

## Incremental updates

Keep one parser session for successive edits; publish its immutable snapshots to the UI:

```cpp
MarkdownParseSession parser;
auto document = parser.Update(source);
document = parser.ApplyEdit({.start_byte = parser.Source().size(),
                             .inserted_text = "\nAppended paragraph.\n"});
auto stats = parser.LastParseStats();
// Or pass the entire revised source to parser.Update(next_source).
```

Edit coordinates are UTF-8 bytes at scalar boundaries, not HuxerUI UTF-16 offsets.
The session reparses a tail from a parser-confirmed unchanged top-level boundary,
reusing earlier blocks. Potential reference definitions or no safe boundary cause
a full parse. Equal input preserves snapshot identity. Failures preserve the last
successful source, document and statistics. Sessions are synchronous and require
serialized access; snapshots can be retained independently.

This reduces parser work for suitable edits; source scans and retained AST copies
remain linear. Rendering virtualization is a separate opt-in view.

## Optional MD4C extensions

```cpp
auto document = ParseMarkdown(source, {
  .highlight = true, .insertions = true, .underline = true,
  .wiki_links = true, .admonitions = true, .footnotes = true,
});
return Markdown(document)
  .On<MarkdownEvents::WikiLinkActivated>([](const MarkdownWikiLinkActivation& event) {
    // Resolve event.target as an application-owned page identifier.
  })
  .On<MarkdownEvents::FootnoteActivated>([](const MarkdownFootnoteActivation& event) {
    // Locate event.number / event.label using your application's navigation.
  });
```

These six extensions default to off. `==highlight==`, `++insertion++` and `_underline_`
produce native character styles; enabling underline changes underscore emphasis,
so use `*` / `**` for italic/bold. Wiki links (`[[target|label]]`) emit a dedicated
event and do not use URI policy. Admonitions (`> [!NOTE]`, TIP, IMPORTANT, WARNING,
CAUTION) display themed containers; `admonition_renderer` can replace them.
Footnotes display `[number]` references and a definition section, ordered by first
reference. Neither new event automatically navigates or also emits LinkActivated.
Snapshots, streaming and virtualization support all six.

`ParseOptions::math` recognizes literal LaTeX bodies as InlineMath/DisplayMath;
the default is monospace source, not formula typesetting. A
`standalone_math_renderer` can replace a paragraph containing only one formula;
mixed inline formulas retain the source fallback. `preserve_blank_lines` emits
BlankLines/count nodes with configurable `MarkdownStyle::blank_line_height` and
interior selection separators. Both options default to off.

## Streaming input

```cpp
MarkdownStream stream;
auto document = stream.Append(chunk); // Arbitrary byte boundaries, including split UTF-8.
// Publish document to UI state. Repeat Append for each chunk in order.
document = stream.Finish();
```

The stream buffers an incomplete trailing scalar and incrementally parses complete
UTF-8. `Source()` excludes pending bytes; `PendingByteCount()` reports them. Invalid
chunks preserve the previous state. `Finish()` rejects truncated UTF-8, and successful
completion closes the stream to further appends. Markdown is parsed normally at
each step: later input may close a fence/emphasis or resolve earlier references.
For already complete UTF-8 strings, `MarkdownParseSession::Append(text)` is sufficient.

## Virtualized documents

```cpp
return VirtualizedMarkdown(document, {}, {
  .estimated_block_extent = 80.0F,
  .cache_extent = 400.0F,
}).With(Frame{.height = 600.0F});
```

This view owns vertical scrolling and requires bounded height; use it directly
instead of `ScrollView(Markdown(...))`. It measures variable-height top-level blocks
and only composes visible/cached items. It supports the same styling, renderers and
link events, plus logical selection/copy of offscreen text. An optional
`scroll_controller` addresses top-level block indices.

Unchanged prefix/suffix blocks share render records and selection identities. Tail
appends preserve the reading position; arbitrary insertions above the viewport can
shift it. Large individual lists/tables/code blocks are not subdivided. AST/text
storage and snapshot comparisons remain proportional to the document, and custom
renderer Text is unbound for selection endpoints.

## Themes and custom rendering

The default appearance follows the enclosing HuxerUI theme, including font family,
body size, reading line height, neutral translucent surfaces, and foregrounds. Use
`MarkdownStyle::CompactFromTheme(UseTheme())` for dense cards or IDE hover popups,
or pass `MarkdownOptions::style` for a complete local appearance override (not an
inheritable Markdown theme environment):

```cpp
auto style = MarkdownStyle::FromTheme(UseTheme());
style.body.font = style.body.font.WithSize(18.0F);
style.table_cell_width = 220.0F;

return Markdown(document, {
  .style = style,
  .selectable = true,
  .code_block_renderer = [](const MarkdownNode& code) -> View {
    // code.text includes newlines; code.language and code.fence_info preserve the fence info.
    return Text(code.text).Style({Font::Monospace(14.0F), Color::Rgb(40, 50, 60)});
  },
});
```

`blockquote_renderer` decorates a `BlockQuote` while keeping built-in rendering
for its nested rich text, links, and selection bindings; `table_renderer` can
replace an entire `Table` block. `standalone_image_renderer` receives a standalone
paragraph's image node (`destination`,
`title`, and alt text via `PlainText(node)`). Supply your loader, URI policy,
dimensions, and placeholder there. Images otherwise render alt text; embedded
inline images always render alt text. No image is fetched automatically.
Renderer callbacks execute during UI composition and borrow their node for
that call. Copy needed fields for delayed callbacks: nodes may be render-owned
copies, so retaining the input document alone does not retain a callback reference. They
may run again on recomposition and do not guarantee a particular invocation count.

## Links and input behavior

`MarkdownEvents::LinkActivated` receives `MarkdownLinkActivation::destination`, the
original decoded address, including Unicode paths, `../relative.md` and `#anchors`.
Handlers run in the owning UI scope, update on recomposition, and disconnect on
unmounting. Copy the payload to retain it after the callback. HuxerUI never opens
the address automatically. By default, only HTTP(S),
mailto, and relative targets are interactive. Explicit custom schemes require
`link_policy`. Rejected destinations stay readable as plain text. The predicate
`IsDefaultLinkAllowed()` describes the default allow policy, not a URI-validation
or navigation-safety guarantee. Resolve relative
paths against an application-controlled base before opening them.

Raw HTML is displayed literally. HTML entities are decoded in ordinary text and
attributes, but remain literal in code. Invalid UTF-8 is rejected; embedded NUL
and invalid numeric entity scalars are replaced with U+FFFD. Defaults limit input
to 8 MiB and nesting to 128; the nesting limit can be configured up to 512.

## Interactive demo

The standalone Markdown Playground (`examples/preview`) provides editable
source beside a native preview, seven switchable samples, light/dark themes, and
custom code/image renderer examples. Live preview coalesces changes in cancellable
120 ms windows, updating even during continuous typing; pause it to render manually.
Parse statistics show prefix reuse. Toggle virtualization or replay a sample as
48-byte chunks every 40 ms with the streaming controls.
The MD4C Extensions sample enables all six optional extensions; its Wiki/footnote
events appear in the status bar.
The Math and Blank Lines sample demonstrates the source fallback and custom math
renderer boundary; it does not claim a TeX typesetting backend.
Narrow windows
stack the panels; the source panel can also be hidden.

```sh
cmake -S examples/preview -B build-preview -DHUXERUI_HOME=/path/to/HuxerUI
cmake --build build-preview --config Release --parallel
```

With Visual Studio, launch `build-preview/Release/markdown_preview.exe`; keep its
`markdown_preview.resources` directory alongside it. CI publishes a Windows demo
artifact after its standalone build and interaction tests pass.
A root build with examples enabled builds the preview demo.

## Build and test

Requires CMake 3.20+, a C99/C++20 toolchain, and HuxerUI 0.4.0. CI pins the official
[`HuxerUI/HuxerUI`](https://github.com/HuxerUI/HuxerUI) commit `8d2bcea1`.

```sh
cmake -S . -B build -DHUXERUI_HOME=/path/to/HuxerUI \
  -DHUXERUI_MARKDOWN_BUILD_TESTS=ON \
  -DHUXERUI_BUILD_TESTING_LIBRARY=ON \
  -DHUXERUI_MARKDOWN_BUILD_EXAMPLES=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

`HUXERUI_BUILD_TESTING_LIBRARY=ON` enables headless component interaction tests
when building HuxerUI from source. Without it, view tests still cover attributed
text, theme derivation, option validation, and link policy. Run `markdown_preview`
from the build output to explore live preview, streaming, virtualization, compact style, and theme switching.
With the testing library, the event suite also verifies instance isolation,
handler replacement, original destinations, and unmount disconnection. Public API
examples are compiled from [tests/api_examples.cpp](tests/api_examples.cpp).

HuxerUI library-graph discovery and project-plan discovery are supported without
enabling compilers or building MD4C. The library has no generated resource package.

## Scope

Task checkboxes are read-only vector markers. Code blocks use wrapped monospace text by
default; provide a renderer for highlighting or different scrolling. Table columns
auto-size from content within configurable min/max bounds (or use a fixed width),
with per-cell wrapping, horizontal scrolling, and GFM alignment.
Mathematical typesetting, diagrams and HTML execution are outside this version.
The library renders Markdown; text editing is application-owned.
Virtualization operates at top-level blocks; streaming uses ordinary
Markdown semantics without inventing a partial-input grammar.

## License

MIT. See [LICENSE](LICENSE) and the vendored [MD4C license](third_party/md4c/LICENSE.md).
