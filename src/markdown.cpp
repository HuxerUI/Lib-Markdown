#include <huxerui/markdown.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "inline.h"

namespace huxerui::markdown {
namespace {

Color WithAlpha(Color color, float alpha) noexcept {
  color.alpha = std::clamp(alpha, 0.0F, 1.0F);
  return color;
}

Color ContrastingForeground(Color fill) noexcept {
  const float luma = 0.2126F * fill.red + 0.7152F * fill.green + 0.0722F * fill.blue;
  return luma > 0.55F ? Color::Rgb(15, 23, 42) : Color::White();
}

void ApplyInlineStyle(NodeKind kind, const MarkdownStyle& theme, float base_font_size, TextSpanStyle& style) {
  switch (kind) {
  case NodeKind::Strong: style.font_weight = FontWeight::Bold; break;
  case NodeKind::Emphasis: style.font_slant = FontSlant::Italic; break;
  case NodeKind::Strikethrough:
    style.decoration = style.decoration.value_or(TextDecoration::None) | TextDecoration::StrikeThrough;
    break;
  case NodeKind::Underline:
  case NodeKind::Insertion:
    style.decoration = style.decoration.value_or(TextDecoration::None) | TextDecoration::Underline;
    break;
  case NodeKind::Highlight:
    style.foreground = theme.highlight_foreground;
    style.background = TextSpanBackground{
        .color = theme.highlight_background,
        .corner_radius = 2.0F,
        .outset = EdgeInsets::Symmetric(1.5F, 0.5F),
    };
    break;
  case NodeKind::Code:
  case NodeKind::InlineMath:
  case NodeKind::DisplayMath:
    style.font_family = theme.code.font.Family();
    style.font_size = base_font_size * theme.inline_code_font_scale;
    if (!style.foreground) style.foreground = theme.inline_code_foreground;
    style.background = theme.inline_code_background;
    break;
  case NodeKind::Link:
  case NodeKind::WikiLink:
  case NodeKind::FootnoteReference:
    style.foreground = theme.link;
    style.decoration = style.decoration.value_or(TextDecoration::None) | TextDecoration::Underline;
    break;
  default: break;
  }
}

bool AllowsLinkDestination(std::string_view destination, const MarkdownLinkPolicy& policy) {
  return policy ? policy(destination) : IsDefaultLinkAllowed(destination);
}

struct InlineBuilder {
  const MarkdownStyle& theme;
  const MarkdownLinkPolicy& policy;
  float base_font_size = 16.0F;
  std::string text;
  std::vector<TextStyleRange> styles;
  std::vector<TextLinkRange> links;
  std::vector<detail::OriginalLink> originals;
  std::vector<MarkdownSourceSegment> source_segments;
  TextOffset length = 0;
  const std::set<unsigned>* revealed_spoilers = nullptr;
  bool collect_source = false;
  unsigned spoiler_index = 0;
  unsigned concealed_depth = 0;

  void Append(const std::string& value, const TextSpanStyle& style,
              std::span<const MarkdownSourceSegment> segments = {}) {
    if (value.empty()) return;
    if (collect_source) {
      for (auto segment : segments) {
        segment.text_begin += text.size();
        segment.text_end += text.size();
        source_segments.push_back(segment);
      }
    }
    const auto begin = length;
    length += AttributedText(value).Length();
    text += value;
    auto resolved = style;
    if (concealed_depth) {
      resolved.foreground = theme.spoiler_cover;
      resolved.background = TextSpanBackground{
          .color = theme.spoiler_cover,
          .corner_radius = 3.0F,
          .outset = EdgeInsets::Symmetric(1.5F, 0.5F),
      };
    }
    styles.push_back({{begin, length}, resolved});
  }

