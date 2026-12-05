// Lines and columns of byte offsets, for rendering diagnostics as `path:line:col:` (ast.md §8.3,
// step 4). A minimal table over one file's text: #34 owns the full one (presumed lines, macro
// expansions, `#line`), which replaces `LineTable` behind `line_column`.
export module ycxx.pipeline:lines;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.items;
import ycxx.lex;
import ycxx.pp;

export namespace ycxx::pipeline {

struct LineColumn {
  std::uint32_t line = 1;    // from 1
  std::uint32_t column = 1;  // from 1, in bytes
  bool operator==(const LineColumn&) const = default;
};

class LineTable {
 public:
  // Lines end at LF, CR LF or a lone CR ([lex.phases]/1 maps both to new-lines).
  explicit LineTable(std::string_view text) : size_(static_cast<std::uint32_t>(text.size())), starts_(pp::line_starts(text)) {}

  // An offset past the end is the end of the file.
  LineColumn line_column(std::uint32_t offset) const {
    offset = std::min(offset, size_);
    auto it = std::ranges::upper_bound(starts_, offset);
    auto line = static_cast<std::uint32_t>(it - starts_.begin());
    return {line, offset - starts_[line - 1] + 1};
  }
  std::uint32_t start_of(std::uint32_t line) const { return starts_[line - 1]; }

  // The byte offset of a 1-based line and byte column, clamped to the text: the inverse of
  // `line_column`.
  std::uint32_t offset_of(std::uint32_t line, std::uint32_t column) const {
    const auto l = std::clamp<std::size_t>(line, 1, starts_.size()) - 1;
    return std::min(size_, starts_[l] + (column ? column - 1 : 0));
  }

 private:
  std::uint32_t size_;
  std::vector<std::uint32_t> starts_;  // the offset each line starts at
};

// The file and byte offset of an item location (ast.md §8.3, steps 1–3).
std::optional<pp::TokLoc> source_site(ast::Interners& in, const pp::Region& region, const items::Items& items, ast::Loc at);

// For traces (#638): where an item of `file`'s region is, from its first token to the start of its
// last, as
// diagnostics count lines and columns; from values the engine already holds (`Db::peek`), and none
// when one of them is not there. An item ending in another file than it starts (a macro) is its
// first token.
engine::SourceSpan item_span(const engine::Db& db, ast::Interners& in, pp::FileId file, ast::ItemId item);

struct SourcePosition {
  std::uint32_t offset;
  std::string where;  // file:line:column
};

// A half-open range in the physical source, with 1-based byte columns. `excerpt` is the first
// line of the range from the same snapshot. Only reversible token mappings can carry edits.
struct DiagnosticSource {
  std::string file;
  LineColumn first, end;
  std::string excerpt;
  std::uint32_t first_utf16 = 0, end_utf16 = 0;
  bool editable = false;
  bool operator==(const DiagnosticSource&) const = default;
};

// Renders positions against the same source inputs as preprocessing. The table for a file is
// built on its first diagnostic, then used for every diagnostic in that file.
class SourceLocations {
 public:
  SourceLocations(engine::Ctx& cx, const pp::Source& source, pp::FileId file, const pp::Region& region, const items::Items& items)
      : cx_(cx), source_(source), file_(file), region_(region), items_(items) {}

  std::string at(pp::TokLoc loc);
  std::optional<DiagnosticSource> range(pp::TokLoc first, pp::TokLoc last, bool written);
  std::optional<DiagnosticSource> tokens(std::size_t first, std::size_t last);
  std::optional<DiagnosticSource> tokens(ast::Interners& in, engine::DiagnosticRange range);
  std::optional<SourcePosition> at(ast::Interners& in, ast::Loc loc) {
    if (const auto site = source_site(in, region_, items_, loc)) return SourcePosition{site->offset, at(*site)};
    return std::nullopt;
  }

