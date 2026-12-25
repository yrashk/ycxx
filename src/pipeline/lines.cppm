// Lines and columns of byte offsets, for rendering diagnostics as `path:line:col:` (ast.md §8.3,
// step 4). A minimal table over one file's text: #34 owns the full one (presumed lines, macro
// expansions, `#line`), which replaces `LineTable` behind `line_column`.
export module ycxx.pipeline:lines;

import std;
import ycxx.ast;
import ycxx.diagnostics;
import ycxx.engine;
import ycxx.items;
import ycxx.lex;
import ycxx.pp;

export namespace ycxx::pipeline {

using diagnostics::DiagnosticFile;
using diagnostics::DiagnosticSource;
using diagnostics::LineColumn;
using diagnostics::LineTable;

// The file and byte offset of an item location (ast.md §8.3, steps 1–3).
std::optional<pp::TokLoc> source_site(ast::Interners& in, const pp::Region& region, const items::Items& items, ast::Loc at);

// For traces (#638): where an item of `file`'s region is, from its first token to the start of its
// last, as
// diagnostics count lines and columns; from values the engine already holds (`Db::peek`), and none
// when one of them is not there. An item ending in another file than it starts (a macro) is its
// first token.
engine::SourceSpan item_span(const engine::Db& db, ast::Interners& in, pp::FileId file, ast::ItemId item);
engine::SourceSpan loc_span(const engine::Db& db, ast::Interners& in, pp::FileId file, ast::Loc loc);

struct SourcePosition {
  std::uint32_t offset;
  std::string where;  // file:line:column
};

// Renders positions against the same source inputs as preprocessing. The table for a file is
// built on its first diagnostic, then used for every diagnostic in that file.
class SourceLocations {
 public:
  SourceLocations(engine::Ctx& cx, const pp::Source& source, pp::FileId file, const pp::Region& region, const items::Items& items)
      : cx_(cx), source_(source), file_(file), region_(region), items_(items) {}