  void Visit(const MarkdownNode& node, TextSpanStyle style = {}) {
    switch (node.kind) {
    case NodeKind::Spoiler: {
      const auto index = ++spoiler_index;
      const auto begin = length;
      const bool concealed = !revealed_spoilers || !revealed_spoilers->contains(index);
      const bool outer = concealed_depth == 0;
      if (concealed) ++concealed_depth;
      Append(node.text, style, node.source_segments);
      for (const auto& child : node.children) Visit(child, style);
      if (concealed) --concealed_depth;
      if (concealed && outer && length > begin) {
        links.push_back({{begin, length}, Uri("huxerui-markdown:spoiler-" + std::to_string(index))});
        originals.push_back({.range = {begin, length}, .kind = NodeKind::Spoiler, .spoiler_index = index});
      }
      return;
    }
    case NodeKind::Image:
      style.foreground = theme.muted;
      if (collect_source) {
        const auto alt = PlainTextWithSource(node);
        Append(alt.text, style, alt.source_segments);
      } else Append(PlainText(node), style);
      return;
    case NodeKind::WikiLink:
    case NodeKind::FootnoteReference:
    case NodeKind::Link: {
      const bool allowed = !concealed_depth &&
          (node.kind != NodeKind::Link || AllowsLinkDestination(node.destination, policy));
      const auto begin = length;
      if (allowed) ApplyInlineStyle(node.kind, theme, base_font_size, style);
      Append(node.text, style, node.source_segments);
      for (const auto& child : node.children) Visit(child, style);
      if (allowed && length > begin) {
        auto uri = node.kind == NodeKind::Link ? Uri::Parse(node.destination) : std::optional<Uri>{};
        // Uri requires an absolute ASCII URI. Keep relative/Unicode originals
        // separately and use an inert identity for the text interaction.
        if (!uri) uri = Uri("huxerui-markdown:link-" + std::to_string(originals.size()));
        links.push_back({{begin, length}, std::move(*uri)});
        originals.push_back({{begin, length}, node.destination, node.kind,
                             node.footnote_number, node.footnote_label, node.footnote_reference});
      }
      return;
    }
    default: ApplyInlineStyle(node.kind, theme, base_font_size, style); break;
    }
    Append(node.text, style, node.source_segments);
    for (const auto& child : node.children) Visit(child, style);
  }
};

void ValidateStyle(const MarkdownStyle& theme) {
  for (const auto size : theme.heading_sizes)
    if (!std::isfinite(size) || size <= 0)
      throw std::invalid_argument("Markdown heading sizes must be positive and finite");
  for (const auto top : theme.heading_top_spacing)
    if (!std::isfinite(top) || top < 0)
      throw std::invalid_argument("Markdown heading_top_spacing must be nonnegative and finite");
  if (!std::isfinite(theme.inline_code_font_scale) || theme.inline_code_font_scale <= 0)
    throw std::invalid_argument("Markdown inline_code_font_scale must be positive and finite");
  const auto& bg = theme.inline_code_background;
  for (const auto value : {bg.border_width, bg.corner_radius, bg.outset.top, bg.outset.right,
                           bg.outset.bottom, bg.outset.left})
    if (!std::isfinite(value) || value < 0)
      throw std::invalid_argument("Markdown inline_code_background metrics must be nonnegative and finite");
  for (const auto value : {theme.block_spacing, theme.list_spacing, theme.indent, theme.code_padding,
                           theme.corner_radius, theme.quote_bar_width, theme.heading_divider_spacing,
                           theme.table_cell_padding_horizontal, theme.table_cell_padding_vertical,
                           theme.blank_line_height})
    if (!std::isfinite(value) || value < 0)
      throw std::invalid_argument("Markdown dimensions must be nonnegative and finite");
  if (theme.table_column_sizing != MarkdownTableColumnSizing::Auto &&
      theme.table_column_sizing != MarkdownTableColumnSizing::Fixed)
    throw std::invalid_argument("Invalid Markdown table_column_sizing");
  if (!std::isfinite(theme.table_cell_width) || theme.table_cell_width <= 0)
    throw std::invalid_argument("Markdown table_cell_width must be positive and finite");
  if (!std::isfinite(theme.table_min_cell_width) || theme.table_min_cell_width <= 0 ||
      !std::isfinite(theme.table_max_cell_width) || theme.table_max_cell_width <= 0 ||
      theme.table_min_cell_width > theme.table_max_cell_width)
    throw std::invalid_argument("Markdown table min/max cell widths must be positive, finite, and ordered");
}

float BlockGap(const MarkdownNode& before, const MarkdownNode& after, float spacing) {
  return before.kind == NodeKind::BlankLines || after.kind == NodeKind::BlankLines ? 0.0F : spacing;
}

View BlockColumn(std::vector<View> blocks, const std::vector<MarkdownNode>& nodes, float spacing) {
  const bool explicit_blanks = std::any_of(nodes.begin(), nodes.end(),
      [](const MarkdownNode& node) { return node.kind == NodeKind::BlankLines; });
  if (!explicit_blanks)
    return Column(std::move(blocks)).With(Spacing(spacing), CrossAlign(CrossAxisAlignment::Stretch));
  std::vector<View> children;
  for (std::size_t i = 0; i < blocks.size(); ++i) {
    if (i) {
      const auto gap = BlockGap(nodes[i - 1], nodes[i], spacing);
      if (gap > 0) children.push_back(Column(std::vector<View>{}).With(Frame{.height = gap}));
    }
    children.push_back(std::move(blocks[i]));
  }
  return Column(std::move(children)).With(CrossAlign(CrossAxisAlignment::Stretch));
}

bool HasBlankLines(const MarkdownNode& node) {
  if (node.kind == NodeKind::BlankLines) return true;
  return std::any_of(node.children.begin(), node.children.end(), HasBlankLines);
}

bool HasSpoilers(const MarkdownNode& node) {
  return node.kind == NodeKind::Spoiler || std::any_of(node.children.begin(), node.children.end(), HasSpoilers);
}

View TaskCheckbox(bool checked, const MarkdownStyle& theme, float marker_width) {
  const float font_size = theme.body.font.Size();
  const float line_height = std::max(font_size * 1.25F, theme.body.line_height.TargetHeight(font_size));
  const float side = std::clamp(font_size * 0.92F, 12.0F, 16.0F);
  const Color accent = theme.link;
  const Color check_color = ContrastingForeground(accent);
  const Color unchecked_border = WithAlpha(theme.muted, 0.75F);
  return Canvas([checked, side, accent, check_color, unchecked_border](PaintContext& paint, Size size) {
    const Rect box{
        std::max(0.0F, size.width - side),
        std::max(0.0F, (size.height - side) * 0.5F),
        side,
        side,
    };
    const CornerRadii corners{side * 0.24F};
    if (checked) {
      paint.DrawRect(box, accent, corners);
      const StrokeStyle stroke{.width = std::max(1.5F, side * 0.13F), .cap = StrokeCap::Round};
      const Point p0{box.x + side * 0.24F, box.y + side * 0.52F};
      const Point p1{box.x + side * 0.43F, box.y + side * 0.70F};
      const Point p2{box.x + side * 0.77F, box.y + side * 0.33F};
      paint.DrawLine(p0, p1, check_color, stroke);
      paint.DrawLine(p1, p2, check_color, stroke);
    } else {
      paint.DrawBorder(box, unchecked_border, StrokeStyle{.width = 1.25F}, corners);
    }
  }).With(
      Frame{.width = marker_width, .height = line_height},
      Semantics{
          .role = SemanticRole::Checkbox,
          .checked = checked ? SemanticCheckedState::Checked : SemanticCheckedState::Unchecked,
          .read_only = true,
      });
}

class Renderer {
public:
  Renderer(const MarkdownOptions& options, MarkdownStyle theme, EventEmitter events,
           const std::unordered_map<const MarkdownNode*, TextBlockId>* selection = nullptr,
           bool interactive = true, unsigned list_depth = 0, TextMeasurer* measurer = nullptr)
      : options_(options), theme_(std::move(theme)), events_(std::move(events)), selection_(selection),
        interactive_(interactive), list_depth_(list_depth), measurer_(measurer) {}

