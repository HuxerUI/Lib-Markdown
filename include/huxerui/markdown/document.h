#pragma once

/// @file
/// @brief Pure C++20 CommonMark and GFM Markdown parser, AST, incremental session, and UTF-8 stream API.
///
/// Include <huxerui/markdown/document.h> for parser-only usage without HuxerUI UI dependencies.
/// Use ParseMarkdown() for one-shot parsing, MarkdownParseSession for incremental edits, or MarkdownStream for
/// arbitrary byte-chunk input.

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace huxerui::markdown {

/// Syntax node kinds produced by the Markdown parser.
///
/// Numeric values are not a stable serialization ABI; rebuild consumers when the enum changes.
enum class NodeKind {
  /// Root container for a parsed Markdown document.
  Document,
  /// Block paragraph containing inline nodes.
  Paragraph,
  /// ATX or Setext heading with heading_level in [1, 6].
  Heading,
  /// Block quote container.
  BlockQuote,
  /// Bulleted list container.
  UnorderedList,
  /// Numbered list container starting at list_start.
  OrderedList,
  /// List item container, optionally carrying task_checked.
  ListItem,
  /// Horizontal rule separating blocks.
  ThematicBreak,
  /// Fenced or indented verbatim code block.
  CodeBlock,
  /// GFM table container.
  Table,
  /// Header section of a GFM table.
  TableHead,
  /// Body section of a GFM table.
  TableBody,
  /// Single row in a table header or body.
  TableRow,
  /// Header cell in a table row.
  TableHeaderCell,
  /// Data cell in a table row.
  TableCell,
  /// GitHub-style admonition container (note, tip, important, warning, caution).
  Admonition,
  /// Trailing document section containing referenced footnote definitions.
  FootnoteSection,
  /// Single referenced footnote definition block.
  FootnoteDefinition,
  /// Explicit run of separating blank lines reported when ParseOptions::preserve_blank_lines is enabled.
  BlankLines,
  /// Italic or emphasized inline span.
  Emphasis,
  /// Bold or strongly emphasized inline span.
  Strong,
  /// Struck-through inline span.
  Strikethrough,
  /// Underlined inline span.
  Underline,
  /// Highlighted inline span (`==text==`).
  Highlight,
  /// Inserted inline span (`++text++`).
  Insertion,
  /// Inline code span.
  Code,
  /// Inline hyperlink span with entity-decoded destination and title.
  Link,
  /// Wiki link span (`[[target|label]]`) with opaque application-owned destination.
  WikiLink,
  /// Inline reference to a footnote definition (`[^label]`).
  FootnoteReference,
  /// Inline LaTeX math literal (`$...$`), stored without delimiters.
  InlineMath,
  /// Display LaTeX math literal (`$$...$$`), stored without delimiters.
  DisplayMath,
  /// Concealed spoiler inline span (`||hidden||`).
  Spoiler,
  /// Image inline span with entity-decoded destination, title, and alt-text children.
  Image,
  /// Plain UTF-8 text leaf.
  Text,
};

/// Semantic category of an Admonition block.
enum class AdmonitionKind {
  /// General informational note (`[!NOTE]`).
  Note,
  /// Helpful tip or suggestion (`[!TIP]`).
  Tip,
  /// Essential requirement or key information (`[!IMPORTANT]`).
  Important,
  /// Caution about potential pitfalls (`[!WARNING]`).
  Warning,
  /// High-risk warning (`[!CAUTION]`).
  Caution,
};

/// Column text alignment declared by a GFM table delimiter row.
enum class CellAlignment {
  /// No explicit alignment; uses leading paragraph alignment.
  Default,
  /// Left-aligned column.
  Left,
  /// Center-aligned column.
  Center,
  /// Right-aligned column.
  Right,
};

/// Half-open UTF-8 byte range `[begin, end)` in the exact input used to produce a snapshot.
struct MarkdownSourceRange {
  /// Inclusive starting byte offset in the input snapshot.
  std::size_t begin = 0;
  /// Exclusive ending byte offset in the input snapshot.
  std::size_t end = 0;

  bool operator==(const MarkdownSourceRange&) const = default;
};

/// Maps a half-open UTF-8 interval in visible text to bytes in the source input.
///
/// Transformed segments (such as decoded HTML entities or collapsed whitespace) map as indivisible tokens.
struct MarkdownSourceSegment {
  /// Inclusive starting byte offset in the node's visible UTF-8 text.
  std::size_t text_begin = 0;
  /// Exclusive ending byte offset in the node's visible UTF-8 text.
  std::size_t text_end = 0;
  /// Inclusive starting byte offset in the source Markdown input.
  std::size_t source_begin = 0;
  /// Exclusive ending byte offset in the source Markdown input.
  std::size_t source_end = 0;
  /// Whether visible text differs from raw source bytes and maps as an indivisible token.
  bool transformed = false;

  bool operator==(const MarkdownSourceSegment&) const = default;
};

/// Owned UTF-8 Markdown syntax tree node.
///
/// Every node owns its strings and children; no node borrows the input string or parser callback storage.
struct MarkdownNode {
  /// Syntax category of this node.
  NodeKind kind = NodeKind::Text;
  /// UTF-8 literal for Text, Code, CodeBlock, FootnoteReference, and math bodies (without `$` delimiters).
  std::string text;
  /// Ordered child nodes.
  std::vector<MarkdownNode> children;
  /// Heading level in `[1, 6]` for Heading nodes; zero otherwise.
  unsigned heading_level = 0;
  /// Starting ordinal for OrderedList nodes; defaults to 1.
  unsigned list_start = 1;
  /// Whether list items omit blank-line paragraph separation.
  bool tight = false;
  /// Completion state for task ListItem nodes; empty for ordinary list items.
  std::optional<bool> task_checked;
  /// Entity-decoded link/image destination or opaque WikiLink target; never fetched or normalized automatically.
  std::string destination;
  /// Entity-decoded optional link or image title.
  std::string title;
  /// Complete entity-decoded code-fence info string; empty for indented code or non-code nodes.
  std::string fence_info;
  /// First whitespace-delimited token of fence_info; empty when no language was specified.
  std::string language;
  /// Declared column alignment for TableHeaderCell and TableCell nodes.
  CellAlignment alignment = CellAlignment::Default;
  /// Category for Admonition nodes.
  AdmonitionKind admonition_kind = AdmonitionKind::Note;
  /// 1-based ordinal assigned by first-reference order for FootnoteReference and FootnoteDefinition nodes.
  unsigned footnote_number = 0;
  /// Entity-decoded footnote label; not a source coordinate or globally stable identity.
  std::string footnote_label;
  /// 1-based ordinal among references to the same footnote definition (FootnoteReference only).
  unsigned footnote_reference = 0;
  /// Total number of references to this footnote in the parse (FootnoteDefinition only).
  unsigned footnote_reference_count = 0;
  /// Number of blank lines reported for BlankLines nodes; not a source byte offset.
  unsigned blank_line_count = 0;
  /// Ordered source mappings relative to text when ParseOptions::track_source_positions is enabled.
  std::vector<MarkdownSourceSegment> source_segments;

  bool operator==(const MarkdownNode&) const = default;
};

/// Controls how ordinary source line breaks (soft breaks) are converted into visible text.
///
/// Explicit hard breaks and newlines inside code blocks or code spans are unaffected.
enum class SoftBreakMode {
  /// Merge an ordinary source newline into a single space.
  Space,
  /// Preserve an ordinary source newline as a displayed line break (`\n`).
  LineBreak,
};

/// Configures bare-text autolink detection.
///
/// Explicit Markdown links and `<angle>` autolinks are parsed independently.
struct MarkdownAutolinkOptions {
  /// Recognize bare `http://` and `https://` URLs.
  bool urls = true;
  /// Recognize bare email addresses.
  bool emails = true;
  /// Recognize bare `www.` links without an explicit scheme prefix.
  bool www = true;

  bool operator==(const MarkdownAutolinkOptions&) const = default;
};

/// Synchronous parse configuration for ParseMarkdown(), MarkdownParseSession, and MarkdownStream.
///
/// Contains parsing options only; visual styling belongs in MarkdownOptions.
/// @code
/// auto options = ParseOptions::GitHub();
/// options.soft_break_mode = SoftBreakMode::LineBreak;
/// auto document = ParseMarkdown(source, options);
/// @endcode
struct ParseOptions {
  /// Enable GFM pipe tables.
  bool tables = true;
  /// Enable GFM `~~strikethrough~~` spans.
  bool strikethrough = true;
  /// Enable GFM `[ ]` / `[x]` task list markers.
  bool task_lists = true;
  /// Granular switches for bare-text URL, email, and `www.` autolinks.
  MarkdownAutolinkOptions autolinks;
  /// Enable `==highlight==` inline spans.
  bool highlight = false;
  /// Enable `++inserted++` inline spans.
  bool insertions = false;
  /// Enable `_underline_` spans (disables `_` and `__` for emphasis; use `*` and `**` instead).
  bool underline = false;
  /// Enable `[[target]]` and `[[target|label]]` Wiki link spans with opaque application-owned targets.
  bool wiki_links = false;
  /// Enable GitHub-style `> [!NOTE]`, `TIP`, `IMPORTANT`, `WARNING`, and `CAUTION` admonition blocks.
  bool admonitions = false;
  /// Enable `[^label]` footnote references and `[^label]:` definitions.
  bool footnotes = false;
  /// Recognize `$...$` and `$$...$$` as literal InlineMath and DisplayMath nodes without TeX typesetting.
  bool math = false;
  /// Emit BlankLines nodes for separating blank-line runs; does not promise lossless source round-tripping.
  bool preserve_blank_lines = false;
  /// Enable `||hidden text||` spoiler spans (visual concealment only, not data protection).
  bool spoilers = false;
  /// Collapse nontrivial ordinary whitespace runs into single spaces while keeping code and math literal.
  bool collapse_whitespace = false;
  /// Accept ATX headings without a space after `#` (for example `#heading`).
  bool permissive_atx_headings = false;
  /// Treat 4-space indented blocks as CodeBlock; when false, only fenced code blocks are recognized.
  bool indented_code_blocks = true;
  /// Conversion policy for ordinary source line breaks outside code blocks and explicit hard breaks.
  SoftBreakMode soft_break_mode = SoftBreakMode::Space;
  /// Positive UTF-8 input byte limit (default 8 MiB); exceeding it throws std::length_error.
  std::size_t max_input_bytes = 8 * 1024 * 1024;
  /// Positive syntax nesting limit in `[1, 512]` (default 128); exceeding it throws std::length_error.
  std::size_t max_nesting = 128;
  /// Record MarkdownSourceSegment mappings from visible text back to source byte ranges.
  bool track_source_positions = false;

  bool operator==(const ParseOptions&) const = default;

  /// Returns a CommonMark-only preset with optional GFM and bare autolink extensions disabled.
  ///
  /// Raw HTML remains literal text. Individual fields may still be modified afterward.
  static ParseOptions CommonMark();

  /// Returns a GitHub-dialect preset enabling tables, strikethrough, task lists, autolinks, admonitions, and footnotes.
  ///
  /// Raw HTML remains literal text. Individual fields may still be modified afterward.
  static ParseOptions GitHub();
};

/// Immutable, cheaply copied Markdown document snapshot.
///
/// Copies share immutable AST storage, and equality compares snapshot identity rather than deep tree content.
/// Safe to parse on a worker thread and pass to UI composition across recompositions.
/// @code
/// auto document = ParseMarkdown("# Hello\n\n**Native** Markdown.");
/// const MarkdownNode& root = document.Root();
/// std::string text = document.PlainText();
/// @endcode
class MarkdownDocument final {
public:
  /// Constructs a valid empty document containing an empty Document root.
  MarkdownDocument();
  MarkdownDocument(const MarkdownDocument&) = default;
  MarkdownDocument& operator=(const MarkdownDocument&) = default;
  /// Moves the handle while leaving the moved-from document valid and sharing the same snapshot.
  MarkdownDocument(MarkdownDocument&& other) noexcept : storage_(other.storage_) {}
  /// Move-assigns the handle while leaving the moved-from document valid and sharing the same snapshot.
  MarkdownDocument& operator=(MarkdownDocument&& other) noexcept {
    storage_ = other.storage_;
    return *this;
  }

  /// Borrows the document root node while at least one owner of this snapshot remains alive.
  /// @return Immutable root node with kind NodeKind::Document.
  const MarkdownNode& Root() const noexcept;

  /// Extracts visible UTF-8 plain text without Markdown markup.
  /// @return Owned UTF-8 string containing visible text and image alt text.
  std::string PlainText() const;

  /// Compares snapshot identity; separately parsed identical documents need not compare equal.
  bool operator==(const MarkdownDocument&) const noexcept = default;

private:
  struct Storage;
  explicit MarkdownDocument(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}
  std::shared_ptr<const Storage> storage_;
  friend MarkdownDocument ParseMarkdown(std::string_view, ParseOptions);
  friend class MarkdownParseSession;
};

/// Synchronously parses UTF-8 Markdown into an immutable document snapshot.
///
/// Raw HTML is preserved as literal text. May run on a worker thread; source storage need only survive this call.
/// @param source Complete valid UTF-8 Markdown source.
/// @param options Syntax extensions, limits, and source-tracking configuration.
/// @return Immutable MarkdownDocument owning all parsed text and nodes.
/// @throws std::invalid_argument If source contains invalid UTF-8 or options are invalid.
/// @throws std::length_error If input size or syntax nesting exceeds configured limits.
/// @throws std::runtime_error If the underlying parser reports a parse failure.
/// @code
/// auto doc = ParseMarkdown("# Title\n\nBody text.", ParseOptions::GitHub());
/// @endcode
MarkdownDocument ParseMarkdown(std::string_view source, ParseOptions options = {});

/// Strategy used by a MarkdownParseSession update to produce its latest snapshot.
enum class MarkdownParseMode {
  /// Input matched the previous source; zero bytes were reparsed and snapshot identity was preserved.
  Unchanged,
  /// Unchanged leading top-level blocks were reused and only the tail from a safe restart boundary was reparsed.
  Incremental,
  /// The entire document was reparsed from the beginning.
  Full,
};

/// Diagnostic metrics for the primary parse work of one MarkdownParseSession update.
///
/// Source validation, prefix comparison, and retained AST block copying are separate from parsed_bytes.
struct MarkdownParseStats {
  /// Parse strategy used for the update.
  MarkdownParseMode mode = MarkdownParseMode::Unchanged;
  /// Number of UTF-8 bytes passed to the parser for the primary document parse.
  std::size_t parsed_bytes = 0;
  /// Number of leading top-level blocks reused without reparsing.
  std::size_t reused_blocks = 0;
  /// Total number of top-level blocks in the resulting snapshot.
  std::size_t total_blocks = 0;

  bool operator==(const MarkdownParseStats&) const = default;
};

/// Single UTF-8 byte replacement applied to a MarkdownParseSession's current source.
///
/// Both start_byte and start_byte + removed_bytes must lie on Unicode scalar boundaries (do not pass UTF-16 offsets).
struct MarkdownEdit {
  /// Starting UTF-8 byte offset in the current source.
  std::size_t start_byte = 0;
  /// Number of UTF-8 bytes removed starting at start_byte.
  std::size_t removed_bytes = 0;
  /// Valid UTF-8 replacement text inserted at start_byte.
  std::string inserted_text;
};

/// Stateful synchronous incremental Markdown parser producing immutable snapshots.
///
/// Reuses an unchanged prefix at parser-confirmed top-level restart boundaries and reparses only the tail, falling
/// back to a full parse when potential reference/footnote definitions (`]:`) appear or no safe boundary exists.
/// Confine each session to one thread or externally serialize access; returned snapshots are independently shareable.
/// @code
/// MarkdownParseSession session;
/// auto doc = session.Update("# Title\n\nFirst paragraph.\n");
/// doc = session.ApplyEdit({.start_byte = session.Source().size(), .inserted_text = "\nSecond.\n"});
/// @endcode
class MarkdownParseSession final {
public:
  /// Constructs an empty session with fixed parse options.
  /// @param options Parse configuration validated immediately and retained for the lifetime of this session.
  /// @throws std::invalid_argument If options are invalid.
  explicit MarkdownParseSession(ParseOptions options = {});
  ~MarkdownParseSession();
  MarkdownParseSession(const MarkdownParseSession&) = delete;
  MarkdownParseSession& operator=(const MarkdownParseSession&) = delete;

  /// Replaces the session source with a complete UTF-8 string and publishes a new snapshot.
  ///
  /// Equal input preserves snapshot identity and parses zero bytes. Failures preserve the prior source, document,
  /// and statistics transactionally.
  /// @param source Complete valid UTF-8 Markdown source.
  /// @return Latest immutable document snapshot.
  /// @throws std::invalid_argument If source contains invalid UTF-8.
  /// @throws std::length_error If size or nesting limits are exceeded.
  MarkdownDocument Update(std::string_view source);

  /// Applies one UTF-8 byte edit against the current source and republishes the snapshot.
  ///
  /// Failures leave Source(), Document(), and LastParseStats() unchanged.
  /// @param edit UTF-8 byte replacement aligned to Unicode scalar boundaries.
  /// @return Latest immutable document snapshot.
  /// @throws std::out_of_range If edit bounds fall outside Source().
  /// @throws std::invalid_argument If edit splits a UTF-8 scalar or inserted_text is invalid UTF-8.
  /// @throws std::length_error If resulting size or nesting exceeds limits.
  MarkdownDocument ApplyEdit(const MarkdownEdit& edit);

  /// Appends complete valid UTF-8 text to the current source using incremental parsing.
  ///
  /// For arbitrary byte chunks that may split UTF-8 scalars, use MarkdownStream instead.
  /// @param text Complete valid UTF-8 text to append.
  /// @return Latest immutable document snapshot.
  MarkdownDocument Append(std::string_view text);

  /// Borrows the current committed UTF-8 source; invalidated by subsequent successful updates or destruction.
  std::string_view Source() const noexcept;

  /// Borrows the latest snapshot; copy the returned handle to retain it across updates or destruction.
  const MarkdownDocument& Document() const noexcept;

  /// Returns parse statistics for the latest successful update.
  MarkdownParseStats LastParseStats() const noexcept;

private:
  using ValidateDocument = std::function<void(const MarkdownDocument&)>;
  MarkdownDocument Update(std::string_view source, const ValidateDocument& validate);
  MarkdownDocument ApplyEdit(const MarkdownEdit& edit, const ValidateDocument& validate);
  struct Impl;
  explicit MarkdownParseSession(const Impl& snapshot);
  MarkdownParseSession Fork() const;
  std::unique_ptr<Impl> impl_;
};

/// Synchronous incremental Markdown stream accepting arbitrary UTF-8 byte chunks.
///
/// Buffers up to three trailing bytes of an incomplete UTF-8 scalar so only complete valid UTF-8 reaches the parser.
/// Thread-confined and noncopyable; failures leave committed source, pending bytes, and snapshots unchanged.
/// @code
/// MarkdownStream stream;
/// auto doc = stream.Append("# Hello\n\n\xF0\x9F");
/// doc = stream.Append("\x98\x80\n");
/// doc = stream.Finish();
/// @endcode
class MarkdownStream final {
public:
  /// Constructs an open stream with fixed parse options.
  /// @param options Parse configuration validated immediately.
  /// @throws std::invalid_argument If options are invalid.
  explicit MarkdownStream(ParseOptions options = {});
  ~MarkdownStream();
  MarkdownStream(const MarkdownStream&) = delete;
  MarkdownStream& operator=(const MarkdownStream&) = delete;

  /// Appends an arbitrary byte chunk and parses all newly completed UTF-8 scalars.
  ///
  /// Empty chunks or chunks containing only an incomplete scalar keep the current snapshot and stats.
  /// @param bytes Next byte slice from the stream.
  /// @return Current immutable document snapshot.
  /// @throws std::logic_error If the stream has already finished.
  /// @throws std::invalid_argument If bytes complete an invalid UTF-8 sequence.
  /// @throws std::length_error If total committed plus pending bytes exceed max_input_bytes, or nesting exceeds limit.
  MarkdownDocument Append(std::string_view bytes);

  /// Completes the stream and closes it to further appends.
  ///
  /// Throws without closing if trailing incomplete UTF-8 bytes remain so the caller can supply the rest.
  /// Idempotent once finished.
  /// @return Final immutable document snapshot.
  /// @throws std::invalid_argument If pending incomplete UTF-8 bytes remain.
  MarkdownDocument Finish();

  /// Borrows committed complete UTF-8 source excluding pending buffered bytes; invalidated on update or destruction.
  std::string_view Source() const noexcept;

  /// Borrows the latest committed document snapshot.
  const MarkdownDocument& Document() const noexcept;

  /// Returns parse statistics for the latest committed parse.
  MarkdownParseStats LastParseStats() const noexcept;

  /// Returns the number of buffered trailing bytes awaiting completion of a split UTF-8 scalar (0..3).
  std::size_t PendingByteCount() const noexcept;

  /// Returns whether Finish() has succeeded and closed the stream.
  bool IsFinished() const noexcept;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// Evaluates the default link interaction policy for a decoded destination.
///
/// Allows `http`, `https`, `mailto`, and relative targets; rejects other explicit schemes, protocol-relative URLs,
/// backslashes, and ASCII control characters. This is an allow-policy predicate, not a full URI validator.
/// @param target Entity-decoded link destination.
/// @return True if links to target are interactive by default.
bool IsDefaultLinkAllowed(std::string_view target) noexcept;

/// Extracts visible UTF-8 text from a syntax node, removing inline markup and using alt text for images.
/// @param node Root or subtree node to flatten.
/// @return Owned UTF-8 plain text.
std::string PlainText(const MarkdownNode& node);

/// Flattened visible text paired with source-byte mappings rebased into text.
struct MarkdownMappedText {
  /// Flattened visible UTF-8 text.
  std::string text;
  /// Source segments ordered relative to text.
  std::vector<MarkdownSourceSegment> source_segments;
};

/// Flattens PlainText() for a node and rebases its MarkdownSourceSegment entries into the flattened string.
/// @param node Node parsed with ParseOptions::track_source_positions enabled.
/// @return Owned visible text and corresponding source segments.
MarkdownMappedText PlainTextWithSource(const MarkdownNode& node);

/// Resolves a UTF-8 byte interval `[begin, end)` in visible text into merged source byte ranges in display order.
///
/// Adjacent source ranges are merged. Transformed segments map as indivisible source intervals.
/// @param text Visible UTF-8 text corresponding to segments.
/// @param segments Ordered source segments produced by the parser or renderer.
/// @param begin Inclusive UTF-8 byte offset in text at a Unicode scalar boundary.
/// @param end Exclusive UTF-8 byte offset in text at a Unicode scalar boundary.
/// @return Merged source byte ranges, or std::nullopt if the interval is empty, invalid, or partially unmapped.
std::optional<std::vector<MarkdownSourceRange>> ResolveMarkdownSourceRanges(
    std::string_view text, std::span<const MarkdownSourceSegment> segments, std::size_t begin, std::size_t end);

} // namespace huxerui::markdown