 private:
  engine::Ctx& cx_;
  const pp::Source& source_;
  pp::FileId file_;
  const pp::Region& region_;
  const items::Items& items_;
  struct File {
    std::string name;
    std::string text;
    LineTable lines;
    bool original;
    std::optional<std::map<std::uint32_t, std::uint32_t>> token_ends;
  };

  File* source_file(std::uint16_t id);
  std::map<std::uint16_t, File> files_;
};

}  // namespace ycxx::pipeline

namespace ycxx::pipeline {

std::optional<pp::TokLoc> source_site(ast::Interners& in, const pp::Region& region, const items::Items& items, ast::Loc at) {
  for (const items::Item& it : items.items) {
    if (in.items.add<ast::ItemId>(it.id) != at.item) continue;
    std::uint32_t tok = std::min<std::uint32_t>(it.begin + at.offset, static_cast<std::uint32_t>(region.locs.size() - 1));
    return region.site(tok);
  }
  return std::nullopt;
}

engine::SourceSpan item_span(const engine::Db& db, ast::Interners& in, pp::FileId file, ast::ItemId item) {
  const pp::Source* source = db.peek<pp::SourceOf>(file);
  const pp::Region* region = db.peek<pp::Pp>(file);
  const items::Items* items = db.peek<items::RegionItems>(file);
  if (!source || !region || !items || region->locs.empty()) return {};
  const Fp128 wanted = in.items.fp(item);  // compared as ids: nothing interned per item
  for (const items::Item& it : items->items) {
    if (it.id != wanted || it.end <= it.begin) continue;
    const auto last = static_cast<std::uint32_t>(region->locs.size() - 1);
    const pp::TokLoc a = region->site(std::min(it.begin, last));
    pp::TokLoc b = region->site(std::min(it.end - 1, last));
    if (b.file != a.file || b.offset < a.offset) b = a;
    if (a.file >= region->files.size()) return {};
    const bool main = a.file == 0;
    const std::string& name = main ? source->path : region->files[a.file];
    const std::string* text = nullptr;
    if (main && source->config.view == pp::View::disk)
      text = db.peek<pp::FileText>(file);
    else if (name != "<built-in>")
      text = pp::peek_source_content(db, *source, name);
    if (!text) return {main ? name : region->file_names[a.file]};
    // One table per thread, for the last text it measured: a unit's functions share it.
    thread_local struct {
      const engine::Db* db = nullptr;
      const std::string* text = nullptr;
      std::size_t size = 0;
      engine::Revision revision = 0;
      std::optional<LineTable> table;
    } cache;
    if (cache.db != &db || cache.text != text || cache.size != text->size() || cache.revision != db.revision() || !cache.table)
      cache.db = &db, cache.text = text, cache.size = text->size(), cache.revision = db.revision(), cache.table.emplace(*text);
    const LineColumn from = cache.table->line_column(a.offset), to = cache.table->line_column(b.offset);
    return {main ? name : region->file_names[a.file], from.line, from.column, to.line, to.column};
  }
  return {};
}

SourceLocations::File* SourceLocations::source_file(std::uint16_t id) {
  if (id >= region_.files.size()) return nullptr;
  if (auto it = files_.find(id); it != files_.end()) return &it->second;
  const bool main = id == 0;
  const std::string& name = main ? source_.path : region_.files[id];
  std::string text;
  if (main && source_.config.view == pp::View::disk) {
    text = cx_.fetch<pp::FileText>(file_);
  } else if (!main && name == "<built-in>") {
    pp::Session& ps = pp::session_for(source_.config);
    std::lock_guard lock(ps.mutex);
    text = ps.builtin_text();
  } else {
    const auto& input = pp::source_content(cx_, source_, name);
    if (!input) return nullptr;
    text = *input;
  }
  const bool original = source_.config.proposals.empty();
  if (!original && name != "<built-in>")
    text = pp::lowered_text(source_.config.proposals, pp::Files::normalize(name), std::move(text));
  LineTable lines(text);
  return &files_.emplace(id, File{name, std::move(text), std::move(lines), original && !name.starts_with('<'), {}}).first->second;
}

std::string SourceLocations::at(pp::TokLoc loc) {
  const File* input = source_file(loc.file);
  if (!input) return {};
  const LineColumn lc = input->lines.line_column(loc.offset);
  return std::format("{}:{}:{}", loc.file == 0 ? input->name : region_.file_names[loc.file], lc.line, lc.column);
}

std::optional<DiagnosticSource> SourceLocations::range(pp::TokLoc first, pp::TokLoc last, bool written) {
  File* file = source_file(first.file);
  if (!file || !file->original || first.offset > file->text.size()) return std::nullopt;
  if (!file->token_ends) {
    auto& ends = file->token_ends.emplace();
    lex::Tables tables;
    std::vector<lex::LexDiagnostic> ignored;
    const lex::Source source(file->text, ignored);
    lex::Lexer lexer(source, tables, ignored);
    for (auto token = lexer.next(); token.tok.kind != lex::Tk::eof; token = lexer.next())
      ends.emplace(source.physical(token.begin), source.physical(token.end - 1) + 1);
  }
  const auto begin = file->token_ends->find(first.offset);
  const auto end = first.file == last.file && first.offset <= last.offset ? file->token_ends->find(last.offset) : begin;
  const LineColumn a = file->lines.line_column(first.offset);
  const LineColumn b = end == file->token_ends->end() ? a : file->lines.line_column(end->second);
  const auto line_start = file->lines.start_of(a.line);
  const auto line_end = file->text.find_first_of("\r\n", line_start);
  const auto utf16 = [&](LineColumn at) {
    std::string_view prefix(file->text);
    prefix = prefix.substr(file->lines.start_of(at.line), at.column - 1);
    std::uint32_t units = 0;
    while (!prefix.empty()) {
      const auto ch = lex::unicode::decode_utf8(prefix);
      units += ch && ch->c > 0xffff ? 2 : 1;
      prefix.remove_prefix(ch ? ch->length : 1);
    }
    return units;
  };
  return DiagnosticSource{file->name, a, b, file->text.substr(line_start, line_end - line_start), utf16(a), utf16(b),
                          written && begin != file->token_ends->end() && end != file->token_ends->end()};
}

std::optional<DiagnosticSource> SourceLocations::tokens(std::size_t first, std::size_t last) {
  if (first >= region_.locs.size() || last >= region_.locs.size() || last < first) return std::nullopt;
  auto a = region_.site(first);
  auto b = region_.site(last);
  if (a.file != b.file || a.offset > b.offset) return range(a, a, false);
  const bool written = region_.locs[first].expansion == 0 && region_.locs[last].expansion == 0;
  if (!written) {
    // A range can span authored tokens and macro invocation sites even when it cannot be edited.
    // Only preserve the extent if the projected tokens follow the written source in order.
    auto previous = a.offset;
    for (std::size_t token = first + 1; token < last; ++token) {
      const auto site = region_.site(token);
      if (site.file != a.file || site.offset < previous || site.offset > b.offset) return range(a, a, false);
      previous = site.offset;
    }
    // Expansion closing offsets are in the invocation's physical file, including a call
    // whose macro name came from another macro's replacement list.
    for (auto id = region_.locs[last].expansion; id != 0; id = region_.expansions[id].parent) {
      const auto& expansion = region_.expansions[id];
      if (expansion.kind == pp::ExpansionKind::function && expansion.operand_a != 0)
        b.offset = std::max(b.offset, expansion.operand_a - 1);
    }
  }
  return range(a, b, written);
}

std::optional<DiagnosticSource> SourceLocations::tokens(ast::Interners& in, engine::DiagnosticRange range) {
  for (const items::Item& it : items_.items) {
    if (in.items.add<ast::ItemId>(it.id) != ast::ItemId(range.first.item)) continue;
    const std::size_t first = std::min<std::size_t>(it.begin + range.first.offset, region_.locs.size() - 1);
    return tokens(first, std::min(first + std::max(1u, range.tokens) - 1, region_.locs.size() - 1));
  }
  return std::nullopt;
}

}  // namespace ycxx::pipeline
