#include "app.h"
#include "samples.h"

#include <huxerui/markdown.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <sstream>

namespace markdown_preview {
using namespace huxerui;
using namespace huxerui::markdown;

TextEditingValue SourceValue(const std::string& source) {
  auto value = TextEditingValue::FromText(source);
  value.selection = {0, 0};
  return value;
}

View CodeCard(const MarkdownNode& code, const ThemeSpec& theme) {
  std::vector<View> lines;
  std::istringstream input(code.text);
  std::string line;
  unsigned number = 1;
  while (std::getline(input, line)) {
    lines.push_back(Row{
      Text(std::to_string(number++)).Style({Font::Monospace(13), theme.colors.on_surface_variant})
          .With(Frame{.width = 28.0F}),
      Text(line.empty() ? " " : line).Style({Font::Monospace(14), theme.colors.on_surface}).With(Grow{}),
    }.With(Spacing(12.0F)));
  }
  return Column{
    Text(code.language.empty() ? "plain text" : code.language).With(Foreground{theme.colors.primary}),
    Column(std::move(lines)).With(Spacing(4.0F), CrossAlign(CrossAxisAlignment::Stretch)),
  }.With(Padding(16.0F), Spacing(12.0F), Background{theme.colors.surface_container_highest},
         Border(theme.colors.outline, 1.0F), CornerRadius(10.0F)).Key("custom-code");
}

View LocalImage(const MarkdownNode& image, const ThemeSpec& theme) {
  if (image.destination != "demo:landscape")
    return Text(PlainText(image)).With(Foreground{theme.colors.on_surface_variant});
  return Column{
    Canvas([theme](PaintContext& paint, Size size) {
      paint.DrawRect({0, 0, size.width, size.height}, theme.colors.primary_container, CornerRadii{10});
      paint.DrawCircle({size.width * 0.72F, size.height * 0.3F}, 30.0F, theme.colors.primary);
      paint.DrawRect({size.width * 0.08F, size.height * 0.65F, size.width * 0.84F, size.height * 0.26F},
                     theme.colors.secondary, CornerRadii{20});
      paint.DrawRect({size.width * 0.2F, size.height * 0.5F, size.width * 0.42F, size.height * 0.3F},
                     theme.colors.on_primary_container, CornerRadii{30});
    }).With(Frame{.height = 160.0F}).Key("custom-image"),
    Text(PlainText(image)).With(Foreground{theme.colors.on_surface_variant}),
  }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch));
}

View MathSourceCard(const MarkdownNode& math, const ThemeSpec& theme) {
  return Column{
    Text("LaTeX Source · Custom Math Renderer").With(Foreground{theme.colors.primary}),
    Text(math.text).Style({Font::Monospace(16), theme.colors.on_surface}),
  }.With(Padding(16.0F), Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch),
         Background{theme.colors.surface_container_highest}, Border(theme.colors.outline, 1.0F))
      .Key("custom-math");
}

View Panel(std::string title, View content, const ThemeSpec& theme) {
  return Column{
    Text(std::move(title)).Style({Font::System(16).WithWeight(FontWeight::SemiBold), theme.colors.on_surface}),
    std::move(content).With(Grow{}),
  }.With(Padding(16.0F), Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch),
         Background{theme.colors.surface}, Border(theme.colors.outline, 0.5F), CornerRadius(12.0F));
}

struct PreviewSession {
  MarkdownParseSession parser{DemoParseOptions()};
  TaskHandle pending;
  std::uint64_t request = 0;
  bool scheduled = false;
  std::string latest_source;
  TaskHandle replay;
  std::uint64_t replay_request = 0;

  void CancelReplay() {
    replay.Cancel();
    ++replay_request;
  }

  void CancelPending() {
    pending.Cancel();
    ++request;
    scheduled = false;
    latest_source.clear();
  }
};

std::string DescribeParse(const MarkdownParseStats& stats) {
  const char* mode = stats.mode == MarkdownParseMode::Incremental ? "Incremental" :
      stats.mode == MarkdownParseMode::Full ? "Full" : "Unchanged";
  return std::string(mode) + " · Reparsed " + std::to_string(stats.parsed_bytes) +
      " bytes · Reused " + std::to_string(stats.reused_blocks) + "/" + std::to_string(stats.total_blocks) + " blocks";
}

void PublishPreview(const std::shared_ptr<PreviewSession>& session, const std::string& source,
                    State<MarkdownDocument> document, State<MarkdownParseStats> stats, State<std::string> message) {
  try {
    document = session->parser.Update(source);
    stats = session->parser.LastParseStats();
    message = "Preview updated: " + std::to_string(source.size()) + " bytes";
  } catch (const std::exception& error) {
    message = std::string("Parse error: ") + error.what();
  }
}

