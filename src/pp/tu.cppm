// A translation unit's tree flattened (`Flat`), then either converted by phases 5 through 7 into the
// `Region` the item splitter and the parser read, or printed as `-E` output.
export module ycxx.pp:tu;

import std;
import ycxx.diagnostics;
import ycxx.hash;
import ycxx.lex;
import :spell;
import :files;
import :region;
import :unit;

export namespace ycxx::pp {

// The tree's tokens in order, with the TU's file and expansion tables. Directive lines `-E`
// passes through and diagnostics sit before the token whose index they carry.
struct Flat {
  std::vector<PTok> tokens;
  // Changes to #line adjustments at expansion sites, by flat token index.
  struct LineDelta {
    std::size_t at;
    std::int32_t delta;
    std::optional<u32> name;
  };
  std::vector<LineDelta> line_deltas;
  bool has_line_builtin = false;
  bool has_location_builtin = false;
  std::vector<FileId> files;
  std::vector<u32> file_names;  // presumed names, `Spellings` ids
  std::vector<Expansion> expansions{Expansion{}};
  // Several directives can precede the same token under different #line mappings.
  struct Directive {
    LineDelta location;
    std::vector<PTok> tokens;
  };
  std::vector<Directive> passthrough;
  std::vector<std::pair<u32, Diag>> diags;
  std::vector<u32> boundaries;  // where a region starts or resumes after an include
  // Before token `at`, `-E` continues the line of `start` through that of `end` (in one file).
  struct Continuation {
    u32 at = 0;
    u16 file = 0;
    u32 start = 0;
    u32 end = 0;
  };
  std::vector<Continuation> continuations;
  FileId main{};
  // The files included as system headers, whose phase 5 and 6 warnings are not reported (#229).
  // By file: a header without a guard included both as a system header and not is taken for one
  // in both places.
  std::set<FileId> system;
};

// What preprocessing a translation unit produced: the region and every diagnostic, in order.
struct Preprocessed {
  Region region;
  std::vector<Diag> diags;
};

namespace detail {

class OpenMpRequirements {
public:
  explicit OpenMpRequirements(ast::Compatibility compatibility) : compatibility_(compatibility) {}

  void observe(OpenMpDirective& directive) {
    if (directive.name() == "atomic") {
      const bool explicit_order = has_explicit_order(directive);
      if (!explicit_order) directive.atomic_default = atomic_default_;
      atomic_precedes_requirement_ |= !explicit_order || compatibility_ == ast::Compatibility::clang;
    } else if (directive.name() == "requires") {
      directive.requirement_issue = requirement_issue(directive);
    }
  }

private:
  static bool has_explicit_order(const OpenMpDirective& directive) {
    unsigned parentheses = 0;
    for (const auto& token : std::span(directive.tokens).subspan(1)) {
      if (token.kind == Tk::l_paren) ++parentheses;
      else if (token.kind == Tk::r_paren && parentheses != 0) --parentheses;
      else if (parentheses == 0 && openmp_memory_order(token.spelling) != OpenMpMemoryOrder::none) return true;
    }
    return false;
  }

  OpenMpRequirementIssue requirement_issue(const OpenMpDirective& directive) {
    using enum OpenMpRequirementIssue;
    const auto& tokens = directive.tokens;
    if (tokens.size() != 5 || tokens[1].spelling != "atomic_default_mem_order" ||
        tokens[2].kind != Tk::l_paren || tokens[4].kind != Tk::r_paren) return clause;
    const auto order_value = openmp_memory_order(tokens[3].spelling);
    if (order_value == OpenMpMemoryOrder::none || (compatibility_ == ast::Compatibility::clang &&
        (order_value == OpenMpMemoryOrder::acquire || order_value == OpenMpMemoryOrder::release))) return order;
    if (atomic_default_ != OpenMpMemoryOrder::none) {
      if (compatibility_ != ast::Compatibility::spec) return repeated;
      if (atomic_default_ != order_value) return conflict;
    }
    if (atomic_precedes_requirement_) return late;
    atomic_default_ = order_value;
    return none;
  }

  ast::Compatibility compatibility_;
  OpenMpMemoryOrder atomic_default_ = OpenMpMemoryOrder::none;
  bool atomic_precedes_requirement_ = false;
};

// The source builtins observe the opening site in GCC mode and the closing site otherwise.
// The closing offsets belong to this occurrence's physical file. A replacement can supply
// the name of another macro whose written argument list closes later in that same file.
TokLoc source_line_site(std::span<const Expansion> expansions, TokLoc loc, ast::Compatibility compatibility) {
  u32 after_closing = 0;
  while (loc.expansion != 0) {
    const Expansion& e = expansions[loc.expansion];
    if (compatibility != ast::Compatibility::gcc && e.kind == ExpansionKind::function)
      after_closing = std::max(after_closing, e.operand_a);
    loc = {e.site_file, e.parent, e.site_offset};
  }
  if (after_closing != 0) loc.offset = after_closing - 1;
  return loc;
}

class Flattener {
public:
  Flattener(Session& s, Flat& out)
      : s_(&s), out_(&out), line_builtin_(s.spellings.name(lex::builtin_line_name)),
        location_builtin_(s.spellings.name(lex::builtin_source_location_name)) {}

