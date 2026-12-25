#pragma once

/// @file
/// @brief Declarative HuxerUI Markdown views, styles, customization callbacks, and typed interaction events.
///
/// Include <huxerui/markdown.h> and link HuxerUI::Markdown. Use Markdown() for ordinary documents inside a
/// ScrollView or compact hover cards, and VirtualizedMarkdown() for large documents with top-level block
/// virtualization and offscreen logical copy.

#include <array>
#include <functional>
#include <optional>
#include <utility>

#include <huxerui/markdown/document.h>
#include <huxerui/scroll.h>
#include <huxerui/theme.h>
#include <huxerui/view.h>

/// Feature-test macro indicating availability of source-to-text mapping APIs and MarkdownTextDecorator.
#define HUXERUI_MARKDOWN_SOURCE_MAPPING 1

namespace huxerui::markdown {

/// Controls how built-in Markdown tables allocate column widths before horizontal scrolling.
enum class MarkdownTableColumnSizing {
  /// Estimate each column width from cell content, clamped to `[table_min_cell_width, table_max_cell_width]`.
  Auto,
  /// Assign the uniform fixed table_cell_width to every column.
  Fixed,
};

/// Complete local appearance override for Markdown rendering, in logical DIPs.
///
/// Omitting MarkdownOptions::style follows the enclosing HuxerUI theme; supplying an explicit MarkdownStyle replaces
/// the complete local appearance. Heading sizes, inline_code_font_scale, table_cell_width, table_min_cell_width, and
/// table_max_cell_width must be finite and positive (with min <= max); spacing, indent, padding, corner radii,
/// quote_bar_width, heading_top_spacing, heading_divider_spacing, inline_code_background metrics, and
/// blank_line_height must be finite and nonnegative. Invalid values throw std::invalid_argument.
/// @code
/// auto style = MarkdownStyle::FromTheme(UseTheme());
/// style.body.font = style.body.font.WithSize(15.0F);
/// return Markdown(document, {.style = style});
/// @endcode
struct MarkdownStyle {
  /// Base typography for paragraphs, list items, and table cells, including paragraph line height.
  TextStyle body{Font::System(16.0F), Color::Rgb(31, 35, 40), TextDecoration::None,
                 LineHeight::Multiple(1.55F)};
  /// Typography for fenced and indented code blocks, plus the font family used by inline code spans.
  TextStyle code{Font::Monospace(14.0F), Color::Rgb(31, 35, 40), TextDecoration::None,
                 LineHeight::Multiple(1.45F)};
  /// Line-height policy applied to headings (H1 through H6).
  LineHeight heading_line_height = LineHeight::Multiple(1.25F);
  /// Foreground color for interactive links, Wiki links, footnote references, and checked task boxes.
  Color link = Color::Rgb(9, 105, 218);
  /// Secondary foreground color for list markers, footnote indices, and image alt-text fallbacks.
  Color muted = Color::Rgb(87, 96, 106);
  /// Surface fill for default fenced and indented code blocks.
  Color code_background = Color::Rgb(31, 35, 40, 0.045F);
  /// Foreground color for inline code and inline math spans when no outer link or highlight sets one.
  Color inline_code_foreground = Color::Rgb(31, 35, 40);
  /// Capsule background, outline border, corner radius, and visual outset behind inline code and inline math spans.
  TextSpanBackground inline_code_background{
      .color = Color::Rgb(31, 35, 40, 0.06F),
      .border_color = Color::Rgb(31, 35, 40, 0.10F),
      .border_width = 0.5F,
      .corner_radius = 4.0F,
      .outset = EdgeInsets::Symmetric(2.5F, 1.0F),
  };
  /// Relative font scale for inline code against its enclosing paragraph or heading font size.
  float inline_code_font_scale = 0.875F;
  /// Surface fill behind default BlockQuote blocks.
  Color quote_background = Color::Rgb(31, 35, 40, 0.028F);
  /// Body text foreground used inside default BlockQuote blocks.
  Color quote_foreground = Color::Rgb(87, 96, 106);
  /// Color of the left accent bar on default BlockQuote blocks.
  Color quote_bar = Color::Rgb(31, 35, 40, 0.24F);
  /// Width of the left accent bar on default BlockQuote blocks in DIPs; zero hides the bar.
  float quote_bar_width = 3.0F;
  /// Surface fill behind TableHeaderCell cells.
  Color table_header_background = Color::Rgb(31, 35, 40, 0.045F);
  /// Hairline color for rules, heading dividers, code block borders, and table gridlines.
  Color border = Color::Rgb(31, 35, 40, 0.14F);
  /// Foreground color for `==highlight==` inline spans.
  Color highlight_foreground = Color::Rgb(60, 45, 0);
  /// Fill color behind `==highlight==` inline spans.
  Color highlight_background = Color::Rgb(255, 235, 150);
  /// Concealing fill and text color used for unrevealed `||spoiler||` spans.
  Color spoiler_cover = Color::Rgb(87, 96, 106);
  /// Accent color for default Admonition titles and left accent bars.
  Color admonition_foreground = Color::Rgb(9, 105, 218);
  /// Surface fill behind default Admonition blocks.
  Color admonition_background = Color::Rgb(9, 105, 218, 0.055F);
  /// Heading font sizes in logical DIPs from H1 through H6.
  std::array<float, 6> heading_sizes{32, 26, 22, 20, 18, 16};
  /// Extra top spacing above non-leading headings in DIPs from H1 through H6.
  std::array<float, 6> heading_top_spacing{12.0F, 10.0F, 6.0F, 4.0F, 2.0F, 0.0F};
  /// Maximum heading level that draws a bottom divider hairline; zero disables heading dividers.
  unsigned heading_divider_levels = 2;
  /// Vertical gap between heading text and its bottom divider in DIPs.
  float heading_divider_spacing = 6.0F;
  /// Vertical spacing between adjacent sibling blocks in DIPs.
  float block_spacing = 12.0F;
  /// Vertical spacing between items in a list and blocks in tight list items in DIPs.
  float list_spacing = 4.0F;
  /// Minimum width of the leading list-marker gutter in DIPs.
  float indent = 22.0F;
  /// Inner padding of default code blocks and admonition containers in DIPs.
  float code_padding = 12.0F;
  /// Corner radius for code blocks, quotes, admonitions, and tables in DIPs.
  float corner_radius = 6.0F;
  /// Column width allocation strategy for built-in tables.
  MarkdownTableColumnSizing table_column_sizing = MarkdownTableColumnSizing::Auto;
  /// Uniform column width in DIPs used when table_column_sizing is MarkdownTableColumnSizing::Fixed.
  float table_cell_width = 180.0F;
  /// Minimum column width in DIPs when table_column_sizing is MarkdownTableColumnSizing::Auto.
  float table_min_cell_width = 72.0F;
  /// Maximum column width in DIPs when table_column_sizing is MarkdownTableColumnSizing::Auto.
  float table_max_cell_width = 260.0F;
  /// Horizontal inner padding inside each table cell in DIPs.
  float table_cell_padding_horizontal = 12.0F;
  /// Vertical inner padding inside each table cell in DIPs.
  float table_cell_padding_vertical = 8.0F;
  /// Height per explicit BlankLines line in DIPs; replaces adjacent block_spacing gaps.
  float blank_line_height = 20.0F;