  View RenderBlock(const MarkdownNode& node, bool is_leading = false) const { return Block(node, is_leading); }
  View RenderInline(const MarkdownNode& node, TextStyle style, TextAlign alignment) const {
    return Paragraph(node, std::move(style), alignment);
  }

  View Blocks(const MarkdownNode& parent, float spacing) const {
    std::vector<View> children;
    children.reserve(parent.children.size());
    for (std::size_t i = 0; i < parent.children.size(); ++i) {
      const bool leading = i == 0 || parent.children[i - 1].kind == NodeKind::BlankLines;
      children.push_back(Block(parent.children[i], leading));
    }
    return BlockColumn(std::move(children), parent.children, spacing);
  }

private:
  Text BindSelection(Text text, const MarkdownNode& node) const {
    if (selection_) return std::move(text).SelectionBlock(selection_->at(&node));
    return text;
  }

  View Paragraph(const MarkdownNode& node, TextStyle style, TextAlign alignment = TextAlign::Leading) const {
    if (node.kind == NodeKind::Paragraph && node.children.size() == 1) {
      const auto& child = node.children.front();
      if (options_.standalone_image_renderer && child.kind == NodeKind::Image)
        return options_.standalone_image_renderer(child);
      if (options_.standalone_math_renderer && (child.kind == NodeKind::InlineMath || child.kind == NodeKind::DisplayMath))
        return options_.standalone_math_renderer(child);
    }
    const float base_font_size = style.font.Size();
    if (HasSpoilers(node)) {
      const auto selection_id = selection_ ? std::optional<TextBlockId>{selection_->at(&node)} : std::nullopt;
      return Scope([owned = node, style, alignment, theme = theme_, policy = options_.link_policy, decorate = options_.decorate_text,
                    events = events_, interactive = interactive_, selection_id, base_font_size]() -> View {
        auto revealed = UseState(std::set<unsigned>{});
        auto previous = UseState(owned);
        if (previous != owned) { previous = owned; revealed = std::set<unsigned>{}; }
        auto content = detail::BuildInline(owned, theme, policy, &revealed.Get(), static_cast<bool>(decorate), base_font_size);
        auto attributed = content.text;
        if (!interactive) {
          const auto ranges = attributed.StyleRanges();
          attributed = AttributedText::FromRanges(attributed.PlainText(), {ranges.begin(), ranges.end()});
        }
        auto text = Text(attributed).Style(style).Align(alignment);
        if (selection_id) text = std::move(text).SelectionBlock(*selection_id);
        auto view = std::move(text).On<TextEvents::LinkActivated>([revealed, events, links = std::move(content.links)](const TextLinkActivation& event) mutable {
          for (const auto& link : links) {
            if (link.range != event.range) continue;
            if (link.kind == NodeKind::Spoiler) {
              auto next = revealed.Get(); next.insert(link.spoiler_index); revealed = std::move(next);
            } else if (link.kind == NodeKind::WikiLink) events.Emit<MarkdownEvents::WikiLinkActivated>(MarkdownWikiLinkActivation{link.destination});
            else if (link.kind == NodeKind::FootnoteReference)
              events.Emit<MarkdownEvents::FootnoteActivated>(MarkdownFootnoteActivation{link.footnote_number, link.footnote_label, link.footnote_reference});
            else events.Emit<MarkdownEvents::LinkActivated>(MarkdownLinkActivation{link.destination});
            return;
          }
        });
        if (decorate) return decorate(std::move(view), owned, attributed, style, alignment, content.source_segments);
        return view;
      });
    }
    auto inline_text = detail::BuildInline(node, theme_, options_.link_policy, nullptr,
                                           static_cast<bool>(options_.decorate_text), base_font_size);
    if (!interactive_) {
      const auto styles = inline_text.text.StyleRanges();
      inline_text.text = AttributedText::FromRanges(inline_text.text.PlainText(), {styles.begin(), styles.end()});
      auto view = Text(inline_text.text).Style(style).Align(alignment);
      if (options_.decorate_text) return options_.decorate_text(std::move(view), node, inline_text.text, style, alignment, inline_text.source_segments);
      return view;
    }
    auto view = BindSelection(Text(inline_text.text).Style(style).Align(alignment), node)
        .On<TextEvents::LinkActivated>([events = events_, links = std::move(inline_text.links)](const TextLinkActivation& event) {
          for (const auto& link : links) {
            if (link.range == event.range) {
              if (link.kind == NodeKind::WikiLink) {
                events.Emit<MarkdownEvents::WikiLinkActivated>(MarkdownWikiLinkActivation{link.destination});
              } else if (link.kind == NodeKind::FootnoteReference) {
                events.Emit<MarkdownEvents::FootnoteActivated>(MarkdownFootnoteActivation{
                    link.footnote_number, link.footnote_label, link.footnote_reference});
              } else {
                events.Emit<MarkdownEvents::LinkActivated>(MarkdownLinkActivation{link.destination});
              }
              return;
            }
          }
        });
    if (options_.decorate_text) return options_.decorate_text(std::move(view), node, inline_text.text, style, alignment, inline_text.source_segments);
    return view;
  }