  // Where a region's bindings are in the TU: a file of its table, and the definition's offset.
  using Bindings = std::vector<std::pair<u16, u32>>;

  Bindings root(const std::vector<RootBinding>& defs) {
    Bindings b;
    for (const RootBinding& d : defs) b.emplace_back(file(d.file, d.file_name), d.offset);
    return b;
  }

  void first(const FileRegion& r) { file(r.files[0], r.file_names[0]); }

  void add(const FileRegion& r, const Bindings& bound, bool diagnostics_only = false) {
    // The region's files in the TU's table, added when first used.
    std::vector<std::optional<u16>> local(r.files.size());
    auto files = [&](u16 i) {
      if (!local[i]) local[i] = file(r.files[i], r.file_names[i]);
      return *local[i];
    };
    files(0);
    if (r.system && !diagnostics_only) out_->system.insert(r.files[0]);
    const u32 base = static_cast<u32>(out_->expansions.size());
    auto exp = [&](u32 local) { return local == 0 ? 0 : base + local - 1; };
    // A location in the TU's tables; a bound one is relative to its definition.
    auto place = [&](u16 f, u32 offset) {
      if (!is_bound(f)) return std::pair{files(f), offset};
      auto [tf, at] = bound[f & ~bound_file];
      return std::pair{tf, at + offset};
    };
    for (std::size_t i = 1; i < r.expansions.size(); ++i) {
      Expansion e = r.expansions[i];
      e.parent = exp(e.parent);
      std::tie(e.site_file, e.site_offset) = place(e.site_file, e.site_offset);
      std::tie(e.definition_file, e.definition_offset) = place(e.definition_file, e.definition_offset);
      out_->expansions.push_back(e);
    }
    auto map = [&](TokLoc l) {
      auto [f, offset] = place(l.file, l.offset);
      return TokLoc{f, exp(l.expansion), offset};
    };
    // Includes, passed-through lines and diagnostics are placed by their offsets in the file
    // among the tokens, which are placed by their sites.
    auto site = [&](std::size_t k) {
      TokLoc l = r.tokens[k].loc;
      while (l.expansion != 0) {
        const Expansion& e = r.expansions[l.expansion];
        l = TokLoc{e.site_file, e.parent, e.site_offset};
      }
      return l.offset;
    };
    // Capture each occurrence before mapping files into the flat table. A
    // physical header can appear under several presumed names ([cpp.line]).
    auto adjustment_at = [&](TokLoc loc) {
      Flat::LineDelta change{out_->tokens.size(), 0, std::nullopt};
      if (!r.lines.empty()) {
        const auto at = source_line_site(r.expansions, loc, s_->config.compatibility).offset;
        const auto line = std::ranges::upper_bound(r.lines, at, {}, &FileRegion::Line::at);
        if (line != r.lines.begin()) {
          change.delta = (line - 1)->delta;
          change.name = (line - 1)->name;
        }
      }
      return change;
    };
    std::size_t inc = 0, pass = 0, diag = 0, cont = 0;
    for (std::size_t k = 0; k <= r.tokens.size(); ++k) {
      for (; cont < r.continuations.size() && r.continuations[cont].at == k; ++cont) {
        if (!diagnostics_only)
          out_->continuations.push_back(
              {static_cast<u32>(out_->tokens.size()), files(0), r.continuations[cont].start, r.continuations[cont].end});
      }
      const u32 limit = k < r.tokens.size() ? site(k) : std::numeric_limits<u32>::max();
      for (;;) {
        // The earliest pending event at this position.
        u32 best = std::numeric_limits<u32>::max();
        int which = -1;
        if (inc < r.includes.size() && r.includes[inc].at == k && r.includes[inc].offset < best) {
          best = r.includes[inc].offset;
          which = 0;
        }
        if (pass < r.passthrough.size() && r.passthrough[pass].at == k && r.passthrough[pass].tokens[0].loc.offset < best) {
          best = r.passthrough[pass].tokens[0].loc.offset;
          which = 1;
        }
        if (diag < r.diags.size() && (r.diags[diag].offset < limit || k == r.tokens.size()) && r.diags[diag].offset <= best) {
          best = r.diags[diag].offset;
          which = 2;
        }
        if (which < 0) break;
        if (which == 0) {
          if (r.includes[inc].region) {
            Bindings child;
            for (const Bound& b : r.includes[inc].bindings)
              child.push_back(b.outer ? bound[b.binding] : std::pair{files(b.file), b.offset});
            const bool only_diagnostics = diagnostics_only || r.includes[inc].diagnostics_only;
            if (!only_diagnostics) out_->boundaries.push_back(static_cast<u32>(out_->tokens.size()));
            add(*r.includes[inc].region, child, only_diagnostics);
            if (!only_diagnostics) out_->boundaries.push_back(static_cast<u32>(out_->tokens.size()));
          }
          ++inc;
        } else if (which == 1) {
          if (!diagnostics_only) {
            std::vector<PTok> line = r.passthrough[pass].tokens;
            const auto change = adjustment_at(line.front().loc);
            for (PTok& t : line) t.loc = map(t.loc);
            out_->passthrough.push_back({change, std::move(line)});
          }
          ++pass;
        } else {
          Diag d = r.diags[diag];
          d.file = files(d.file);
          if (auto& macro = d.macro_arity) macro->definition = map(macro->definition);
          out_->diags.emplace_back(static_cast<u32>(out_->tokens.size()), d);
          ++diag;
        }
      }
      if (!diagnostics_only && k < r.tokens.size()) {
        PTok t = r.tokens[k];
        if (t.tok.kind == Tk::identifier) {
          out_->has_line_builtin |= t.tok.payload == line_builtin_;
          out_->has_location_builtin |= t.tok.payload == location_builtin_;
        }
        const auto change = adjustment_at(t.loc);
        const Flat::LineDelta previous = out_->line_deltas.empty() ? Flat::LineDelta{} : out_->line_deltas.back();
        if (change.delta != previous.delta || change.name != previous.name)
          out_->line_deltas.push_back(change);
        t.loc = map(t.loc);
        out_->tokens.push_back(t);
      }
    }
  }

private:
  u16 file(FileId f, u32 name) {
    auto [it, fresh] = index_.emplace(std::pair{f, name}, u16(out_->files.size()));
    if (fresh) {
      out_->files.push_back(f);
      out_->file_names.push_back(name);
    }
    return it->second;
  }