  std::string at(pp::TokLoc loc);
  // A logical identifier may span physical lines after phase 2. Use
  // the same physical token end as diagnostics, including CRLF splices.
  bool contains(pp::TokLoc token, std::uint32_t offset) {
    if (offset < token.offset) return false;
    auto* file = source_file(token.file);
    if (!file) return false;
    const auto span = file->range(token.offset, token.offset, true);
    if (!span) return false;
    const auto cursor = file->at(offset);
    return std::tie(cursor.line, cursor.column) < std::tie(span->end.line, span->end.column);
  }
  std::optional<DiagnosticSource> range(pp::TokLoc first, pp::TokLoc last, bool written);
  std::optional<DiagnosticSource> tokens(std::size_t first, std::size_t last);
  std::optional<DiagnosticSource> tokens(ast::Interners& in, engine::DiagnosticRange range, pp::TokLoc* origin = nullptr);
  std::optional<engine::DiagnosticRange> signature(ast::Interners& in, ast::Loc body) const;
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
  DiagnosticFile* source_file(std::uint16_t id);
  std::map<std::uint16_t, DiagnosticFile> files_;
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

engine::SourceSpan loc_span(const engine::Db& db, ast::Interners& in, pp::FileId file, ast::Loc loc) {
  const pp::Source* source = db.peek<pp::SourceOf>(file);
  const pp::Region* region = db.peek<pp::Pp>(file);
  const items::Items* items = db.peek<items::RegionItems>(file);
  if (!source || !region || !items || region->locs.empty()) return {};
  const Fp128 wanted = in.items.fp(loc.item);
  for (const items::Item& it : items->items) {
    if (it.id != wanted || it.end <= it.begin) continue;
    const auto last = static_cast<std::uint32_t>(region->locs.size() - 1);
    const std::uint32_t tok = std::min<std::uint32_t>(it.begin + loc.offset, last);
    const pp::TokLoc a = region->site(tok);
    if (a.file >= region->files.size()) return {};
    const bool main = a.file == 0;
    const std::string& name = main ? source->path : region->files[a.file];
    const std::string* text = nullptr;
    if (main && source->config.view == pp::View::disk)
      text = db.peek<pp::FileText>(file);
    else if (name != "<built-in>")
      text = pp::peek_source_content(db, *source, name);
    if (!text) return {main ? name : region->file_names[a.file]};
    thread_local struct {
      const engine::Db* db = nullptr;
      const std::string* text = nullptr;
      std::size_t size = 0;
      engine::Revision revision = 0;
      std::optional<LineTable> table;
    } cache;
    if (cache.db != &db || cache.text != text || cache.size != text->size() || cache.revision != db.revision() || !cache.table)
      cache.db = &db, cache.text = text, cache.size = text->size(), cache.revision = db.revision(), cache.table.emplace(*text);
    const LineColumn from = cache.table->line_column(a.offset);
    return {main ? name : region->file_names[a.file], from.line, from.column, from.line, from.column};
  }
  return {};
}

DiagnosticFile* SourceLocations::source_file(std::uint16_t id) {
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
  const auto proposals = source_.config.source_proposals();
  const bool original = proposals.empty();
  if (!original && name != "<built-in>")
    text = pp::lowered_text(proposals, pp::Files::normalize(name), std::move(text));
  return &files_.try_emplace(id, name, std::move(text), original && !name.starts_with('<')).first->second;
}

std::string SourceLocations::at(pp::TokLoc loc) {
  const DiagnosticFile* input = source_file(loc.file);
  if (!input) return {};
  const LineColumn lc = input->at(loc.offset);
  return std::format("{}:{}:{}", loc.file == 0 ? input->name() : region_.file_names[loc.file], lc.line, lc.column);
}

std::optional<DiagnosticSource> SourceLocations::range(pp::TokLoc first, pp::TokLoc last, bool written) {
  DiagnosticFile* file = source_file(first.file);
  if (!file) return std::nullopt;
  const auto end = first.file == last.file && first.offset <= last.offset ? last.offset : first.offset;
  return file->range(first.offset, end, written);
}

static pp::TokLoc through_macro_arguments(const pp::Region& region, pp::TokLoc token, pp::TokLoc site) {
  // The closing offset is in the invocation's physical file, including a call whose name
  // came from another macro's replacement list.
  for (auto id = token.expansion; id != 0; id = region.expansions[id].parent) {
    const auto& expansion = region.expansions[id];
    if (expansion.kind == pp::ExpansionKind::function && expansion.operand_a != 0)
      site.offset = std::max(site.offset, expansion.operand_a - 1);
  }
  return site;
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
    b = through_macro_arguments(region_, region_.locs[last], b);
  }
  return range(a, b, written);
}

std::optional<DiagnosticSource> SourceLocations::tokens(ast::Interners& in, engine::DiagnosticRange range,
                                                        pp::TokLoc* origin) {
  for (const items::Item& it : items_.items) {
    if (in.items.add<ast::ItemId>(it.id) != ast::ItemId(range.first.item)) continue;
    const std::size_t first = std::min<std::size_t>(it.begin + range.first.offset, region_.locs.size() - 1);
    const auto last = std::min(first + std::max(1u, range.tokens) - 1, region_.locs.size() - 1);
    const auto token = region_.tokens[first];
    if (range.subtokens && first == last && token.kind == lex::Tk::omp_directive && !region_.locs[first].expansion) {
      const auto& locations = region_.openmp_locs[token.payload];
      const auto [begin, count] = *range.subtokens;
      if (!count || begin >= locations.size() || count > locations.size() - begin) return tokens(first, last);
      const auto operands = std::span(locations).subspan(begin, count);
      const auto directive = region_.site(first);
      const auto start = region_.site(operands.front());
      auto end = directive;
      bool written = true;
      for (const auto operand : operands) {
        const auto site = region_.site(operand);
        // A written pragma can contain expanded operands. A direct _Pragma's decoded tokens
        // instead share the operator's physical site, so keep the existing whole-token fallback.
        if (site.file != directive.file || site.offset <= directive.offset || site.offset < end.offset ||
            (site.offset == end.offset && !operand.expansion))
          return tokens(first, last);
        end = site;
        written &= operand.expansion == 0;
      }
      if (auto source = this->range(start, through_macro_arguments(region_, operands.back(), end), written)) {
        if (origin) *origin = start;
        return source;
      }
    }
    return tokens(first, last);
  }
  return std::nullopt;
}

std::optional<engine::DiagnosticRange> SourceLocations::signature(ast::Interners& in, ast::Loc body) const {
  if (!body.offset) return std::nullopt;
  const auto wanted = in.items.fp(body.item);
  for (const items::Item& item : items_.items) {
    if (item.id != wanted || item.kind != items::ItemKind::function || !item.has_body()) continue;
    // A generated function can share this item's identity. Only use the declaration when
    // its written body starts at the diagnosed definition's body offset.
    const auto begin = item.declaration_begin() - item.begin;
    if (item.body_begin - item.begin == body.offset && body.offset > begin)
      return engine::DiagnosticRange{{static_cast<std::uint32_t>(body.item), begin}, body.offset - begin};
  }
  return std::nullopt;
}

}  // namespace ycxx::pipeline