  View List(const MarkdownNode& node) const {
    const bool ordered = node.kind == NodeKind::OrderedList;
    float marker_width = theme_.indent;
    if (ordered && !node.children.empty()) {
      const auto max_number = static_cast<std::uint64_t>(node.list_start) + node.children.size() - 1;
      const auto digits = std::to_string(max_number).size();
      marker_width = std::max(marker_width, static_cast<float>(digits + 1) * theme_.body.font.Size() * 0.62F);
    }
    const char* bullet = list_depth_ == 0 ? "\xE2\x80\xA2" : (list_depth_ == 1 ? "\xE2\x97\xA6" : "\xE2\x96\xAA");
    TextStyle marker_style = theme_.body;
    marker_style.foreground = theme_.muted;
    const Renderer nested(options_, theme_, events_, selection_, interactive_, list_depth_ + 1, measurer_);
    std::vector<View> rows;
    rows.reserve(node.children.size());
    std::uint64_t number = node.list_start;
    for (const auto& item : node.children) {
      View marker = item.task_checked
          ? TaskCheckbox(*item.task_checked, theme_, marker_width)
          : Text(ordered ? std::to_string(number) + "." : std::string(bullet))
                .Style(marker_style)
                .Align(TextAlign::Trailing)
                .With(Frame{.width = marker_width});
      ++number;
      auto content = nested.Blocks(item, node.tight ? theme_.list_spacing : theme_.block_spacing);
      rows.push_back(Row{
        std::move(marker),
        std::move(content).With(Grow{}),
      }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Start)));
    }
    return Column(std::move(rows)).With(Spacing(theme_.list_spacing), CrossAlign(CrossAxisAlignment::Stretch));
  }

  std::vector<float> ResolveTableColumnWidths(const std::vector<const MarkdownNode*>& all_rows,
                                              std::size_t col_count) const {
    if (theme_.table_column_sizing == MarkdownTableColumnSizing::Fixed || !measurer_)
      return std::vector<float>(col_count, theme_.table_cell_width);
    std::vector<float> widths(col_count, theme_.table_min_cell_width);
    const float horizontal_padding = theme_.table_cell_padding_horizontal * 2.0F + 6.0F;
    for (const auto* row : all_rows) {
      for (std::size_t col = 0; col < row->children.size() && col < col_count; ++col) {
        const auto& cell = row->children[col];
        const std::string text = PlainText(cell);
        if (text.empty()) continue;
        auto style = theme_.body;
        if (cell.kind == NodeKind::TableHeaderCell) style.font = style.font.WithWeight(FontWeight::Bold);
        const auto metrics = measurer_->MeasureText(
            text, style, std::numeric_limits<float>::infinity(), {.wrap = TextWrap::NoWrap});
        const float needed = std::clamp(std::ceil(metrics.size.width + horizontal_padding),
                                        theme_.table_min_cell_width, theme_.table_max_cell_width);
        widths[col] = std::max(widths[col], needed);
      }
    }
    return widths;
  }