  bool operator==(const MarkdownStyle&) const = default;

  /// Derives a complete reading appearance from an explicit HuxerUI theme snapshot.
  /// @param theme Resolved HuxerUI ThemeSpec snapshot.
  /// @return Theme-derived MarkdownStyle with neutral translucent surface fills and comfortable reading line heights.
  static MarkdownStyle FromTheme(const ThemeSpec& theme);

  /// Derives a compact appearance suited to hover popups, tooltips, and dense preview cards.
  /// @param theme Resolved HuxerUI ThemeSpec snapshot.
  /// @return Compact MarkdownStyle with reduced typography scale, tighter spacing, and disabled heading dividers.
  static MarkdownStyle CompactFromTheme(const ThemeSpec& theme);
};

/// Predicate deciding whether a decoded link destination is interactive.
///
/// Invoked during composition with a borrowed destination string; empty uses IsDefaultLinkAllowed().
using MarkdownLinkPolicy = std::function<bool(std::string_view)>;

/// Produces a custom View for a CodeBlock node on the composing UI thread.
///
/// The node reference is borrowed only for the callback; copy needed fields into delayed callbacks. Nodes may be
/// render-owned copies, so retaining the input MarkdownDocument does not extend the reference lifetime.
using MarkdownCodeBlockRenderer = std::function<View(const MarkdownNode&)>;

/// Produces a custom View for an Image node that is the sole child of a Paragraph.
///
/// Inline images mixed with other text always render alt text. Follows the same borrowing and UI-thread rules as
/// MarkdownCodeBlockRenderer. The application owns URI policy, loading, sizing, and error placeholders.
using MarkdownStandaloneImageRenderer = std::function<View(const MarkdownNode&)>;

/// Produces a custom replacement View for an entire Admonition block.
///
/// Follows the same borrowing and UI-thread rules as MarkdownCodeBlockRenderer.
using MarkdownAdmonitionRenderer = std::function<View(const MarkdownNode&)>;

/// Decorates a BlockQuote block while preserving built-in rendering of its inner content.
///
/// Receives the built-in rendered body View (retaining nested rich text, links, and selection bindings) together
/// with the borrowed BlockQuote node. Follows the same borrowing and UI-thread rules as MarkdownCodeBlockRenderer.
using MarkdownBlockQuoteRenderer = std::function<View(View, const MarkdownNode&)>;

/// Produces a custom replacement View for an entire Table block (for example, an interactive data grid).
///
/// Follows the same borrowing and UI-thread rules as MarkdownCodeBlockRenderer.
using MarkdownTableRenderer = std::function<View(const MarkdownNode&)>;

/// Produces a custom View for an InlineMath or DisplayMath node that is the sole child of a Paragraph.
///
/// node.text holds literal LaTeX without delimiters. Mixed inline math always renders using the monospace fallback.
/// Follows the same borrowing and UI-thread rules as MarkdownCodeBlockRenderer.
using MarkdownStandaloneMathRenderer = std::function<View(const MarkdownNode&)>;

/// Decorates built-in text Views for paragraphs, headings, table cells, and default code blocks during composition.
///
/// The node, attributed text, base style, and source segments are borrowed for the call. Parse with
/// ParseOptions::track_source_positions enabled to populate segments. Custom block renderers own their Views.
using MarkdownTextDecorator = std::function<View(View, const MarkdownNode&, const AttributedText&,
    const TextStyle&, TextAlign, std::span<const MarkdownSourceSegment>)>;

/// Display-only configuration for Markdown() and VirtualizedMarkdown().
///
/// Configure syntax extensions by passing ParseOptions to ParseMarkdown() before rendering.
struct MarkdownOptions {
  /// Optional complete local style override; omitted follows the enclosing HuxerUI theme.
  std::optional<MarkdownStyle> style;
  /// Wraps content in a native SelectionArea for text selection and copy.
  bool selectable = true;
  /// Optional link allow-policy predicate; omitted defaults to IsDefaultLinkAllowed().
  MarkdownLinkPolicy link_policy;
  /// Optional renderer for standalone paragraph images; inline images always display alt text.
  MarkdownStandaloneImageRenderer standalone_image_renderer;
  /// Optional replacement renderer for fenced and indented code blocks (for example, syntax highlighting).
  MarkdownCodeBlockRenderer code_block_renderer;
  /// Optional replacement renderer for GitHub-style admonition blocks.
  MarkdownAdmonitionRenderer admonition_renderer;
  /// Optional container decorator for BlockQuote blocks that keeps built-in child rendering intact.
  MarkdownBlockQuoteRenderer blockquote_renderer;
  /// Optional replacement renderer for Table blocks.
  MarkdownTableRenderer table_renderer;
  /// Optional renderer for standalone paragraph math nodes; default displays literal LaTeX source.
  MarkdownStandaloneMathRenderer standalone_math_renderer;
  /// Optional decorator wrapping built-in text Views with access to resolved AttributedText and source segments.
  MarkdownTextDecorator decorate_text;
};

/// Payload emitted when an interactive Markdown link is activated.
struct MarkdownLinkActivation {
  /// Entity-decoded original destination, preserving relative paths, anchors, and Unicode without navigation.
  std::string destination;
};

/// Payload emitted when an interactive Wiki link (`[[target|label]]`) is activated.
struct MarkdownWikiLinkActivation {
  /// Entity-decoded opaque page identifier; not parsed as a URI or filtered by link_policy.
  std::string target;
};

/// Payload emitted when a footnote reference (`[^label]`) is activated.
///
/// Numbers and reference ordinals are 1-based and may change after editing definitions or references.
struct MarkdownFootnoteActivation {
  /// 1-based footnote number assigned by first-reference order.
  unsigned number = 0;
  /// Entity-decoded footnote label.
  std::string label;
  /// 1-based ordinal among references to this footnote definition.
  unsigned reference = 0;
};

/// Typed events bound via `.On<MarkdownEvents::...>(handler)` on Views returned by Markdown() or VirtualizedMarkdown().
///
/// Handlers execute in the owning UI scope, update on recomposition, and disconnect after unmounting.
/// @code
/// return ScrollView(
///     Markdown(document)
///         .On<MarkdownEvents::LinkActivated>([](const MarkdownLinkActivation& event) {
///           OpenLink(event.destination);
///         })
/// );
/// @endcode
struct MarkdownEvents {
  /// Emitted once per activation of an allowed Markdown link; the component never navigates automatically.
  struct LinkActivated : Event<void(const MarkdownLinkActivation&)> {};

