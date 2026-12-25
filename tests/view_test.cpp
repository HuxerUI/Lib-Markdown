#include <huxerui/markdown.h>
#include <huxerui/huxerui.h>
#include "../src/discard.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include "inline.h"
#include "test.h"
#ifdef MARKDOWN_HAS_UI_TESTING
#include <huxerui/testing/ui_test.h>
#endif

using namespace huxerui;
using namespace huxerui::markdown;

#ifdef MARKDOWN_HAS_UI_TESTING
std::string activated;
std::string quote_activated;
constexpr std::string_view mapped_source = "||hidden||\n\n```\ncode\n```";
bool decorated_spoiler = false, decorated_code = false;

View MappedMarkdown() {
  return Markdown(ParseMarkdown(mapped_source, {.spoilers = true, .track_source_positions = true}), {
      .decorate_text = [](View view, const MarkdownNode& node, const AttributedText& text,
          const TextStyle&, TextAlign, std::span<const MarkdownSourceSegment> segments) {
        const auto ranges = ResolveMarkdownSourceRanges(text.PlainText(), segments, 0, text.PlainText().size());
        CHECK(ranges && ranges->size() == 1);
        CHECK(mapped_source.substr(ranges->front().begin, ranges->front().end - ranges->front().begin) == text.PlainText());
        decorated_spoiler |= node.kind == NodeKind::Paragraph;
        decorated_code |= node.kind == NodeKind::CodeBlock;
        return view;
      }});
}
#endif