  View Table(const MarkdownNode& node) const {
    if (options_.table_renderer) return options_.table_renderer(node);
    std::vector<const MarkdownNode*> all_rows;
    std::size_t col_count = 0;
    for (const auto& section : node.children) {
      for (const auto& row : section.children) {
        all_rows.push_back(&row);
        col_count = std::max(col_count, row.children.size());
      }
    }
    if (all_rows.empty() || col_count == 0) return Column(std::vector<View>{});
    const auto col_widths = ResolveTableColumnWidths(all_rows, col_count);
    const auto cell_padding = EdgeInsets::Symmetric(theme_.table_cell_padding_horizontal,
                                                    theme_.table_cell_padding_vertical);
    std::vector<View> rows;
    rows.reserve(all_rows.size());
    for (std::size_t r = 0; r < all_rows.size(); ++r) {
      const auto& row = *all_rows[r];
      const bool header_row = !row.children.empty() && row.children.front().kind == NodeKind::TableHeaderCell;
      std::vector<View> cells;
      cells.reserve(col_count);
      for (std::size_t c = 0; c < col_count; ++c) {
        View cell_view = Column(std::vector<View>{});
        bool header = header_row;
        if (c < row.children.size()) {
          const auto& cell = row.children[c];
          header = cell.kind == NodeKind::TableHeaderCell;
          auto style = theme_.body;
          if (header) style.font = style.font.WithWeight(FontWeight::Bold);
          auto alignment = TextAlign::Leading;
          if (cell.alignment == CellAlignment::Center) alignment = TextAlign::Center;
          if (cell.alignment == CellAlignment::Right) alignment = TextAlign::Trailing;
          cell_view = Paragraph(cell, std::move(style), alignment);
        }
        View wrapped = Column{std::move(cell_view)}.With(
            Frame{.width = col_widths[c]},
            Padding(cell_padding),
            CrossAlign(CrossAxisAlignment::Stretch));
        if (header) wrapped = std::move(wrapped).With(Background{theme_.table_header_background});
        if (c + 1 < col_count) wrapped = std::move(wrapped).With(Border::Right(theme_.border, 1.0F));
        cells.push_back(std::move(wrapped));
      }
      View row_view = Row(std::move(cells)).With(CrossAlign(CrossAxisAlignment::Stretch));
      if (r + 1 < all_rows.size()) row_view = std::move(row_view).With(Border::Bottom(theme_.border, 1.0F));
      rows.push_back(std::move(row_view));
    }
    View table = Column(std::move(rows)).With(
        CrossAlign(CrossAxisAlignment::Start),
        Border(theme_.border, 1.0F),
        CornerRadius(theme_.corner_radius),
        ClipChildren());
    return ScrollView(std::move(table)).ScrollAxis(Axis::Horizontal);
  }

  View Block(const MarkdownNode& node, bool is_leading = false) const {
    switch (node.kind) {
    case NodeKind::Heading: {
      auto style = theme_.body;
      const auto level = std::clamp(node.heading_level, 1U, 6U);
      style.font = style.font.WithSize(theme_.heading_sizes[level - 1]).WithWeight(FontWeight::Bold);
      style.line_height = theme_.heading_line_height;
      View view = Paragraph(node, std::move(style));
      const float top = is_leading ? 0.0F : theme_.heading_top_spacing[level - 1];
      const bool divider = level <= theme_.heading_divider_levels;
      if (top > 0.0F || divider) {
        const EdgeInsets pad{.top = top, .bottom = divider ? theme_.heading_divider_spacing : 0.0F};
        View wrapped = Column{std::move(view)}.With(Padding(pad), CrossAlign(CrossAxisAlignment::Stretch));
        if (divider) wrapped = std::move(wrapped).With(Border::Bottom(theme_.border, 1.0F));
        return wrapped;
      }
      return view;
    }
    case NodeKind::Paragraph: return Paragraph(node, theme_.body);
    case NodeKind::BlankLines: {
      const auto height = static_cast<float>(node.blank_line_count) * theme_.blank_line_height;
      if (!std::isfinite(height)) throw std::invalid_argument("Markdown blank line extent overflow");
      return Column(std::vector<View>{}).With(Frame{.height = height});
    }
    case NodeKind::CodeBlock: {
      if (options_.code_block_renderer) return options_.code_block_renderer(node);
      const auto text = AttributedText(node.text);
      auto view = BindSelection(Text(text).Style(theme_.code), node)
          .With(Padding(theme_.code_padding), Background{theme_.code_background},
                Border(theme_.border, 1.0F), CornerRadius(theme_.corner_radius));
      if (options_.decorate_text)
        return options_.decorate_text(std::move(view), node, text, theme_.code, TextAlign::Leading, node.source_segments);
      return view;
    }
    case NodeKind::BlockQuote: {
      auto quote_theme = theme_;
      quote_theme.body.foreground = theme_.quote_foreground;
      View content = Renderer(options_, std::move(quote_theme), events_, selection_, interactive_, list_depth_, measurer_)
                         .Blocks(node, theme_.block_spacing);
      if (options_.blockquote_renderer) return options_.blockquote_renderer(std::move(content), node);
      const float radius = theme_.corner_radius;
      const float left_radius = std::min(radius, 2.0F);
      const float left_padding = theme_.quote_bar_width + 12.0F;
      View wrapped = std::move(content).With(
          Padding(EdgeInsets{8.0F, 12.0F, 8.0F, left_padding}),
          Background{theme_.quote_background},
          CornerRadius(left_radius, radius, radius, left_radius));
      if (theme_.quote_bar_width > 0.0F)
        wrapped = std::move(wrapped).With(Border::Left(theme_.quote_bar, theme_.quote_bar_width));
      return wrapped;
    }
    case NodeKind::Admonition: {
      if (options_.admonition_renderer) return options_.admonition_renderer(node);
      const char* label = "Note";
      switch (node.admonition_kind) {
      case AdmonitionKind::Tip: label = "Tip"; break;
      case AdmonitionKind::Important: label = "Important"; break;
      case AdmonitionKind::Warning: label = "Warning"; break;
      case AdmonitionKind::Caution: label = "Caution"; break;
      default: break;
      }
      const float radius = theme_.corner_radius;
      const float left_radius = std::min(radius, 2.0F);
      const float bar_width = std::max(theme_.quote_bar_width, 3.0F);
      return Column{
        Text(label).Style({theme_.body.font.WithWeight(FontWeight::SemiBold), theme_.admonition_foreground}),
        Blocks(node, theme_.block_spacing),
      }.With(Padding(EdgeInsets{theme_.code_padding * 0.85F, theme_.code_padding,
                                theme_.code_padding * 0.85F, bar_width + theme_.code_padding}),
             Spacing(theme_.list_spacing), CrossAlign(CrossAxisAlignment::Stretch),
             Background{theme_.admonition_background},
             Border::Left(theme_.admonition_foreground, bar_width),
             CornerRadius(left_radius, radius, radius, left_radius));
    }
    case NodeKind::FootnoteSection:
      return Column{
        Column(std::vector<View>{}).With(Frame{.height = 1.0F}, Background{theme_.border}),
        Blocks(node, theme_.block_spacing),
      }.With(Spacing(theme_.block_spacing), CrossAlign(CrossAxisAlignment::Stretch));
    case NodeKind::FootnoteDefinition:
      return Row{
        Text("[" + std::to_string(node.footnote_number) + "]").Style({theme_.body.font, theme_.muted}),
        Blocks(node, theme_.block_spacing).With(Grow{}),
      }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Start));
    case NodeKind::UnorderedList:
    case NodeKind::OrderedList: return List(node);
    case NodeKind::ThematicBreak:
      return Column(std::vector<View>{}).With(Frame{.height = 1.0F}, Background{theme_.border});
    case NodeKind::Table: return Table(node);
    case NodeKind::Document:
    case NodeKind::ListItem: return Blocks(node, theme_.block_spacing);
    default: return Paragraph(node, theme_.body);
    }
  }

  const MarkdownOptions& options_;
  MarkdownStyle theme_;
  EventEmitter events_;
  const std::unordered_map<const MarkdownNode*, TextBlockId>* selection_;
  bool interactive_;
  unsigned list_depth_;
  TextMeasurer* measurer_;
};