  /// Emitted once per activation of a Wiki link; does not also emit LinkActivated.
  struct WikiLinkActivated : Event<void(const MarkdownWikiLinkActivation&)> {};

  /// Emitted once per activation of a footnote reference; does not scroll automatically or emit LinkActivated.
  struct FootnoteActivated : Event<void(const MarkdownFootnoteActivation&)> {};
};

/// Renders UTF-8 Markdown source into a declarative HuxerUI View without vertical scrolling.
///
/// Parses immediately using default ParseOptions; wrap in a bounded ScrollView to scroll vertically.
/// @param source Complete valid UTF-8 Markdown source.
/// @param options Display styling, selection, link policy, and custom renderer hooks.
/// @return Declarative View supporting MarkdownEvents via `.On<...>()`.
/// @throws std::invalid_argument If source contains invalid UTF-8 or explicit options.style is invalid.
/// @throws std::length_error If input size or nesting exceeds default ParseOptions limits.
/// @code
/// return ScrollView(Markdown("# Hello\n\n**Native** Markdown."));
/// @endcode
View Markdown(std::string_view source, MarkdownOptions options = {});

/// Renders a pre-parsed immutable MarkdownDocument snapshot without reparsing across recompositions.
///
/// For non-default parsing options, call ParseMarkdown(source, parse_options) first. A default-constructed document
/// renders empty content.
/// @param document Immutable document snapshot prepared by ParseMarkdown(), MarkdownParseSession, or MarkdownStream.
/// @param options Display styling, selection, link policy, and custom renderer hooks.
/// @return Declarative View supporting MarkdownEvents via `.On<...>()`.
/// @throws std::invalid_argument If explicit options.style is invalid.
View Markdown(MarkdownDocument document, MarkdownOptions options = {});

/// Configuration for top-level block virtualization in VirtualizedMarkdown().
struct MarkdownVirtualizationOptions {
  /// Positive finite initial block height estimate in DIPs; refined automatically after measurement.
  float estimated_block_extent = 80.0F;
  /// Nonnegative finite offscreen pre-mount distance in DIPs beyond the visible viewport.
  float cache_extent = 400.0F;
  /// Optional ScrollController addressing top-level AST block indices via ScrollToItem().
  std::optional<ScrollController> scroll_controller;
};

/// Renders a pre-parsed document using measured variable-height top-level block virtualization.
///
/// Owns vertical scrolling and requires bounded height; do not wrap in another vertical ScrollView. Only visible
/// and cached top-level blocks compose Views. With selectable enabled, an immutable logical TextSelectionSource
/// enables copying offscreen text without mounting offscreen rows. Decorated BlockQuote views retain selection
/// bindings on their wrapped built-in content; custom-rendered code blocks, images, admonitions, tables, and math
/// contribute source text to full copy while their unbound custom Text is not a selection endpoint.
/// @param document Immutable document snapshot to virtualize by top-level blocks.
/// @param options Display styling, selection, link policy, and custom renderer hooks.
/// @param virtualization Estimated extent, cache extent, and optional scroll controller.
/// @return Bounded scrollable View supporting MarkdownEvents via `.On<...>()`.
/// @throws std::invalid_argument If explicit options.style or virtualization extents are invalid.
/// @code
/// return VirtualizedMarkdown(document, {}, {.estimated_block_extent = 80.0F})
///     .With(Frame{.height = 600.0F});
/// @endcode
View VirtualizedMarkdown(MarkdownDocument document, MarkdownOptions options = {},
                         MarkdownVirtualizationOptions virtualization = {});

/// Parses UTF-8 source with default ParseOptions and renders it using top-level block virtualization.
/// @param source Complete valid UTF-8 Markdown source.
/// @param options Display styling, selection, link policy, and custom renderer hooks.
/// @param virtualization Estimated extent, cache extent, and optional scroll controller.
/// @return Bounded scrollable View supporting MarkdownEvents via `.On<...>()`.
/// @throws std::invalid_argument If source contains invalid UTF-8 or style/virtualization options are invalid.
/// @throws std::length_error If input size or nesting exceeds default ParseOptions limits.
View VirtualizedMarkdown(std::string_view source, MarkdownOptions options = {},
                         MarkdownVirtualizationOptions virtualization = {});

} // namespace huxerui::markdown
