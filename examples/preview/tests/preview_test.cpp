#include "../src/app.h"
#include "../src/samples.h"
#include "../../../tests/test.h"
#include <huxerui/markdown.h>
#include <huxerui/testing/ui_test.h>
#include <chrono>

using namespace huxerui;
using namespace huxerui::testing;

class PreviewResources final : public PlatformResources {
public:
  explicit PreviewResources(std::string root) : root_(std::move(root)) {}
  ResourceConfiguration Configuration() const override { return {}; }
  std::optional<InputStream> OpenRead(std::string_view path) override {
    auto result = File(root_ + "/" + std::string(path)).OpenRead();
    if (!result.Succeeded()) return std::nullopt;
    return std::move(result).Value();
  }
private:
  std::string root_;
};

int main(int argc, char** argv) { return Run([&] {
  CHECK(argc == 2);
  for (const auto& sample : markdown_preview::Samples())
    CHECK(!markdown::ParseMarkdown(sample.source, markdown_preview::DemoParseOptions()).Root().children.empty());

  UiTest ui(application, {.viewport = {1180, 820}, .resource_provider = std::make_shared<PreviewResources>(argv[1])});
  const auto advance = [&](std::chrono::milliseconds duration) {
    ui.Pump(duration);
    ui.Pump(); // Deliver the continuation queued by an expired virtual timer.
  };
  const auto preview = [&] { return ui.Find(UiSelector::Key("preview-scroll")); };
  const auto replace = [&](std::string text) {
    auto source = ui.Find(UiSelector::Key("source-editor"));
    source.Tap();
    source.ReplaceText(std::move(text));
  };
  CHECK(preview().Find(UiSelector::Text("Hello, Markdown")).Exists());
  CHECK(ui.Find(UiSelector::Key("source-editor")).Exists());
  ui.Find(UiSelector::Key("sample-1")).Tap();
  CHECK(preview().Find(UiSelector::Text("Lists & Tables")).Exists());
  ui.Find(UiSelector::Key("sample-3")).Tap();
  CHECK(preview().Find(UiSelector::Key("custom-code")).Exists());
  CHECK(preview().Find(UiSelector::Key("custom-image")).Exists());
  ui.Find(UiSelector::Key("custom-toggle")).Tap();
  CHECK(!preview().Find(UiSelector::Key("custom-code")).Exists());
  CHECK(!preview().Find(UiSelector::Key("custom-image")).Exists());
  ui.Find(UiSelector::Key("sample-4")).Tap();
  CHECK(preview().Find(UiSelector::Text("Section 20")).Exists());
  CHECK(preview().ScrollUntil(UiSelector::Text("Section 20"), {.step = {0, 400}, .maximum_steps = 40}).One().in_viewport);
  ui.Find(UiSelector::Key("sample-0")).Tap();
  CHECK(preview().Find(UiSelector::Text("Hello, Markdown")).One().in_viewport);
  auto editor = ui.Find(UiSelector::Key("source-editor"));
  editor.Tap();
  editor.ReplaceText("# Edited Heading\n\n[Click me](../guide.md)");
  // Typing alone publishes a new snapshot after the coalescing window.
  CHECK(preview().Find(UiSelector::Text("Hello, Markdown")).Exists());
  advance(std::chrono::milliseconds(121));
  CHECK(preview().Find(UiSelector::Text("Edited Heading")).Exists());
  const auto link = preview().Find(UiSelector::Text("Click me")).One().bounds;
  ui.TapAt({link.x + 4, link.y + link.height / 2});
  CHECK(ui.Find(UiSelector::Key("status")).One().text == "Link: ../guide.md");
  ui.Find(UiSelector::Key("theme-toggle")).Tap();
  CHECK(ui.Find(UiSelector::Text("Light Theme")).Exists());
  CHECK(preview().Find(UiSelector::Text("Edited Heading")).Exists());
  ui.Find(UiSelector::Key("compact-toggle")).Tap();
  CHECK(preview().Find(UiSelector::Text("Edited Heading")).Exists());
  ui.Find(UiSelector::Key("compact-toggle")).Tap();
  ui.Find(UiSelector::Key("source-toggle")).Tap();
  CHECK(!ui.Find(UiSelector::Key("source-editor")).Exists());
  ui.Find(UiSelector::Key("source-toggle")).Tap();
  CHECK(ui.Find(UiSelector::Key("source-editor")).One().value == "# Edited Heading\n\n[Click me](../guide.md)");
  replace("# Stale Input\n");
  advance(std::chrono::milliseconds(60));
  replace("# Latest Input\n");
  advance(std::chrono::milliseconds(61));
  CHECK(preview().Find(UiSelector::Text("Latest Input")).Exists());
  CHECK(!preview().Find(UiSelector::Text("Stale Input")).Exists());
  advance(std::chrono::milliseconds(60));
  CHECK(preview().Find(UiSelector::Text("Latest Input")).Exists());
  const auto unchanged_status = ui.Find(UiSelector::Key("status")).One().text;
  ui.Find(UiSelector::Key("source-editor")).SetSelection({0, 0});
  advance(std::chrono::milliseconds(200));
  CHECK(ui.Find(UiSelector::Key("status")).One().text == unchanged_status);
  replace("# Repeated Input\n\nstart");
  std::string repeated = "start";
  for (int i = 0; i < 12; ++i) {
    // Simulate held-key text repeat faster than the preview interval, without
    // a pause: each 120 ms window must publish the latest text seen so far.
    ui.Find(UiSelector::Key("source-editor")).EnterText("x");
    repeated += "x";
    advance(std::chrono::milliseconds(30));
    if (i % 4 == 3) CHECK(preview().Find(UiSelector::Text(repeated)).Exists());
  }
  ui.Find(UiSelector::Key("source-editor")).EnterText("tail");
  advance(std::chrono::milliseconds(119));
  CHECK(preview().Find(UiSelector::Text(repeated)).Exists());
  advance(std::chrono::milliseconds(2));
  CHECK(preview().Find(UiSelector::Text(repeated + "tail")).Exists());
  replace("# Cancel Pending On Pause\n");
  ui.Find(UiSelector::Key("live-toggle")).Tap();
  replace("# Manual Preview\n");
  advance(std::chrono::milliseconds(200));
  CHECK(preview().Find(UiSelector::Text(repeated + "tail")).Exists());
  ui.Find(UiSelector::Key("render")).Tap();
  CHECK(preview().Find(UiSelector::Text("Manual Preview")).Exists());
  replace("# Resumed Live\n");
  ui.Find(UiSelector::Key("live-toggle")).Tap();
  advance(std::chrono::milliseconds(121));
  CHECK(preview().Find(UiSelector::Text("Resumed Live")).Exists());
  replace("# Continue On Theme Switch\n");
  ui.Find(UiSelector::Key("theme-toggle")).Tap();
  ui.Find(UiSelector::Key("source-toggle")).Tap();
  advance(std::chrono::milliseconds(121));
  CHECK(preview().Find(UiSelector::Text("Continue On Theme Switch")).Exists());
  ui.Find(UiSelector::Key("source-toggle")).Tap();
  replace("# Pending Before Reset\n");
  ui.Find(UiSelector::Key("reset")).Tap();
  advance(std::chrono::milliseconds(200));
  CHECK(preview().Find(UiSelector::Text("Hello, Markdown")).Exists());
  CHECK(!preview().Find(UiSelector::Text("Pending Before Reset")).Exists());
  ui.Find(UiSelector::Key("sample-4")).Tap();
  CHECK(preview().ScrollUntil(UiSelector::Text("Section 20"), {.step = {0, 400}, .maximum_steps = 40}).One().in_viewport);
  replace(markdown_preview::Samples()[4].source + "\nAppended incremental tail.\n");
  advance(std::chrono::milliseconds(121));
  CHECK(preview().Find(UiSelector::Text("Section 20")).One().in_viewport);
  CHECK(ui.Find(UiSelector::Key("parse-stats")).One().text.value_or("").starts_with("Incremental"));
  replace("# Pending Before Sample Switch\n");
  ui.Find(UiSelector::Key("sample-0")).Tap();
  advance(std::chrono::milliseconds(200));
  CHECK(preview().Find(UiSelector::Text("Hello, Markdown")).One().in_viewport);
  ui.Find(UiSelector::Key("virtual-toggle")).Tap();
  ui.Find(UiSelector::Key("sample-4")).Tap();
  CHECK(!preview().Find(UiSelector::Text("Section 20")).Exists());
  CHECK(preview().ScrollUntil(UiSelector::Text("Section 20"), {.step = {0, 400}, .maximum_steps = 40}).One().in_viewport);
  replace(markdown_preview::Samples()[4].source + "\nVirtualized tail edit.\n");
  advance(std::chrono::milliseconds(121));
  CHECK(preview().Find(UiSelector::Text("Section 20")).One().in_viewport);
  ui.Find(UiSelector::Key("sample-0")).Tap();
  ui.Find(UiSelector::Key("stream-toggle")).Tap();
  CHECK(ui.Find(UiSelector::Text("Stop Stream")).Exists());
  CHECK(ui.Find(UiSelector::Key("source-editor")).One().value == "");
  advance(std::chrono::milliseconds(41));
  const auto partial = ui.Find(UiSelector::Key("source-editor")).One().value.value_or("");
  CHECK(!partial.empty() && partial.size() < markdown_preview::Samples()[0].source.size());
  ui.Find(UiSelector::Key("stream-toggle")).Tap();
  advance(std::chrono::milliseconds(200));
  CHECK(ui.Find(UiSelector::Key("source-editor")).One().value == partial);
  CHECK(ui.Find(UiSelector::Text("Stream Replay")).Exists());
  ui.Find(UiSelector::Key("stream-toggle")).Tap();
  for (std::size_t i = 0; i < (markdown_preview::Samples()[0].source.size() + 47) / 48; ++i)
    advance(std::chrono::milliseconds(41));
  CHECK(ui.Find(UiSelector::Key("source-editor")).One().value == markdown_preview::Samples()[0].source);
  CHECK(ui.Find(UiSelector::Key("status")).One().text == "Streaming complete");
  CHECK(preview().Find(UiSelector::Text("Hello, Markdown")).One().in_viewport);
  ui.Find(UiSelector::Key("stream-toggle")).Tap();
  advance(std::chrono::milliseconds(41));
  replace("# Stop Stream On Edit\n");
  advance(std::chrono::milliseconds(200));
  CHECK(preview().Find(UiSelector::Text("Stop Stream On Edit")).Exists());
  CHECK(ui.Find(UiSelector::Text("Stream Replay")).Exists());
  ui.Find(UiSelector::Key("stream-toggle")).Tap();
  ui.Find(UiSelector::Key("sample-1")).Tap();
  advance(std::chrono::milliseconds(200));
  CHECK(preview().Find(UiSelector::Text("Lists & Tables")).Exists());
  CHECK(ui.Find(UiSelector::Key("source-editor")).One().value == markdown_preview::Samples()[1].source);
  ui.Find(UiSelector::Key("sample-5")).Tap();
  CHECK(preview().Find(UiSelector::Text("MD4C Extensions")).Exists());
  ui.FindSemantics(UiSemanticSelector::AllOf(UiSemanticSelector::Role(SemanticRole::Link),
      UiSemanticSelector::Label("Project Docs"))).PerformSemanticAction({SemanticActionKind::Activate, {}});
  CHECK(ui.Find(UiSelector::Key("status")).One().text == "Wiki: docs/getting-started");
  ui.Find(UiSelector::Key("virtual-toggle")).Tap();
  CHECK(preview().Find(UiSelector::Text("Warning")).Exists());
  ui.FindSemantics(UiSemanticSelector::AllOf(UiSemanticSelector::Role(SemanticRole::Link),
      UiSemanticSelector::Label("[2]"))).PerformSemanticAction({SemanticActionKind::Activate, {}});
  CHECK(ui.Find(UiSelector::Key("status")).One().text == "Footnote: second · 2 · ref 1");
  ui.Find(UiSelector::Key("stream-toggle")).Tap();
  for (std::size_t i = 0; i < (markdown_preview::Samples()[5].source.size() + 47) / 48; ++i)
    advance(std::chrono::milliseconds(41));
  CHECK(ui.Find(UiSelector::Key("source-editor")).One().value == markdown_preview::Samples()[5].source);
  CHECK(ui.Find(UiSelector::Key("status")).One().text == "Streaming complete");
  CHECK(preview().Find(UiSelector::Text("Warning")).Exists());
  ui.Find(UiSelector::Key("sample-6")).Tap();
  CHECK(preview().Find(UiSelector::Key("custom-math")).Exists());
  ui.Find(UiSelector::Key("custom-toggle")).Tap();
  CHECK(!preview().Find(UiSelector::Key("custom-math")).Exists());
  CHECK(preview().Find(UiSelector::Text("\\frac{a}{b}")).Exists());
  ui.SetWindowMetrics({.viewport = {480, 820}});
  ui.Pump();
  const auto source_bounds = ui.Find(UiSelector::Key("source-editor")).One().bounds;
  const auto preview_bounds = preview().One().bounds;
  CHECK(preview_bounds.y > source_bounds.y);
  CHECK(preview_bounds.x < 480 && preview_bounds.width <= 480);
}); }