// Owned block records avoid retaining an entire historical AST for each reused
// block. Text bodies and records are shared between logical selection snapshots.
struct VirtualBlock {
  MarkdownNode node;
  std::uint64_t id;
  std::unordered_map<const MarkdownNode*, TextBlockId> bindings;
  std::vector<TextBlockId> ids;
  std::vector<TextSelectionBlock> paragraphs;

  VirtualBlock(const MarkdownNode& value, std::uint64_t& next_id)
      : node(value), id(++next_id) {
    Collect(node, next_id);
  }

  void Collect(const MarkdownNode& value, std::uint64_t& next_id) {
    if (value.kind == NodeKind::BlankLines) {
      if (!paragraphs.empty()) paragraphs.back().separator.append(value.blank_line_count, '\n');
      return;
    }
    switch (value.kind) {
    case NodeKind::Paragraph:
    case NodeKind::Heading:
    case NodeKind::TableCell:
    case NodeKind::TableHeaderCell:
    case NodeKind::CodeBlock: {
      const auto text_id = ++next_id;
      bindings.emplace(&value, text_id);
      ids.push_back(text_id);
      paragraphs.push_back({AttributedText(PlainText(value)), "\n"});
      return;
    }
    default:
      for (const auto& child : value.children) Collect(child, next_id);
    }
  }
};

class VirtualSnapshot final : public TextSelectionSource {
public:
  MarkdownDocument document;
  std::vector<std::shared_ptr<const VirtualBlock>> blocks;

  VirtualSnapshot(MarkdownDocument value, const std::shared_ptr<const VirtualSnapshot>& previous,
                  std::uint64_t& next_id) : document(std::move(value)) {
    const auto& nodes = document.Root().children;
    blocks.resize(nodes.size());
    std::size_t prefix = 0, suffix = 0;
    if (previous) {
      const auto& old = previous->blocks;
      while (prefix < nodes.size() && prefix < old.size() && old[prefix]->node == nodes[prefix]) {
        blocks[prefix] = old[prefix];
        ++prefix;
      }
      while (suffix < nodes.size() - prefix && suffix < old.size() - prefix &&
             old[old.size() - suffix - 1]->node == nodes[nodes.size() - suffix - 1]) {
        blocks[nodes.size() - suffix - 1] = old[old.size() - suffix - 1];
        ++suffix;
      }
    }
    for (auto i = prefix; i < nodes.size() - suffix; ++i)
      blocks[i] = std::make_shared<const VirtualBlock>(nodes[i], next_id);
    for (const auto& block : blocks) {
      if (block->node.kind == NodeKind::BlankLines && !positions_.empty())
        positions_.back().separator.append(block->node.blank_line_count, '\n');
      for (std::size_t i = 0; i < block->ids.size(); ++i) {
        indexes_.emplace(block->ids[i], positions_.size());
        positions_.push_back({block, i, block->paragraphs[i].separator});
      }
    }
  }