void RequestPreview(const std::shared_ptr<PreviewSession>& session, TaskScope tasks, std::string source,
                    State<MarkdownDocument> document, State<MarkdownParseStats> stats,
                    State<std::string> message, bool immediate = false) {
  if (immediate) {
    session->CancelPending();
    PublishPreview(session, source, document, stats, message);
    return;
  }
  // Keep the existing deadline during key repeat; publish the newest input at
  // the end of this window instead of waiting indefinitely for typing to stop.
  session->latest_source = std::move(source);
  if (session->scheduled) return;
  session->scheduled = true;
  const auto request = session->request;
  message = "Scheduling live preview...";
  session->pending = tasks.Launch([=]() -> Task<void> {
    co_await Delay(std::chrono::milliseconds(120));
    if (session->request != request) co_return;
    session->scheduled = false;
    auto latest = std::move(session->latest_source);
    PublishPreview(session, latest, document, stats, message);
  });
}

void StopReplay(const std::shared_ptr<PreviewSession>& session, State<bool> streaming) {
  session->CancelReplay();
  streaming = false;
}

void StartReplay(const std::shared_ptr<PreviewSession>& session, TaskScope tasks, std::string source,
                 State<TextEditingValue> editor, State<MarkdownDocument> document,
                 State<MarkdownParseStats> stats, State<std::string> message, State<bool> streaming) {
  session->CancelPending();
  StopReplay(session, streaming);
  const auto request = session->replay_request;
  editor = SourceValue("");
  document = MarkdownDocument{};
  stats = MarkdownParseStats{};
  streaming = true;
  message = "Streaming replay...";
  session->replay = tasks.Launch([=]() mutable -> Task<void> {
    MarkdownStream stream(DemoParseOptions());
    try {
      for (std::size_t offset = 0; offset < source.size();) {
        co_await Delay(std::chrono::milliseconds(40));
        if (session->replay_request != request) co_return;
        const auto count = std::min<std::size_t>(48, source.size() - offset);
        document = stream.Append(std::string_view(source).substr(offset, count));
        offset += count;
        stats = stream.LastParseStats();
        editor = SourceValue(std::string(stream.Source()));
        message = "Streaming: " + std::to_string(offset) + "/" + std::to_string(source.size()) + " bytes";
      }
      document = stream.Finish();
      message = "Streaming complete";
    } catch (const std::exception& error) {
      message = std::string("Streaming error: ") + error.what();
    }
    streaming = false;
  });
}