int main() { return Run([] {
  auto tinted_dark = MaterialDarkThemeSpec();
  tinted_dark.colors.surface_container_highest = Color::Rgb(120, 40, 180);
  const auto theme = MarkdownStyle::FromTheme(tinted_dark);
  CHECK(theme.body.foreground == tinted_dark.colors.on_surface);
  CHECK(theme.body.line_height == LineHeight::Multiple(1.55F));
  CHECK(theme.code.line_height == LineHeight::Multiple(1.45F));
  CHECK(theme.heading_line_height == LineHeight::Multiple(1.25F));
  // Neutral translucent fills derive from on_surface rather than accent-tinted surface_container_highest.
  CHECK(theme.code_background != tinted_dark.colors.surface_container_highest);
  CHECK(theme.table_header_background != tinted_dark.colors.surface_container_highest);
  CHECK(theme.code_background.red == tinted_dark.colors.on_surface.red);
  CHECK(theme.inline_code_background.color.red == tinted_dark.colors.on_surface.red);
  CHECK(theme.inline_code_background.corner_radius > 0.0F);
  CHECK(theme.inline_code_background.border_width > 0.0F);
  CHECK(theme.inline_code_background.outset.left > 0.0F);

  const auto compact = MarkdownStyle::CompactFromTheme(MaterialLightThemeSpec());
  CHECK(compact.body.font.Size() < theme.body.font.Size());
  CHECK(compact.body.line_height == LineHeight::Multiple(1.42F));
  CHECK(compact.heading_divider_levels == 0);
  CHECK(compact.block_spacing < theme.block_spacing);
  CHECK(compact.table_min_cell_width < theme.table_min_cell_width);
  CHECK(compact.table_max_cell_width < theme.table_max_cell_width);

  const auto doc = ParseMarkdown("\xF0\x9F\x98\x80 [**bold** *italic*](../guide.md)[next](../guide.md) ~~gone~~ `code`");
  const auto value = markdown::detail::BuildInline(doc.Root().children[0], theme);
  CHECK(value.text.PlainText() == "\xF0\x9F\x98\x80 bold italicnext gone code");
  CHECK(value.text.Length() == 28);
  CHECK(value.links.size() == 2);
  CHECK(value.links[0].range == (TextRange{3, 14}));
  CHECK(value.links[1].range == (TextRange{14, 18}));
  CHECK(value.links[0].destination == "../guide.md");
  CHECK(value.text.LinkRanges().size() == 2);
  CHECK(value.text.TextInRange(value.links[0].range) == "bold italic");
  bool bold = false, italic = false, strike = false, code = false;
  for (const auto& range : value.text.StyleRanges()) {
    if (range.style.font_weight == FontWeight::Bold) {
      bold = true;
      CHECK(range.style.foreground == theme.link);
      CHECK(HasTextDecoration(*range.style.decoration, TextDecoration::Underline));
    }
    italic |= range.style.font_slant == FontSlant::Italic;
    strike |= range.style.decoration && HasTextDecoration(*range.style.decoration, TextDecoration::StrikeThrough);
    if (range.style.background == theme.inline_code_background) {
      code = true;
      CHECK(range.style.font_family == theme.code.font.Family());
      CHECK(!range.style.font.has_value());
      CHECK(range.style.font_size &&
            std::abs(*range.style.font_size - theme.body.font.Size() * theme.inline_code_font_scale) < 0.01F);
    }
  }
  CHECK(bold && italic && strike && code);

  // Inline code inside a heading scales relative to heading size without clobbering weight.
  const auto heading_doc = ParseMarkdown("### function `foo`");
  const float h3_size = theme.heading_sizes[2];
  const auto heading_inline = markdown::detail::BuildInline(
      heading_doc.Root().children[0], theme, {}, nullptr, false, h3_size);
  CHECK(heading_inline.text.PlainText() == "function foo");
  bool scaled_code = false;
  for (const auto& range : heading_inline.text.StyleRanges()) {
    if (range.style.background == theme.inline_code_background) {
      scaled_code = true;
      CHECK(range.style.font_family == theme.code.font.Family());
      CHECK(!range.style.font.has_value());
      CHECK(!range.style.font_weight.has_value());
      CHECK(range.style.font_size &&
            std::abs(*range.style.font_size - h3_size * theme.inline_code_font_scale) < 0.01F);
    }
  }
  CHECK(scaled_code);

  // Inline code inside a link keeps the link foreground while adopting monospace capsule styling.
  const auto code_link_doc = ParseMarkdown("[`foo`](https://example.com)");
  const auto code_link = markdown::detail::BuildInline(code_link_doc.Root().children[0], theme);
  CHECK(code_link.links.size() == 1);
  bool linked_code = false;
  for (const auto& range : code_link.text.StyleRanges()) {
    if (range.style.background == theme.inline_code_background) {
      linked_code = true;
      CHECK(range.style.foreground == theme.link);
      CHECK(range.style.font_family == theme.code.font.Family());
    }
  }
  CHECK(linked_code);

  const auto unsafe = ParseMarkdown("[x](javascript:alert%281%29) [ok](https://example.com)");
  const auto filtered = markdown::detail::BuildInline(unsafe.Root(), theme);
  CHECK(filtered.links.size() == 1);
  CHECK(filtered.links[0].destination == "https://example.com");
  const auto custom = markdown::detail::BuildInline(unsafe.Root(), theme, [](std::string_view) { return true; });
  CHECK(custom.links.size() == 2);
  const auto nested = markdown::detail::BuildInline(ParseMarkdown("***both***").Root(), theme);
  CHECK(nested.text.StyleRanges()[0].style.font_weight == FontWeight::Bold);
  CHECK(nested.text.StyleRanges()[0].style.font_slant == FontSlant::Italic);
  const auto image_link = markdown::detail::BuildInline(ParseMarkdown("[![alt [inside](https://inner.example)](image.png)](https://outer.example)").Root(), theme);
  CHECK(image_link.text.PlainText() == ParseMarkdown("[![alt [inside](https://inner.example)](image.png)](https://outer.example)").PlainText());
  CHECK(image_link.links.size() == 1);
  CHECK(image_link.links[0].destination == "https://outer.example");
  const auto mapped_doc = ParseMarkdown("a ||[b](url)|| ![alt](image.png)",
      {.spoilers = true, .track_source_positions = true});
  const auto mapped_inline = markdown::detail::BuildInline(mapped_doc.Root().children.front(), theme, {}, nullptr, true);
  CHECK(mapped_inline.text.PlainText() == "a b alt");
  CHECK((ResolveMarkdownSourceRanges(mapped_inline.text.PlainText(), mapped_inline.source_segments, 2, 7) ==
         std::vector<MarkdownSourceRange>{{5, 6}, {14, 15}, {17, 20}}));

  LIB_MARKDOWN_DISCARD(Markdown(MarkdownDocument{}));
  auto invalid = MarkdownStyle{};
  invalid.table_cell_width = 0;
  Throws<std::invalid_argument>([&] { LIB_MARKDOWN_DISCARD(Markdown("x", {.style = invalid})); });
  invalid = MarkdownStyle{};
  invalid.heading_sizes[0] = std::numeric_limits<float>::quiet_NaN();
  Throws<std::invalid_argument>([&] { LIB_MARKDOWN_DISCARD(Markdown("x", {.style = invalid})); });
  invalid = MarkdownStyle{};
  invalid.inline_code_font_scale = 0.0F;
  Throws<std::invalid_argument>([&] { LIB_MARKDOWN_DISCARD(Markdown("x", {.style = invalid})); });
  invalid = MarkdownStyle{};
  invalid.table_min_cell_width = 200.0F;
  invalid.table_max_cell_width = 100.0F;
  Throws<std::invalid_argument>([&] { LIB_MARKDOWN_DISCARD(Markdown("x", {.style = invalid})); });
  invalid = MarkdownStyle{};
  invalid.quote_bar_width = -1.0F;
  Throws<std::invalid_argument>([&] { LIB_MARKDOWN_DISCARD(Markdown("x", {.style = invalid})); });
  invalid = MarkdownStyle{};
  invalid.heading_top_spacing[1] = -2.0F;
  Throws<std::invalid_argument>([&] { LIB_MARKDOWN_DISCARD(Markdown("x", {.style = invalid})); });
  invalid = MarkdownStyle{};
  invalid.inline_code_background.corner_radius = -1.0F;
  Throws<std::invalid_argument>([&] { LIB_MARKDOWN_DISCARD(Markdown("x", {.style = invalid})); });

#ifdef MARKDOWN_HAS_UI_TESTING
  using namespace huxerui::testing;
  Application app([]() -> View {
    auto swapped = UseState(false);
    return Column{
      Button("Swap").OnClick([swapped]() mutable { swapped = !swapped; }),
      ScrollView(Markdown(swapped ? "# Updated" :
          "# Native\n\n[Go](../guide.md)\n\n- **first**\n  - nested\n\n- [x] done task\n- [ ] todo task\n\n> quote\n\n```cpp\nint n;\n```\n\n| A | B |\n|---|---|\n| long text wraps inside an adaptive column | cell |\n\n![alt](image.png)",
          {}).On<MarkdownEvents::LinkActivated>([](const MarkdownLinkActivation& event) { activated = event.destination; })).With(Grow{}),
    }.With(CrossAlign(CrossAxisAlignment::Stretch));
  }, {.window = {.initial_size = {640, 900}}, .show_debug_overlay = false});
  UiTest ui(app);
  CHECK(ui.Find(UiSelector::Text("Native")).Exists());
  CHECK(ui.Find(UiSelector::Text("first")).Exists());
  CHECK(ui.Find(UiSelector::Text("nested")).Exists());
  CHECK(ui.Find(UiSelector::Text("done task")).Exists());
  CHECK(ui.Find(UiSelector::Text("todo task")).Exists());
  CHECK(ui.FindSemantics(UiSemanticSelector::Role(SemanticRole::Checkbox)).Count() == 2);
  CHECK(ui.Find(UiSelector::Text("alt")).Exists());
  CHECK(ui.Find(UiSelector::Text("int n;\n")).Exists());
  // Default Auto sizing gives the long-content column more width than the short column.
  CHECK(ui.Find(UiSelector::Text("A")).One().bounds.width > ui.Find(UiSelector::Text("B")).One().bounds.width);
  const auto link_bounds = ui.Find(UiSelector::Text("Go")).One().bounds;
  ui.TapAt({link_bounds.x + 4.0F, link_bounds.y + link_bounds.height / 2.0F});
  CHECK(activated == "../guide.md");
  ui.Find(UiSelector::Text("Swap")).Tap();
  CHECK(ui.Find(UiSelector::Text("Updated")).Exists());
  CHECK(!ui.Find(UiSelector::Text("Native")).Exists());
  ui.PumpAndSettle();

  // Fixed table column sizing keeps columns equal width.
  Application fixed_table_app([]() -> View {
    auto style = MarkdownStyle::FromTheme(UseTheme());
    style.table_column_sizing = MarkdownTableColumnSizing::Fixed;
    style.table_cell_width = 160.0F;
    return ScrollView(Markdown("| A | B |\n|---|---|\n| long text wraps inside a fixed column | cell |",
        {.style = style}));
  }, {.window = {.initial_size = {640, 400}}, .show_debug_overlay = false});
  UiTest fixed_ui(fixed_table_app);
  CHECK(std::abs(fixed_ui.Find(UiSelector::Text("A")).One().bounds.width -
                 fixed_ui.Find(UiSelector::Text("B")).One().bounds.width) < 1.0F);

  // Leading heading omits extra top spacing; subsequent headings add top spacing and bottom divider gap.
  Application heading_rhythm_app([]() -> View {
    return ScrollView(Markdown("# First Heading\n\nBody paragraph\n\n## Second Heading\n\nTrailing paragraph"));
  }, {.window = {.initial_size = {640, 500}}, .show_debug_overlay = false});
  UiTest rhythm_ui(heading_rhythm_app);
  const auto h1 = rhythm_ui.Find(UiSelector::Text("First Heading")).One().bounds;
  const auto p1 = rhythm_ui.Find(UiSelector::Text("Body paragraph")).One().bounds;
  const auto h2 = rhythm_ui.Find(UiSelector::Text("Second Heading")).One().bounds;
  const auto p2 = rhythm_ui.Find(UiSelector::Text("Trailing paragraph")).One().bounds;
  CHECK(h1.y < 2.0F);
  // Gap before H2 includes block_spacing + heading_top_spacing[1], visibly larger than plain paragraph gap.
  const float h1_to_p1 = p1.y - (h1.y + h1.height);
  const float p1_to_h2 = h2.y - (p1.y + p1.height);
  CHECK(h1_to_p1 > 14.0F); // block_spacing (12) + heading_divider_spacing (6)
  CHECK(p1_to_h2 > 18.0F); // block_spacing (12) + heading_top_spacing[1] (10)
  CHECK(p2.y > h2.y + h2.height + 14.0F);

  // Compact hover style, blockquote_renderer decorator (preserving inner links), and table_renderer hook.
  quote_activated.clear();
  Application custom_hooks_app([]() -> View {
    return ScrollView(Markdown(
        "### function `foo`\n\n> Quoted **rich** [ref](../quote.md)\n\n| K | V |\n|---|---|\n| x | y |",
        {
          .style = MarkdownStyle::CompactFromTheme(UseTheme()),
          .blockquote_renderer = [](View content, const MarkdownNode&) -> View {
            return Column{
              Text("Quote badge"),
              std::move(content),
            }.Key("custom-quote");
          },
          .table_renderer = [](const MarkdownNode& table) -> View {
            return Text("custom table: " + PlainText(table)).Key("custom-table");
          },
        }).On<MarkdownEvents::LinkActivated>([](const MarkdownLinkActivation& event) {
          quote_activated = event.destination;
        }));
  }, {.window = {.initial_size = {480, 400}}, .show_debug_overlay = false});
  UiTest hooks_ui(custom_hooks_app);
  CHECK(hooks_ui.Find(UiSelector::Text("function foo")).Exists());
  CHECK(hooks_ui.Find(UiSelector::Key("custom-quote")).Exists());
  CHECK(hooks_ui.Find(UiSelector::Text("Quote badge")).Exists());
  CHECK(hooks_ui.Find(UiSelector::Key("custom-table")).Exists());
  hooks_ui.FindSemantics(UiSemanticSelector::AllOf(
      UiSemanticSelector::Role(SemanticRole::Link),
      UiSemanticSelector::Label("ref"))).PerformSemanticAction({SemanticActionKind::Activate, {}});
  CHECK(quote_activated == "../quote.md");

  Application mapped_app(MappedMarkdown);
  UiTest mapped_ui(mapped_app);
  CHECK(decorated_spoiler && decorated_code);
#endif
}); }