  std::size_t Count() const noexcept override { return positions_.size(); }
  TextBlockId IdAt(std::size_t index) const override {
    const auto& position = positions_.at(index);
    return position.block->ids[position.paragraph];
  }
  std::optional<std::size_t> IndexOf(TextBlockId id) const override {
    const auto found = indexes_.find(id);
    return found == indexes_.end() ? std::nullopt : std::optional<std::size_t>(found->second);
  }
  TextSelectionBlock BlockAt(std::size_t index) const override {
    const auto& position = positions_.at(index);
    return {position.block->paragraphs[position.paragraph].text, position.separator};
  }

private:
  struct Position {
    std::shared_ptr<const VirtualBlock> block;
    std::size_t paragraph;
    std::string separator;
  };
  std::vector<Position> positions_;
  std::unordered_map<TextBlockId, std::size_t> indexes_;
};

struct VirtualState {
  std::shared_ptr<const VirtualSnapshot> snapshot;
  std::uint64_t next_id = 0;
};

} // namespace

namespace detail {
InlineResult BuildInline(const MarkdownNode& node, const MarkdownStyle& theme,
                         const MarkdownLinkPolicy& policy, const std::set<unsigned>* revealed_spoilers,
                         bool collect_source, float base_font_size) {
  const float effective_size = base_font_size > 0.0F ? base_font_size : theme.body.font.Size();
  InlineBuilder builder{
      .theme = theme,
      .policy = policy,
      .base_font_size = effective_size,
      .revealed_spoilers = revealed_spoilers,
      .collect_source = collect_source,
  };
  builder.Visit(node);
  return {AttributedText::FromRanges(std::move(builder.text), std::move(builder.styles), std::move(builder.links)),
          std::move(builder.originals), std::move(builder.source_segments)};
}

} // namespace detail

MarkdownStyle MarkdownStyle::FromTheme(const ThemeSpec& theme) {
  const bool dark = theme.brightness == ThemeBrightness::Dark;
  const Color ink = theme.colors.on_surface;
  const float scale = theme.typography.body_large / 16.0F;
  MarkdownStyle result;
  result.body = {Font::FromFamily(theme.typography.family, theme.typography.body_large), ink,
                 TextDecoration::None, LineHeight::Multiple(1.55F)};
  result.code = {Font::Monospace(theme.typography.body_medium), ink,
                 TextDecoration::None, LineHeight::Multiple(1.45F)};
  result.heading_line_height = LineHeight::Multiple(1.25F);
  result.link = theme.colors.primary;
  result.muted = theme.colors.on_surface_variant;
  result.code_background = WithAlpha(ink, dark ? 0.055F : 0.040F);
  result.inline_code_foreground = ink;
  result.inline_code_background = {
      .color = WithAlpha(ink, dark ? 0.095F : 0.060F),
      .border_color = WithAlpha(ink, dark ? 0.14F : 0.10F),
      .border_width = 0.5F,
      .corner_radius = 4.0F,
      .outset = EdgeInsets::Symmetric(2.5F, 1.0F),
  };
  result.inline_code_font_scale = theme.typography.body_large > 0.0F
      ? std::clamp(theme.typography.body_medium / theme.typography.body_large, 0.75F, 1.0F)
      : 0.875F;
  result.quote_background = WithAlpha(ink, dark ? 0.035F : 0.026F);
  result.quote_foreground = theme.colors.on_surface_variant;
  result.quote_bar = WithAlpha(ink, dark ? 0.28F : 0.24F);
  result.quote_bar_width = 3.0F;
  result.table_header_background = WithAlpha(ink, dark ? 0.065F : 0.045F);
  result.border = WithAlpha(ink, dark ? 0.16F : 0.14F);
  result.highlight_foreground = theme.colors.on_primary_container;
  result.highlight_background = theme.colors.primary_container;
  result.spoiler_cover = theme.colors.on_surface_variant;
  result.admonition_foreground = theme.colors.primary;
  result.admonition_background = WithAlpha(theme.colors.primary, dark ? 0.10F : 0.055F);
  result.blank_line_height = theme.typography.body_large * 1.25F;
  for (auto& size : result.heading_sizes) size *= scale;
  for (auto& top : result.heading_top_spacing) top *= scale;
  return result;
}

MarkdownStyle MarkdownStyle::CompactFromTheme(const ThemeSpec& theme) {
  const float scale = theme.typography.body_large / 16.0F;
  const float body_size = 12.5F * scale;
  const float code_size = 11.5F * scale;
  MarkdownStyle result = FromTheme(theme);
  result.body = {Font::FromFamily(theme.typography.family, body_size), theme.colors.on_surface,
                 TextDecoration::None, LineHeight::Multiple(1.42F)};
  result.code = {Font::Monospace(code_size), theme.colors.on_surface,
                 TextDecoration::None, LineHeight::Multiple(1.35F)};
  result.heading_line_height = LineHeight::Multiple(1.22F);
  result.inline_code_background.corner_radius = 3.0F;
  result.inline_code_background.outset = EdgeInsets::Symmetric(2.0F, 0.5F);
  result.inline_code_font_scale = code_size / body_size;
  result.quote_bar_width = 2.5F;
  result.heading_sizes = {15.0F * scale, 14.0F * scale, 13.0F * scale,
                          12.5F * scale, 12.0F * scale, 11.5F * scale};
  result.heading_top_spacing = {4.0F * scale, 3.0F * scale, 2.0F * scale, 0.0F, 0.0F, 0.0F};
  result.heading_divider_levels = 0;
  result.heading_divider_spacing = 4.0F;
  result.block_spacing = 6.0F;
  result.list_spacing = 3.0F;
  result.indent = 16.0F;
  result.code_padding = 8.0F;
  result.corner_radius = 5.0F;
  result.table_cell_width = 136.0F;
  result.table_min_cell_width = 56.0F;
  result.table_max_cell_width = 180.0F;
  result.table_cell_padding_horizontal = 8.0F;
  result.table_cell_padding_vertical = 5.0F;
  result.blank_line_height = 8.0F;
  return result;
}