  Session* s_;
  Flat* out_;
  u32 line_builtin_;
  u32 location_builtin_;
  std::map<std::pair<FileId, u32>, u16> index_;
};

}  // namespace detail

Flat flatten(Session& s, const Tree& t) {
  Flat out;
  detail::Flattener fl(s, out);
  if (t.main) {
    out.main = t.main->file;
    fl.first(*t.main);  // the main file is [0]
  }
  // The command line's diagnostics come first, as it is preprocessed first.
  if (t.builtins && (!t.builtins->diags.empty() || !t.builtins->tokens.empty())) fl.add(*t.builtins, fl.root(t.builtins_bindings));
  if (t.main) fl.add(*t.main, fl.root(t.main_bindings));
  return out;
}

namespace detail {

// Record pragmas that can affect ABI facts without applying them. For packing, unknown
// extensions can affect both the current setting and the saved settings. An explicit reset
// establishes the default again.
class Pragmas {
 public:
  Pragmas(Session& s, const Flat& flat, Region& region) : s_(&s), flat_(&flat), region_(&region) {}

  void advance(std::size_t i, auto&& emit_openmp) {
    while (next_ < flat_->passthrough.size() && flat_->passthrough[next_].location.at <= i) {
      const auto& line = flat_->passthrough[next_++].tokens;
      auto at = u32(region_->tokens.size());
      if (region_->openmp && line.size() >= 3 && name(line[2], "omp"))
        emit_openmp(i, line.front().loc, std::span(line).subspan(3));
      if (!region_->first_visibility_pragma && line.size() >= 4 && name(line[2], "GCC") && name(line[3], "visibility"))
        region_->first_visibility_pragma = at;
      if (line.size() >= 4 && name(line[2], "clang") && name(line[3], "attribute"))
        region_->has_clang_attribute_pragma = true;
      if (line.size() < 3 || !name(line[2], "pack")) continue;
      bool before = capped_;
      change(std::span(line).subspan(3));
      if (!before && capped_) begin_ = at;
      if (before && !capped_) close(at);
    }
  }

  void finish() {
    if (capped_) close(u32(region_->tokens.size()));
  }

 private:
  Session* s_;
  const Flat* flat_;
  Region* region_;
  std::size_t next_ = 0;
  u32 begin_ = 0;
  bool capped_ = false, unknown_stack_ = false;
  std::vector<std::uint8_t> saved_;

  bool name(const PTok& p, std::string_view value) const {
    return p.tok.kind == Tk::identifier && s_->spellings.name(p.tok.payload) == value;
  }

  std::optional<bool> cap(const PTok& p) const {
    if (p.tok.kind != Tk::pp_number) return std::nullopt;
    std::string_view n = s_->spellings.literal(p.tok.payload).spelling;
    if (n == "0") return false;
    if (n == "1" || n == "2" || n == "4" || n == "8" || n == "16") return true;
    return std::nullopt;
  }