View App() {
  static const auto initial_document = ParseMarkdown(Samples()[0].source, DemoParseOptions());
  auto selected = UseState(std::size_t{0});
  auto dark = UseState(false);
  auto show_source = UseState(true);
  auto custom = UseState(false);
  auto live = UseState(true);
  auto virtualized = UseState(false);
  auto compact_style = UseState(false);
  auto streaming = UseState(false);
  auto session = UseState(std::make_shared<PreviewSession>());
  auto tasks = UseTaskScope();
  auto editor = UseState(SourceValue(Samples()[0].source));
  auto document = UseState(initial_document);
  auto document_version = UseState(std::uint64_t{0});
  auto stats = UseState(MarkdownParseStats{});
  auto message = UseState(std::string("Live preview is on; edits update automatically."));
  Lifecycle([=]() mutable {
    session.Get()->parser.Update(Samples()[0].source);
    stats = session.Get()->parser.LastParseStats();
    return [session] { session.Get()->CancelPending(); session.Get()->CancelReplay(); };
  });

  return MaterialTheme(dark ? MaterialDarkThemeSpec() : MaterialLightThemeSpec(), Scope([=] {
    const auto theme = UseTheme();
    const bool compact = UseViewportClass() == ViewportClass::Compact;
    std::vector<View> samples;
    for (std::size_t i = 0; i < Samples().size(); ++i) {
      samples.push_back(Chip(Samples()[i].name, selected == i)
          .OnChanged([=](bool) mutable {
            StopReplay(session, streaming);
            selected = i;
            editor = SourceValue(Samples()[i].source);
            RequestPreview(session, tasks, Samples()[i].source, document, stats, message, true);
            ++document_version;
            custom = i == 3 || i == 6;
            message = "Loaded: " + Samples()[i].name;
          }).Key("sample-" + std::to_string(i)));
    }
    MarkdownOptions options;
    if (compact_style) options.style = MarkdownStyle::CompactFromTheme(theme);
    if (custom) {
      options.code_block_renderer = [theme](const MarkdownNode& code) { return CodeCard(code, theme); };
      options.standalone_image_renderer = [theme](const MarkdownNode& image) { return LocalImage(image, theme); };
      options.standalone_math_renderer = [theme](const MarkdownNode& math) { return MathSourceCard(math, theme); };
    }

    View rendered = virtualized ? VirtualizedMarkdown(document, std::move(options))
                                : Markdown(document, std::move(options));
    rendered = std::move(rendered)
        .On<MarkdownEvents::LinkActivated>([message](const MarkdownLinkActivation& event) mutable {
          message = "Link: " + event.destination;
        })
        .On<MarkdownEvents::WikiLinkActivated>([message](const MarkdownWikiLinkActivation& event) mutable {
          message = "Wiki: " + event.target;
        })
        .On<MarkdownEvents::FootnoteActivated>([message](const MarkdownFootnoteActivation& event) mutable {
          message = "Footnote: " + event.label + " · " + std::to_string(event.number) +
              " · ref " + std::to_string(event.reference);
        });
    if (!virtualized) rendered = ScrollView(std::move(rendered));
    View preview = Panel("Preview", std::move(rendered)
        .With(ScrollBar{}).Key("preview-scroll"), theme)
        .Key(document_version.Get());
    View body = std::move(preview);
    if (show_source) {
      View source = Panel("Markdown Source", TextField(editor)
          .LineLimits(TextFieldLineLimits::MultiLine(1))
          .VerticalAlign(TextVerticalAlign::Top)
          .OnChanged([=](const TextEditingValue& next) mutable {
            const bool changed = next.text != editor->text;
            editor = next;
            if (!changed) return;
            StopReplay(session, streaming);
            if (live) RequestPreview(session, tasks, next.text, document, stats, message);
            else session.Get()->CancelPending();
          })
          .Key("source-editor"), theme);
      body = compact ? View(Column{std::move(source).With(Grow{}), std::move(body).With(Grow{})}
                                   .With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch)))
                     : View(Row{std::move(source).With(Grow{0.9F}), std::move(body).With(Grow{1.3F})}
                                .With(Spacing(16.0F), CrossAlign(CrossAxisAlignment::Stretch)));
    }

    return Column{
      Row{
        Text("Markdown Playground").Style({Font::System(compact ? 22.0F : 28.0F).WithWeight(FontWeight::Bold), theme.colors.on_surface})
            .With(Grow{}),
        Button(dark ? "Light Theme" : "Dark Theme")
            .OnClick([dark]() mutable { dark = !dark; }).Key("theme-toggle"),
      }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Center)),
      Text("Native HuxerUI Markdown · Live preview, streaming, virtualization, and custom renderers")
          .With(Foreground{theme.colors.on_surface_variant}),
      Flow(std::move(samples)).With(Spacing(8.0F)),
      Flow{
        Button("Render").OnClick([=]() mutable {
          StopReplay(session, streaming);
          RequestPreview(session, tasks, editor->text, document, stats, message, true);
        }).Key("render"),
        Button("Reset Sample").OnClick([=]() mutable {
          StopReplay(session, streaming);
          editor = SourceValue(Samples()[selected].source);
          RequestPreview(session, tasks, Samples()[selected].source, document, stats, message, true);
          ++document_version;
          message = "Reset current sample";
        }).Key("reset"),
        Button(show_source ? "Hide Source" : "Show Source")
            .OnClick([show_source]() mutable { show_source = !show_source; }).Key("source-toggle"),
        Checkbox("Custom Renderers", custom)
            .OnChanged([custom](bool enabled) mutable { custom = enabled; }).Key("custom-toggle"),
        Checkbox("Live Preview", live).OnChanged([=](bool enabled) mutable {
          live = enabled;
          if (enabled) RequestPreview(session, tasks, editor->text, document, stats, message);
          else { session.Get()->CancelPending(); message = "Live preview paused; click Render to update."; }
        }).Key("live-toggle"),
        Checkbox("Virtualized", virtualized).OnChanged([virtualized](bool enabled) mutable {
          virtualized = enabled;
        }).Key("virtual-toggle"),
        Checkbox("Compact Style", compact_style).OnChanged([compact_style](bool enabled) mutable {
          compact_style = enabled;
        }).Key("compact-toggle"),
        Button(streaming ? "Stop Stream" : "Stream Replay").OnClick([=]() mutable {
          if (streaming) {
            StopReplay(session, streaming);
            message = "Streaming stopped";
          } else {
            StartReplay(session, tasks, Samples()[selected].source,
                        editor, document, stats, message, streaming);
            ++document_version;
          }
        }).Key("stream-toggle"),
      }.With(Spacing(8.0F)),
      std::move(body).With(Grow{}),
      Text(message).With(Foreground{theme.colors.on_surface_variant}).Key("status"),
      Text(DescribeParse(stats)).With(Foreground{theme.colors.on_surface_variant}).Key("parse-stats"),
    }.With(Padding(compact ? 12.0F : 24.0F), Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch),
           Background{theme.colors.background});
  }));
}

} // namespace markdown_preview

const huxerui::Application application{
  markdown_preview::App,
  {.window = {.title = "HuxerUI Markdown Playground", .initial_size = {1180.0F, 820.0F}}, .show_debug_overlay = false},
};