View Markdown(std::string_view source, MarkdownOptions options) {
  auto document = ParseMarkdown(source);
  return Markdown(std::move(document), std::move(options));
}

View Markdown(MarkdownDocument document, MarkdownOptions options) {
  if (options.style) ValidateStyle(*options.style);
  return Scope([document = std::move(document), options = std::move(options)] {
    const auto theme = options.style ? *options.style : MarkdownStyle::FromTheme(UseTheme());
    ValidateStyle(theme);
    const auto events = UseEvents();
    TextMeasurer* measurer = nullptr;
    try {
      measurer = &UseTextMeasurer();
    } catch (const std::logic_error&) {}
    // Explicit blank nodes have no Text endpoint. Supply logical separators so
    // selection/copy preserves their interior newlines in ordinary views as well.
    if (options.selectable && HasBlankLines(document.Root())) {
      auto state = UseState(std::make_shared<VirtualState>()).Get();
      if (!state->snapshot || state->snapshot->document != document)
        state->snapshot = std::make_shared<const VirtualSnapshot>(document, state->snapshot, state->next_id);
      const auto snapshot = state->snapshot;
      std::vector<View> children;
      children.reserve(snapshot->blocks.size());
      for (std::size_t i = 0; i < snapshot->blocks.size(); ++i) {
        const bool leading = i == 0 || snapshot->blocks[i - 1]->node.kind == NodeKind::BlankLines;
        const auto& block = snapshot->blocks[i];
        children.push_back(Renderer(options, theme, events, &block->bindings, true, 0, measurer)
                               .RenderBlock(block->node, leading));
      }
      return View(SelectionArea(BlockColumn(std::move(children), document.Root().children, theme.block_spacing)).Source(snapshot));
    }
    auto content = Renderer(options, theme, events, nullptr, true, 0, measurer).Blocks(document.Root(), theme.block_spacing);
    if (options.selectable) return View(SelectionArea(std::move(content)));
    return content;
  });
}

View VirtualizedMarkdown(std::string_view source, MarkdownOptions options,
                         MarkdownVirtualizationOptions virtualization) {
  return VirtualizedMarkdown(ParseMarkdown(source), std::move(options), std::move(virtualization));
}

View VirtualizedMarkdown(MarkdownDocument document, MarkdownOptions options,
                         MarkdownVirtualizationOptions virtualization) {
  if (options.style) ValidateStyle(*options.style);
  if (!std::isfinite(virtualization.estimated_block_extent) || virtualization.estimated_block_extent <= 0 ||
      !std::isfinite(virtualization.cache_extent) || virtualization.cache_extent < 0)
    throw std::invalid_argument("Invalid Markdown virtualization extents");
  return Scope([document = std::move(document), options = std::move(options), virtualization] {
    const auto theme = options.style ? *options.style : MarkdownStyle::FromTheme(UseTheme());
    ValidateStyle(theme);
    auto state = UseState(std::make_shared<VirtualState>()).Get();
    if (!state->snapshot || state->snapshot->document != document)
      state->snapshot = std::make_shared<const VirtualSnapshot>(document, state->snapshot, state->next_id);
    const auto snapshot = state->snapshot;
    const auto events = UseEvents();
    auto list = VirtualList(snapshot->blocks.size(), [snapshot, options, theme, events](std::size_t index) -> View {
      const auto& block = snapshot->blocks[index];
      const bool leading = index == 0 || snapshot->blocks[index - 1]->node.kind == NodeKind::BlankLines;
      // Deferred item composition is essential: only realized rows build Text and
      // invoke render callbacks, even if the SDK inspects all item keys.
      // SDK measured extents ignore zero. A subpixel floor lets empty/collapsed
      // rows replace their old estimate instead of retaining an obsolete gap.
      return Scope([block, options, theme, events, leading] {
        TextMeasurer* measurer = nullptr;
        try {
          measurer = &UseTextMeasurer();
        } catch (const std::logic_error&) {}
        return Renderer(options, theme, events, options.selectable ? &block->bindings : nullptr, true, 0, measurer)
            .RenderBlock(block->node, leading);
      }).With(Frame{.min_height = 0.001F}, Padding(EdgeInsets{0, 0, index + 1 < snapshot->blocks.size() ?
          BlockGap(block->node, snapshot->blocks[index + 1]->node, theme.block_spacing) : 0, 0}))
        .Key(block->id);
    }).EstimatedItemExtent(virtualization.estimated_block_extent).CacheExtent(virtualization.cache_extent);
    if (virtualization.scroll_controller) list = std::move(list).Controller(*virtualization.scroll_controller);
    if (options.selectable) return View(SelectionArea(std::move(list)).Source(snapshot));
    return View(std::move(list));
  });
}

} // namespace huxerui::markdown