  void close(u32 at) {
    if (begin_ != at) region_->possibly_packed.emplace_back(begin_, at);
  }

  void change(std::span<const PTok> tokens) {
    if (tokens.size() >= 2 && tokens.front().tok.kind == Tk::l_paren && tokens.back().tok.kind == Tk::r_paren) {
      auto args = tokens.subspan(1, tokens.size() - 2);
      if (args.empty()) {
        capped_ = false;
        return;
      }
      if (args.size() == 1) {
        if (auto setting = cap(args[0])) capped_ = *setting;
        else if (name(args[0], "push")) saved_.push_back(capped_);
        else if (name(args[0], "pop")) {
          if (saved_.empty()) capped_ = capped_ || unknown_stack_;
          else {
            capped_ = saved_.back();
            saved_.pop_back();
          }
        } else {
          unknown();
        }
        return;
      }
      if (args.size() == 3 && name(args[0], "push") && args[1].tok.kind == Tk::comma) {
        if (auto setting = cap(args[2])) {
          saved_.push_back(capped_);
          capped_ = *setting;
          return;
        }
      }
    }
    unknown();
  }

  void unknown() {
    capped_ = true;
    unknown_stack_ = true;
    saved_.clear();
  }
};

}  // namespace detail

using diagnostics::line_starts;

// Concatenate adjacent string literals and convert flattened preprocessing tokens into
// keywords, classified numbers, evaluated character literals, and other frontend tokens.
Preprocessed to_region(Session& s, const Flat& flat) {
  Preprocessed out;
  Region& r = out.region;
  r.openmp = s.config.openmp;
  lex::Tables tables;
  // Diagnostics keep their place: those of phase 4 before the token they precede, those of
  // phases 5 and 6 at their token.
  std::vector<std::pair<u64, Diag>> diags;
  for (const auto& [at, d] : flat.diags) diags.emplace_back(u64(at) * 2, d);
  const std::vector<PTok>& pp = flat.tokens;
  const auto language = lex::source_language(s.config.standard);
  const bool c_language = language == lex::SourceLanguage::c;
  std::map<FileId, lex::Source> literal_sources;
  std::map<u16, std::vector<u32>> physical_lines;
  auto lines_for = [&](u16 file) -> const std::vector<u32>& {
    auto [entry, inserted] = physical_lines.try_emplace(file);
    if (inserted) {
      const Files::Content* content = s.files.content(flat.files[file]);
      entry->second = line_starts(content ? std::string_view(content->text) : std::string_view());
    }
    return entry->second;
  };
  // Escape errors arrive in spelling order. Validate each token once,
  // even if it contains many invalid escapes. Map entries are stable.
  std::size_t checked_token = pp.size();
  const lex::Source* checked_source = nullptr;
  u32 logical_start = 0;
  auto report_at = [&](std::size_t i) {
    return [&, i](u32 offset, lex::LexDiag d, u64 a, u64 b) {
      const PTok& token = pp[i];
      const TokLoc loc = token.loc;
      if (c_language && d == lex::LexDiag::float_out_of_range && a == std::to_underlying(Tk::kw_double))
        d = lex::LexDiag::c_double_overflow;
      Diag at{loc.file, loc.offset + offset, d, {a, b}, 0, std::nullopt};
      if (c_language && offset != 0 && (token.tok.kind == Tk::pp_number || token.tok.kind == Tk::string_lit)) {
        const std::string_view spelling = s.spellings.literal(token.tok.payload).spelling;
        if (checked_token != i) {
          checked_token = i;
          checked_source = nullptr;
          const FileId file = flat.files[loc.file];
          if (const auto* content = s.files.content(file);
              content && loc.offset < content->text.size() &&
              std::string_view(content->text).substr(loc.offset, spelling.size()).contains('\\')) {
            std::vector<lex::LexDiagnostic> ignored;
            const auto source = literal_sources.try_emplace(file, content->text, ignored, false,
                                                           detail::line_splicing(s.config)).first;
            if (const auto start = detail::logical_spelling_start(source->second, loc.offset, spelling)) {
              checked_source = &source->second;
              logical_start = *start;
            }
          }
        }
        if (checked_source && offset < spelling.size()) at.offset = checked_source->physical(logical_start + offset);
      }
      // A warning is hidden where its token's outermost expansion is in a system header, as Clang
      // and GCC decide. One spelled in a system header's macro and expanded elsewhere is reported
      // where the macro is used.
      if (hidden_in_system_header(d)) {
        TokLoc l = loc;
        while (l.expansion != 0) {
          const Expansion& e = flat.expansions[l.expansion];
          l = TokLoc{e.site_file, e.parent, e.site_offset};
        }
        if (flat.system.contains(flat.files[l.file])) return;
        if (flat.system.contains(flat.files[at.file])) {
          at.file = l.file;
          at.offset = l.offset;
        }
      }
      // The run can cross a #line directive. Use the failing spelling's
      // adjustment, not the first token's. The table describes expansion
      // sites, so it cannot remap a macro definition's spelling.
      if (c_language && token.tok.kind == Tk::string_lit && loc.expansion == 0) {
        const auto next = std::ranges::upper_bound(flat.line_deltas, i, {}, &Flat::LineDelta::at);
        if (next != flat.line_deltas.begin()) {
          const auto& change = *(next - 1);
          const auto& starts = lines_for(at.file);
          const auto line = std::ranges::upper_bound(starts, at.offset) - starts.begin();
          at.presumed_line = static_cast<u32>(static_cast<std::int64_t>(line) + change.delta);
          at.presumed_name = change.name;
        }
      }
      diags.emplace_back(u64(i) * 2 + 1, at);
    };
  };
  auto literal = [&](u32 id) {
    Literal l = s.spellings.literal(id);
    if (l.ud_suffix != lex::no_name) l.ud_suffix = tables.name(s.spellings.name(l.ud_suffix));
    return tables.literal(std::move(l));
  };
  std::map<u32, u32> presumed_files;
  std::size_t next_delta = 0;
  Flat::LineDelta adjustment{};
  auto emit = [&](Tok t, std::size_t i, std::optional<TokLoc> site = std::nullopt) {
    t.flags &= u8(tok_flag::line_start | tok_flag::space_before | tok_flag::alt | tok_flag::continued | tok_flag::directive);
    const TokLoc location = site ? *site : pp[i].loc;
    if (!site && pp[i].rejected_macro_call) r.unexpanded_macro_calls.push_back(static_cast<u32>(r.tokens.size()));
    r.tokens.push_back(t);
    r.locs.push_back(location);
    if (!flat.has_line_builtin && !flat.has_location_builtin) return;
    while (next_delta < flat.line_deltas.size() && flat.line_deltas[next_delta].at <= i)
      adjustment = flat.line_deltas[next_delta++];
    const TokLoc at = detail::source_line_site(flat.expansions, location, s.config.compatibility);
    const auto& starts = lines_for(at.file);
    const auto line = std::ranges::upper_bound(starts, at.offset) - starts.begin();
    r.presumed_lines.push_back(static_cast<u32>(static_cast<std::int64_t>(line) + adjustment.delta));
    if (flat.has_location_builtin) {
      const u32 name = adjustment.name.value_or(flat.file_names[at.file]);
      auto [file, fresh] = presumed_files.try_emplace(name, static_cast<u32>(r.presumed_files.size()));
      if (fresh) r.presumed_files.emplace_back(s.spellings.name(name));
      r.presumed_sites.push_back({file->second, at.offset - starts[line - 1] + 1});
    }
  };
  detail::OpenMpRequirements openmp_requirements(s.config.compatibility);
  auto emit_openmp = [&](std::size_t i, TokLoc site, std::span<const PTok> line) {
    const u32 index = static_cast<u32>(r.openmp_directives.size());
    auto& directive = r.openmp_directives.emplace_back();
    auto& tokens = directive.tokens;
    auto& locations = r.openmp_locs.emplace_back();
    tokens.reserve(line.size());
    locations.reserve(line.size());
    for (const PTok& token : line) {
      tokens.push_back({token.tok.kind, std::string(spelling(token.tok, s.spellings))});
      locations.push_back(token.loc);
    }
    openmp_requirements.observe(directive);
    emit(Tok{Tk::omp_directive, tok_flag::line_start, index}, i, site);
  };
  detail::Pragmas pragmas(s, flat, r);
  std::array<std::optional<u32>, 256> byte_literals;
  for (std::size_t i = 0; i < pp.size(); ++i) {
    pragmas.advance(i, emit_openmp);
    const PTok& p = pp[i];
    Tok tok = p.tok;
    switch (tok.kind) {
    case Tk::identifier: {
      std::string_view name = s.spellings.name(tok.payload);
      const auto keyword = c_language ? lex::c_keyword(name) : lex::keyword(name);
      const bool unavailable_float_type = s.config.compatibility == ast::Compatibility::clang &&
                                          (keyword == Tk::kw__Float32 || keyword == Tk::kw__Float64);
      if (keyword && !unavailable_float_type) tok = Tok{*keyword, tok.flags, 0};
      else tok.payload = tables.name(name);
      // `throw ( )` is C++17's empty dynamic exception specification, `noexcept(true)`
      // ([diff.cpp17.except]), which GNU headers still write (glibc's <math.h>) and GCC and Clang
      // keep as an extension. No expression is `()`, so the three tokens are nothing else
      // (docs/EXTENSIONS.md, #2117).
      if (!c_language && tok.kind == Tk::kw_throw && i + 2 < pp.size() && pp[i + 1].tok.kind == Tk::l_paren &&
          pp[i + 2].tok.kind == Tk::r_paren) {
        emit(Tok{Tk::kw_noexcept, tok.flags, 0}, i);
        if (r.openmp) pragmas.advance(i + 2, emit_openmp);
        i += 2;
        break;
      }
      emit(tok, i);
      break;
    }
    case Tk::embed: {
      // Materialize ordinary parser tokens so embeds work wherever an integer or comma
      // is allowed, including a single literal in an expression.
      bool first = true;
      for (unsigned char byte : s.spellings.resource(tok.payload)) {
        if (!first) emit(Tok{Tk::comma, 0, 0}, i);
        if (!byte_literals[byte]) {
          Literal l;
          l.spelling = std::to_string(byte);
          l.value = byte;
          l.base = byte == 0 ? 8 : 10;
          byte_literals[byte] = tables.literal(std::move(l));
        }
        emit(Tok{Tk::int_lit, first ? tok.flags : u8(0), *byte_literals[byte]}, i);
        first = false;
      }
      break;
    }
    case Tk::pp_number:
      tok.payload = literal(tok.payload);
      tok.kind = lex::classify_number(tables.literals[tok.payload], tables, report_at(i), language);
      // N3096 §6.4.4.2. Report once per expanded C token. Do not
      // diagnose an exact zero or a retained subnormal as underflow.
      if (c_language && tok.kind == Tk::float_lit) {
        const auto& number = tables.literals[tok.payload];
        if (!number.bad && number.float_suffix == lex::FloatSuffix::none &&
            number.rounded_to_zero(number.value, 0)) {
          if (s.config.compatibility == ast::Compatibility::gcc)
            report_at(i)(0, lex::LexDiag::c_double_underflow_gcc, 0, 0);
          if (s.config.compatibility == ast::Compatibility::clang)
            report_at(i)(0, lex::LexDiag::c_double_underflow_clang, 0, 0);
        }
      }
      emit(tok, i);
      break;
    case Tk::char_lit:
      tok.payload = literal(tok.payload);
      lex::evaluate_char(tables.literals[tok.payload], report_at(i));
      emit(tok, i);
      break;
    case Tk::string_lit: {
      // Phase 5: the run of adjacent string literals.
      std::size_t j = i;
      while (j + 1 < pp.size() && pp[j + 1].tok.kind == Tk::string_lit) ++j;
      std::vector<u32> ids;
      for (std::size_t k = i; k <= j; ++k) ids.push_back(literal(pp[k].tok.payload));
      std::vector<Literal*> run;
      for (u32 id : ids) run.push_back(&tables.literals[id]);
      lex::concatenate_strings(std::span<Literal*>(run), [&](std::size_t k, u32 offset, lex::LexDiag d, u64 a, u64 b) {
        report_at(i + k)(offset, d, a, b);
      }, language);
      for (std::size_t k = i; k <= j; ++k) {
        pragmas.advance(k, emit_openmp);
        Tok t = pp[k].tok;
        t.payload = ids[k - i];
        if (k > i) t.flags |= tok_flag::continued;
        emit(t, k);
      }
      i = j;
      break;
    }
    case Tk::pp_other:
      // [lex.pptoken]/3. Characters outside the basic character set (controls included) were
      // reported in phase 3.
      if (tok.payload >= 0x20 && tok.payload < 0x7F && tok.payload != '\'' && tok.payload != '"')
        report_at(i)(0, lex::LexDiag::stray_basic_character, tok.payload, 0);
      break;
    case Tk::hash:
    case Tk::hashhash: report_at(i)(0, lex::LexDiag::stray_token, std::to_underlying(tok.kind), 0); break;
    case Tk::header_name:
      // Phase 4 imports macros. The frontend still needs header-unit declarations.
      report_at(i)(0, lex::LexDiag::header_unit_unsupported, 0, 0);
      tok.payload = tables.name(s.spellings.name(tok.payload));
      emit(tok, i);
      break;
    default: emit(tok, i); break;
    }
  }
  if (r.openmp) pragmas.advance(pp.size(), emit_openmp);
  pragmas.finish();
  const Files::Content* main = s.files.content(flat.main);
  r.tokens.push_back(Tok{Tk::eof, tok_flag::line_start, 0});
  r.locs.push_back({0, 0, main ? static_cast<u32>(main->text.size()) : 0});
  // No builtin or invocation at EOF.
  if (flat.has_line_builtin || flat.has_location_builtin) r.presumed_lines.push_back(0);
  if (flat.has_location_builtin) r.presumed_sites.emplace_back();
  r.literals = std::move(tables.literals);
  for (FileId f : flat.files) r.files.push_back(s.files.path(f));
  for (u32 n : flat.file_names) r.file_names.emplace_back(s.spellings.name(n));
  r.expansions = flat.expansions;
  // Intern macro names after token names and literal suffixes to preserve their IDs.
  for (std::size_t i = 1; i < r.expansions.size(); ++i) {
    Expansion& e = r.expansions[i];
    e.macro = tables.name(s.spellings.name(e.macro));
  }
  r.names = std::move(tables.names);
  std::ranges::stable_sort(diags, {}, &std::pair<u64, Diag>::first);
  for (auto& [key, d] : diags) out.diags.push_back(d);
  return out;
}

namespace detail {

// Whether `next` printed right after `tail` would be lexed as another token: then `-E` separates
// them with a space.
bool would_paste(std::string_view tail, std::string_view next, lex::SourceLanguage language) {
  std::string text(tail);
  text += next;
  std::vector<lex::LexDiagnostic> ignored;
  lex::Source src(text, ignored);
  lex::Tables tables;
  lex::Lexer lx(src, tables, ignored, language);
  for (;;) {
    lex::PpToken t = lx.next();
    if (t.tok.kind == Tk::eof || t.begin > tail.size()) return true;
    if (t.begin == tail.size()) return false;
    if (t.end > tail.size()) return true;
  }
}

// Keep tokens separate in `-E` output when they were not adjacent in the source.
// Retain Clang-style spacing around a number and sign and a third `.` after two.
bool separate(std::string_view prev2, std::string_view prev, std::string_view next,
              lex::SourceLanguage language = lex::SourceLanguage::cxx) {
  bool number = !prev.empty() && ((prev[0] >= '0' && prev[0] <= '9') || (prev[0] == '.' && prev.size() > 1));
  if (number && (next == "+" || next == "-")) return true;
  // Keep the established C++ spelling. The C23 lexer checks whether an
  // apostrophe followed by a digit or nondigit would extend the number.
  if (language == lex::SourceLanguage::cxx && number && next.starts_with('\'')) return false;
  if (prev2 == "." && prev == "." && next.starts_with('.')) return true;
  return would_paste(prev, next, language);
}

}  // namespace detail

// `-E` output: each token on the line of its site, separated from the one before where it had
// whitespace or would otherwise paste; a line marker where the file changes or lines are skipped.
std::string print(Session& s, const Flat& flat) {
  const auto language = lex::source_language(s.config.standard);
  std::string out;
  std::map<u16, std::vector<u32>> lines;
  auto line_of = [&](u16 file, u32 offset) {
    auto it = lines.find(file);
    if (it == lines.end()) {
      const Files::Content* c = s.files.content(flat.files[file]);
      it = lines.emplace(file, line_starts(c ? std::string_view(c->text) : std::string_view())).first;
    }
    auto at = std::ranges::upper_bound(it->second, offset);
    u32 line = static_cast<u32>(at - it->second.begin());
    return std::pair{line, offset - *(at - 1) + 1};
  };
  auto site = [&](TokLoc l) {
    while (l.expansion != 0) {
      const Expansion& e = flat.expansions[l.expansion];
      l = TokLoc{e.site_file, e.parent, e.site_offset};
    }
    return l;
  };
  int cur_file = -1;
  u32 cur_line = 0;
  bool line_empty = true;
  std::string prev, prev2;  // the last two tokens printed
  TokLoc prev_loc;
  std::size_t prev_end = 0;
  // The line of the last `)` of the invocations printed on this line: tokens up to it stay here.
  u32 cont_line = 0;
  // Keep continuations, columns and spacing physical. Only an output marker
  // uses the presumed line and filename (N3096 §6.10.5, N3220 §6.10.6, [cpp.line]).
  Flat::LineDelta location{};
  auto select_location = [&](Flat::LineDelta next) {
    if (next.delta != location.delta || next.name != location.name) cur_file = -1;
    location = next;
  };
  auto marker = [&](u16 file, u32 line) {
    if (!out.empty() && out.back() != '\n') out += '\n';
    std::format_to(std::back_inserter(out), "# {} ", std::int64_t(line) + location.delta);
    detail::append_quoted_source_name(out, s.spellings.name(location.name.value_or(flat.file_names[file])));
    out += '\n';
    cur_file = file;
    cur_line = line;
    cont_line = 0;
    line_empty = true;
  };
  auto move_to = [&](u16 file, u32 line) {
    if (static_cast<int>(file) != cur_file || line < cur_line || line > cur_line + 8) {
      marker(file, line);
    } else {
      while (cur_line < line) {
        out += '\n';
        ++cur_line;
        line_empty = true;
      }
    }
  };
  auto close_line = [&](TokLoc l) {
    u32 best = 0;
    while (l.expansion != 0) {
      const Expansion& e = flat.expansions[l.expansion];
      if (e.kind == ExpansionKind::function && e.operand_a != 0) {
        TokLoc outer = site(l);
        best = std::max(best, line_of(outer.file, e.operand_a - 1).first);
      }
      l = TokLoc{e.site_file, e.parent, e.site_offset};
    }
    return best;
  };
  // Continuations waiting for the printer to reach their invocation's line: file, start, end.
  struct Armed {
    u16 file;
    u32 start, end;
  };
  std::vector<Armed> armed;
  auto fire = [&] {
    std::erase_if(armed, [&](const Armed& a) {
      if (static_cast<int>(a.file) != cur_file || a.start > cur_line) return false;
      if (a.start == cur_line) cont_line = std::max(cont_line, a.end);
      return true;
    });
  };
  std::size_t pass = 0;
  bool after_embed = false;
  u32 joined_line = 0;
  bool prev_resource = false;
  auto print_tok = [&](const PTok& t, bool directive_start) {
    TokLoc at = site(t.loc);
    auto [line, column] = line_of(at.file, at.offset);
    u32 expansion = t.loc.expansion;
    while (expansion != 0 && flat.expansions[expansion].kind != ExpansionKind::embed)
      expansion = flat.expansions[expansion].parent;
    const bool embed = expansion != 0;
    const bool resource = t.tok.kind == Tk::embed;
    const bool join = !directive_start && static_cast<int>(at.file) == cur_file &&
                      (embed || after_embed || line == joined_line);
    const bool begins_after_embed = !embed && after_embed && join;
    if (begins_after_embed) joined_line = line;
    else if (!join) joined_line = 0;
    if (directive_start) {
      // A directive starts its own line; in the middle of one (a _Pragma), as Clang prints it,
      // after a marker for the same line.
      if (!line_empty || static_cast<int>(at.file) != cur_file || line != cur_line) marker(at.file, line);
    } else if (join) {
      // Clang prints an embed's replacement at the current output position, followed
      // by the first following source line before resuming normal line placement.
    } else if (static_cast<int>(at.file) == cur_file && line > cur_line && line <= cont_line) {
      // Still on the line of an invocation that ended on a later line, as Clang prints it.
    } else if (static_cast<int>(at.file) != cur_file || line != cur_line) {
      if (static_cast<int>(at.file) == cur_file && line > cont_line && cont_line > cur_line) cur_line = cont_line;
      move_to(at.file, line);
    }
    fire();
    std::string_view bytes = resource ? std::as_const(s.spellings).resource(t.tok.payload) : std::string_view{};
    std::string text = resource ? std::to_string(static_cast<unsigned char>(bytes.front())) : spelling(t.tok, s.spellings);
    if (line_empty) {
      if (!directive_start && !embed) out.append(column > 1 ? column - 1 : 0, ' ');
    } else {
      bool adjacent = t.loc.expansion == 0 && prev_loc.expansion == 0 && t.loc.file == prev_loc.file &&
                      t.loc.offset == prev_end;
      bool space = (!resource && t.tok.has(tok_flag::space_before)) ||
                   (!resource && prev_resource && (embed || begins_after_embed));
      if (!space && !adjacent) space = detail::separate(prev2, prev, text, language);
      if (space) out += ' ';
    }
    out += text;
    for (unsigned char byte : resource ? bytes.substr(1) : std::string_view{}) {
      text = std::to_string(byte);
      out += ", ";
      out += text;
    }
    after_embed = embed;
    prev_resource = resource;
    line_empty = false;
    prev2 = std::exchange(prev, text);
    prev_loc = t.loc;
    prev_end = t.loc.offset + text.size();
    if (static_cast<int>(at.file) == cur_file) cont_line = std::max(cont_line, close_line(t.loc));
    if (cont_line < cur_line) cont_line = 0;
  };
  std::size_t boundary = 0, cont = 0, next_delta = 0;
  Flat::LineDelta token_location{};
  for (std::size_t i = 0; i <= flat.tokens.size(); ++i) {
    for (; cont < flat.continuations.size() && flat.continuations[cont].at == i; ++cont) {
      const Flat::Continuation& c = flat.continuations[cont];
      armed.push_back({c.file, line_of(c.file, c.start).first, line_of(c.file, c.end).first});
    }
    fire();  // an invocation on the current line (an empty one leaves no token to fire it)
    for (; boundary < flat.boundaries.size() && flat.boundaries[boundary] == i; ++boundary) cur_file = -1;
    for (; pass < flat.passthrough.size() && flat.passthrough[pass].location.at == i; ++pass) {
      select_location(flat.passthrough[pass].location);
      const auto& line = flat.passthrough[pass].tokens;
      for (std::size_t k = 0; k < line.size(); ++k) print_tok(line[k], k == 0);
      out += '\n';
      ++cur_line;
      line_empty = true;
    }
    if (i < flat.tokens.size()) {
      if (next_delta < flat.line_deltas.size() && flat.line_deltas[next_delta].at == i)
        token_location = flat.line_deltas[next_delta++];
      select_location(token_location);
      print_tok(flat.tokens[i], false);
    }
  }
  if (!out.empty() && out.back() != '\n') out += '\n';
  return out;
}

}  // namespace ycxx::pp
