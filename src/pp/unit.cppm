// Phase 4 of one translation unit ([cpp]): the main file and what it includes, as a tree of
// `FileRegion`s, each either computed or reused from the session's cache when its trace verifies
// against the current state (query-engine.md §B9).
//
// State and questions. The state is the macro table, the `#pragma once` set and, later, the
// `__COUNTER__` value. Every read of it goes through `ask`, which records the question in each
// region being computed whose own history (its directives and those of the regions it has
// included so far) did not decide the answer: those are the questions its entry state answered.
// A region's reads of the file system (include resolutions, contents) are recorded in every
// region being computed.
//
// Expansion ([cpp.replace], [cpp.rescan]) uses a stack of contexts per file: each macro
// replacement pushes its tokens and disables the macro until they are read; an identifier read
// while its macro is disabled is painted and never replaced. A file's end is a barrier: no
// expansion reads past it.
export module ycxx.pp:unit;

import std;
import ycxx.ast.target;
import ycxx.ast.typeops;
import ycxx.ast.types;
import ycxx.hash;
import ycxx.lex;
import :spell;
import :files;
import :region;
import :predefined;
import :cond;

export namespace ycxx::pp {

namespace detail {

inline lex::LineSplicing line_splicing(const Config& config) {
  return lex::source_language(config.standard) == lex::SourceLanguage::c &&
         config.compatibility == ast::Compatibility::spec
      ? lex::LineSplicing::adjacent : lex::LineSplicing::allow_whitespace;
}

// A classifier reports offsets in the logical spelling. Verify that the token
// is present at the claimed physical location before mapping a byte within it.
inline std::optional<u32> logical_spelling_start(const lex::Source& source, u32 at, std::string_view spelling) {
  const auto text = source.text();
  const auto logical = std::views::iota(u32{0}, u32(text.size()));
  const auto physical = [&](u32 i) { return source.physical(i); };
  const auto start = std::ranges::lower_bound(logical, at, {}, physical);
  if (start == logical.end() || physical(*start) != at || !text.substr(*start).starts_with(spelling))
    return std::nullopt;
  return *start;
}

inline std::optional<u32> physical_spelling_byte(const lex::Source& source, u32 at,
                                                 std::string_view spelling, u32 offset) {
  if (offset >= spelling.size()) return std::nullopt;
  const auto start = logical_spelling_start(source, at, spelling);
  if (!start) return std::nullopt;
  return source.physical(*start + offset);
}

}  // namespace detail

// What preprocessing shares across translation units: spellings, files, the configuration and
// the regions computed so far.
class Session {
public:
  explicit Session(Host& host, Config cfg = {})
      : files(host), build_time(now()), config(std::move(cfg)), config_fp(config.fingerprint()) {
    files.proposals = config.source_proposals();
  }
  Session(const Session&) = delete;

  // Held by whoever reads or extends the session (`Pp`, rendering a diagnostic, `-E`), so engine
  // workers can share it (#137). `Pp` runs without suspending, so it is never held across a wait.
  std::mutex mutex;
  Spellings spellings;
  Files files;
  // `__DATE__` and `__TIME__` ([cpp.predefined]): the session's start, the same for all its TUs.
  const std::pair<std::string, std::string> build_time;
  static std::pair<std::string, std::string> now() {
    auto t = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    auto days = std::chrono::floor<std::chrono::days>(t);
    std::chrono::year_month_day ymd{days};
    std::chrono::hh_mm_ss hms{t - days};
    static constexpr std::array<std::string_view, 12> months{"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                             "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    return {std::format("\"{} {:>2} {}\"", months[unsigned(ymd.month()) - 1], unsigned(ymd.day()), int(ymd.year())),
            std::format("\"{:02}:{:02}:{:02}\"", hms.hours().count(), hms.minutes().count(), hms.seconds().count())};
  }
  const Config config;
  const Fp128 config_fp;

  // Regions by file occurrence, each entry valid where its trace verifies.
  struct Key {
    FileId file{};
    u32 presumed = 0;
    u32 found_dir = 0;
    bool root = false;  // a main file: `#pragma once` there is diagnosed, not applied
    Fp128 content;
    bool system = false;  // a system header: its warnings are dropped
    bool included_in_module_group = false;
    auto operator<=>(const Key&) const = default;
  };
  std::map<Key, std::vector<std::shared_ptr<const FileRegion>>> cache;

  // How many regions were computed and how many reused, for tests and status.
  struct Stats {
    u32 computed = 0;
    u32 reused = 0;
  } stats;

  // The predefined macros and the command line's, as the text of `<built-in>` ([cpp.predefined]).
  std::string builtin_text() const {
    const auto env = config.effective_target_env();
    std::string s = lex::source_language(config.standard) == lex::SourceLanguage::c
        ? c23_predefined_text(*config.target, config.freestanding, config.pic, config.compatibility,
                              env, config.target_version)
        : predefined_text(*config.target, config.freestanding, config.pic, config.compatibility,
                          config.exceptions_enabled, config.rtti_enabled, env, config.target_version);
    if (config.openmp && config.compatibility == ast::Compatibility::clang)
      s += "#define __YCXX_OPENMP_CLANG_COMPAT__ 1\n";
    if (config.openmp && config.compatibility == ast::Compatibility::gcc)
      s += "#define __YCXX_OPENMP_GCC_COMPAT__ 1\n";
    for (const auto& [name, value] : config.macros) {
      if (value) s += std::format("#define {} {}\n", name, *value);
      else s += std::format("#undef {}\n", name);
    }
    return s;
  }
};

// A translation unit's regions: the predefined macros, then the main file, each with where its
// bindings' definitions are.
struct Tree {
  std::shared_ptr<const FileRegion> builtins;
  std::shared_ptr<const FileRegion> main;
  std::vector<RootBinding> builtins_bindings;
  std::vector<RootBinding> main_bindings;
};

inline constexpr std::size_t max_include_depth = 200;

class Unit {
  struct HeaderMacro {
    std::shared_ptr<const MacroDef> definition;
    bool active;
    bool imported;
  };
  struct MacroHistory {
    std::vector<HeaderMacro> definitions;
    bool clang_local_override = false;
  };
  struct HeaderUnit {
    Tree tree;
    std::map<u32, MacroHistory> macros;
  };
  // An empty entry identifies a header on the current import stack.
  using HeaderUnits = std::map<FileId, std::optional<HeaderUnit>>;

public:
  explicit Unit(Session& s) : Unit(s, nullptr, 0) {}

  Tree run(FileId main, std::string_view presumed, u32 found_dir = includer_dir, bool system = false) {
    Tree t;
    FileId b = s_->files.id("<built-in>");
    s_->files.set_content(b, s_->builtin_text());
    t.builtins = enter_root(b, "<built-in>", t.builtins_bindings);
    if (fatal_) return t;
    if (header_depth_ != 0) {
      track_local_macros_ = true;
      cacheable_ = false;
    }
    t.main = enter_root(main, presumed, t.main_bindings, found_dir, system);
    return t;
  }

private:
  lex::SourceLanguage language() const { return lex::source_language(s_->config.standard); }

  Unit(Session& s, HeaderUnits* headers, std::size_t header_depth)
      : s_(&s), headers_(headers ? headers : &root_headers_), header_depth_(header_depth) {
    using enum MacroDef::Dynamic;
    for (auto [name, kind] : {std::pair{"__LINE__", line}, {"__FILE__", file}, {"__COUNTER__", counter},
                              {"__DATE__", date}, {"__TIME__", time}, {"__has_builtin", has_builtin}}) {
      auto d = std::make_shared<MacroDef>();
      d->name = s_->spellings.name(name);
      d->dynamic = kind;
      d->file = s_->files.id("<built-in>");
      d->file_name = s_->spellings.name("<built-in>");
      d->fp = Hasher{}.bytes("dynamic").bytes(name).finish();
      macros_.emplace(d->name, std::move(d));
    }
  }

  struct Context {
    std::vector<PTok> toks;
    std::size_t pos = 0;
    std::optional<u32> macro;  // disabled while its tokens are read
    bool barrier = false;      // reading past it gives eof
    bool space_after = false;  // the token after it follows whitespace (a trailing placemarker's)
  };

  struct PasteSpelling {
    u32 left_size;
    TokLoc right;
  };

  struct Frame {
    FileId file{};
    u32 found_dir = includer_dir;
    bool system = false;  // a system header (Config::system_header); the main file never is
    std::string here;     // the directory of the real path
    std::string presumed;
    std::string_view text;  // the file's physical text
    std::vector<u32> line_starts;
    std::unique_ptr<lex::Source> src;
    lex::Tables tables;  // the lexer's scratch tables; tokens are moved to the session's
    std::vector<lex::LexDiagnostic> lex_diags;
    std::unique_ptr<lex::Lexer> lexer;
    std::deque<PTok> pending;
    std::vector<Context> contexts;
    std::unordered_map<u32, u32> active;  // disabled macros
    bool pending_space = false;
    u32 collecting = 0;  // invocations whose arguments are being collected
    FileRegion out;
    std::unordered_map<u32, PasteSpelling> condition_pastes;
    std::map<FileId, u16> file_index;
    // What this region's own history decided, and what it has asked already.
    std::unordered_set<u32> touched;
    std::set<FileId> once_touched;
    std::unordered_set<u32> asked_macro;
    std::set<FileId> asked_once;
    std::set<FileId> asked_content;
    std::unordered_set<u32> asked_defined;
    bool asked_counter = false, counter_touched = false, asked_time = false;
    u32 counter_entry = 0;
    // [cpp.line]: the presumed line is the physical one plus `line_delta`; `presumed_name` replaces
    // the presumed name.
    std::int32_t line_delta = 0;
    std::optional<std::string> presumed_name;
    // Conditional inclusion ([cpp.cond]): the open groups, and whether a #if's expression is being
    // replaced (where `defined` and the `__has_*` operators apply).
    struct Cond {
      bool taken = false;  // a group of this #if was included
      bool in_else = false;
      u32 offset = 0;      // of the #if
    };
    std::vector<Cond> conds;
    bool in_condition = false;
    bool in_embed_probe = false;
    unsigned embed_probe_depth = 0;
    bool in_embed_directive = false;
    bool in_global_module_fragment = false;
    bool in_module_group = false;  // the main file's group between the named and private markers
    bool diagnosed_global_module_text = false;
    u32 replacing_argument = 0;  // arguments being replaced ([cpp.subst]/1)
    // The include guard: 0 nothing yet; 1 inside `#ifndef guard`'s group; 2 after its #endif; -1
    // none.
    int guard_stage = 0;
    u32 guard = 0;
    std::vector<Question> asked_include;
    // Bindings: by name, and where each is as the includer sees it (the TU, for a root).
    std::unordered_map<u32, u32> binding_index;
    std::vector<Bound> parent_bounds;
    std::vector<RootBinding> root_bindings;
  };

  // --- regions ---------------------------------------------------------------------------------

  std::shared_ptr<const FileRegion> enter_root(FileId file, std::string_view presumed, std::vector<RootBinding>& bindings,
                                              u32 found_dir = includer_dir, bool system = false) {
    const Files::Content* c = s_->files.content(file);
    if (!c) return nullptr;
    std::vector<Bound> ignored;
    return enter(file, presumed, found_dir, system, *c, ignored, &bindings);
  }

  // The region of `file` here: a cached one whose trace verifies, or a new one. `bounds` gets its
  // bindings as the current region sees them, or `root` as the TU does.
  std::shared_ptr<const FileRegion> enter(FileId file, std::string_view presumed, u32 found_dir, bool system,
                                          const Files::Content& c, std::vector<Bound>& bounds,
                                          std::vector<RootBinding>* root = nullptr) {
    const bool included_in_module_group = !root && frames_.front()->in_module_group;
    Session::Key key{file, s_->spellings.name(presumed), found_dir, root != nullptr, c.fp, system,
                     included_in_module_group};
    if (auto it = cacheable_ ? s_->cache.find(key) : s_->cache.end(); it != s_->cache.end()) {
      for (const std::shared_ptr<const FileRegion>& r : it->second) {
        // The nesting limit is part of the value: a region reused deeper must still fit.
        if (frames_.size() + r->depth <= max_include_depth && verifies(*r)) {
          // Its bindings are the entry state's definitions.
          for (u32 name : r->bindings) {
            const MacroDef& d = *macros_.at(name);
            if (root) root->push_back({d.file, d.file_name, d.offset});
            else bounds.push_back(bound_for(frames_.size() - 1, name, d));
          }
          reuse(*r);
          ++s_->stats.reused;
          return r;
        }
      }
      // §B9: a guarded file included where its guard is defined is empty. That is a region too,
      // whose one question is the guard's, so it is not read again.
      for (const std::shared_ptr<const FileRegion>& r : it->second) {
        // Not when skipping it again would say something (a diagnostic, a pragma).
        if (!r->guard || !macros_.contains(*r->guard) || !r->diags.empty() || !r->passthrough.empty()) continue;
        auto empty = std::make_shared<FileRegion>();
        empty->file = file;
        empty->presumed = key.presumed;
        empty->content = c.fp;
        empty->files = {file};
        empty->file_names = {key.presumed};
        empty->trace = {Question{Ask::defined, *r->guard, 0, 0, 0, Fp128{1, 0}}};
        empty->guard = r->guard;
        empty->system = system;
        it->second.push_back(empty);
        reuse(*empty);
        ++s_->stats.reused;
        return empty;
      }
    }
    auto f = std::make_unique<Frame>();
    f->file = file;
    f->found_dir = found_dir;
    f->system = system;
    f->here = directory_of(s_->files.path(file));
    f->presumed = presumed;
    f->text = c.text;
    f->counter_entry = counter_;
    // Editor-view buffers may contain unsaved source. Do not write them to a CI artifact.
    f->src = std::make_unique<lex::Source>(c.text, f->lex_diags, s_->config.view == View::disk,
                                          detail::line_splicing(s_->config));
    f->lexer = std::make_unique<lex::Lexer>(*f->src, f->tables, f->lex_diags, language());
    f->out.file = file;
    f->out.presumed = key.presumed;
    f->out.content = c.fp;
    f->out.files = {file};
    f->out.file_names = {key.presumed};
    f->file_index.emplace(file, u16(0));
    frames_.push_back(std::move(f));
    process(*frames_.back());
    std::shared_ptr<const FileRegion> r = finish(*frames_.back());
    if (root) *root = std::move(frames_.back()->root_bindings);
    else bounds = std::move(frames_.back()->parent_bounds);
    frames_.pop_back();
    ++s_->stats.computed;
    // Replaying an imported definition into an enclosing region would lose its identity.
    // A complete main file can be reused: its trace verifies every header observation and
    // no later preprocessing reads the root's macro state.
    if (!r->fatal && (cacheable_ || (root && header_depth_ == 0))) s_->cache[key].push_back(r);
    return r;
  }

  bool verifies(const FileRegion& r) {
    for (const Question& q : r.trace) {
      if (answer(q) != q.answer) return false;
    }
    return true;
  }

  // The answer the current state gives to a question.
  Fp128 answer(const Question& q) {
    switch (q.ask) {
    case Ask::macro: {
      auto it = macros_.find(q.a);
      return it == macros_.end() ? Fp128{} : it->second->fp;
    }
    case Ask::once: return Fp128{once_.contains(FileId{q.a}) ? 1u : 0u, 0};
    case Ask::include:
    case Ask::embed_resource: {
      const auto kind = q.ask == Ask::embed_resource ? SearchKind::resource : SearchKind::header;
      IncludeForm form{(q.b & 1) != 0, (q.b & 2) != 0};
      std::string_view spelled = s_->spellings.name(q.a);
      auto r = resolve(s_->files, s_->config, spelled.substr(1, spelled.size() - 2), form,
                       directory_of(s_->files.path(FileId{q.c})), q.d, kind);
      return include_answer(r);
    }
    case Ask::content: {
      const Files::Content* c = s_->files.content(FileId{q.a});
      return c ? c->fp : Fp128{};
    }
    case Ask::defined: return Fp128{macros_.contains(q.a) ? 1u : 0u, 0};
    case Ask::counter: return Fp128{counter_, 0};
    case Ask::time: return time_answer();
    }
    std::unreachable();
  }

  Fp128 include_answer(const std::optional<Resolved>& r) const {
    if (!r) return {};
    return Hasher{}.bytes(s_->files.path(r->file)).uint(r->dir).finish();
  }

  // Applies a reused region's effects: its questions are asked here, its delta and `#pragma
  // once` marks are applied.
  void reuse(const FileRegion& r) {
    for (const Question& q : r.trace) ask(q);
    for (const MacroChange& m : r.delta) {
      if (m.def) macros_.insert_or_assign(m.name, m.def);
      else macros_.erase(m.name);
      touch(m.name);
    }
    for (FileId f : r.once) mark_once(f);
    if (r.counter > 0) {
      counter_ += r.counter;
      for (auto& fr : frames_) fr->counter_touched = true;
    }
  }

  std::shared_ptr<const FileRegion> finish(Frame& f) {
    FileRegion& r = f.out;
    for (const lex::LexDiagnostic& d : f.lex_diags) r.diags.push_back({0, d.offset, d.kind, d.args, 0, std::nullopt});
    // A system header's warnings are not reported (`hidden_in_system_header`); phases 5 and 6
    // drop theirs when flattened (:tu).
    r.system = f.system;
    if (f.system) std::erase_if(r.diags, [](const Diag& d) { return hidden_in_system_header(d.kind); });
    std::ranges::stable_sort(r.diags, {}, &Diag::offset);
    // The presumed locations of this occurrence ([cpp.line]).
    if (!r.lines.empty()) {
      for (Diag& d : r.diags) {
        auto l = std::ranges::upper_bound(r.lines, d.offset, {}, &FileRegion::Line::at);
        if (l == r.lines.begin()) continue;
        --l;
        d.presumed_line = static_cast<u32>(static_cast<std::int64_t>(physical_line(f, d.offset)) + l->delta);
        d.presumed_name = l->name;
      }
    }
    std::vector<u32> names(f.touched.begin(), f.touched.end());
    std::ranges::sort(names);
    for (u32 n : names) {
      auto it = macros_.find(n);
      r.delta.push_back({n, it == macros_.end() ? nullptr : it->second});
    }
    r.once.assign(f.once_touched.begin(), f.once_touched.end());
    r.counter = counter_ - f.counter_entry;
    r.fatal = fatal_;
    for (const Include& i : r.includes)
      if (i.region) r.depth = std::max(r.depth, i.region->depth + 1);
    return std::make_shared<const FileRegion>(std::move(r));
  }

  // --- questions and state ---------------------------------------------------------------------

  // Records a question in each region being computed, innermost first, until one whose own
  // history decided the answer.
  void ask(const Question& q) {
    for (std::size_t k = frames_.size(); k-- > 0;) {
      Frame& f = *frames_[k];
      switch (q.ask) {
      case Ask::macro:
        if (f.touched.contains(q.a)) return;
        if (!f.asked_macro.insert(q.a).second) continue;
        break;
      case Ask::once:
        if (f.once_touched.contains(FileId{q.a})) return;
        if (!f.asked_once.insert(FileId{q.a}).second) continue;
        break;
      case Ask::content:
        if (!f.asked_content.insert(FileId{q.a}).second) continue;
        break;
      case Ask::defined:
        if (f.touched.contains(q.a)) return;
        if (!f.asked_defined.insert(q.a).second) continue;
        break;
      case Ask::counter:
        if (f.counter_touched) return;
        if (std::exchange(f.asked_counter, true)) continue;
        break;
      case Ask::time:
        if (std::exchange(f.asked_time, true)) continue;
        break;
      case Ask::include:
      case Ask::embed_resource:
        if (std::ranges::contains(f.asked_include, q)) continue;
        f.asked_include.push_back(q);
        break;
      }
      f.out.trace.push_back(q);
    }
  }

  std::shared_ptr<const MacroDef> macro_definition(u32 name) const {
    auto it = macros_.find(name);
    if (header_macros_.empty()) return it == macros_.end() ? nullptr : it->second;
    auto history = header_macros_.find(name);
    if (history == header_macros_.end()) return it == macros_.end() ? nullptr : it->second;
    const bool clang = s_->config.compatibility == ast::Compatibility::clang;
    if (it != macros_.end() && (!clang || history->second.clang_local_override)) return it->second;
    for (const HeaderMacro& macro : history->second.definitions | std::views::reverse)
      if (macro.active && macro.imported) return macro.definition;
    return it == macros_.end() ? nullptr : it->second;
  }

  std::shared_ptr<const MacroDef> lookup(u32 name) {
    auto def = macro_definition(name);
    ask(Question{Ask::macro, name, 0, 0, 0, def ? def->fp : Fp128{}});
    return def;
  }

  bool same_clang_macro_at_expansion(const MacroDef& left, const MacroDef& right) const {
    if (!left.function_like || !right.function_like || left.va_name || right.va_name)
      return left.same_as(right);
    // Clang also accepts a replacement token that names the same parameter position.
    return left.same_replacement_as(right, [&](const Tok& a, const Tok& b) {
      if (a.payload == b.payload) return true;
      const auto position = param(left, a);
      return position && position == param(right, b);
    });
  }

  bool imported_macro_disagrees(u32 name, const MacroDef& selected, bool replacing) const {
    const auto history = header_macros_.find(name);
    if (history == header_macros_.end()) return false;
    if (replacing && history->second.clang_local_override) return false;
    const auto imported = [](const HeaderMacro& macro) { return macro.active && macro.imported; };
    const auto& definitions = history->second.definitions;
    if (!replacing || s_->config.compatibility != ast::Compatibility::clang)
      return std::ranges::any_of(definitions, [&](const HeaderMacro& macro) {
        return imported(macro) && !macro.definition->same_as(selected);
      });

    // Equal spelling and equal position can each match a different definition. Compare all
    // active candidates so the selected expansion does not hide a disagreement between them.
    const auto local = macros_.find(name);
    for (auto current = definitions.begin(); current != definitions.end(); ++current) {
      if (!imported(*current)) continue;
      if (local != macros_.end() && !same_clang_macro_at_expansion(*current->definition, *local->second)) return true;
      for (auto prior = definitions.begin(); prior != current; ++prior)
        if (imported(*prior) && !same_clang_macro_at_expansion(*current->definition, *prior->definition)) return true;
    }
    return false;
  }

  bool allow_macro_replacement(Frame& f, const PTok& name, const MacroDef& selected) {
    if (header_macros_.empty() || !imported_macro_disagrees(selected.name, selected, true)) return true;
    const bool clang = s_->config.compatibility == ast::Compatibility::clang;
    report(f, name, clang ? lex::LexDiag::imported_macro_ambiguous : lex::LexDiag::imported_macro_conflict);
    return clang;
  }

  bool has_imported_object_macro(u32 name) const {
    if (auto history = header_macros_.find(name); history != header_macros_.end())
      return std::ranges::any_of(history->second.definitions, [](const HeaderMacro& macro) {
        return macro.active && macro.imported && !macro.definition->function_like;
      });
    return false;
  }

  // Where `d`, the definition of `name`, is as region `k` sees it: in one of its files if its own
  // history defined it, else its binding.
  Bound bound_for(std::size_t k, u32 name, const MacroDef& d) {
    Frame& f = *frames_[k];
    if (f.touched.contains(name)) return Bound{file_index(f, d.file, d.file_name), d.offset, false, 0};
    return Bound{0, 0, true, bind(k, name, d)};
  }
  // Region `k`'s binding of `name`, made when it first uses the entry state's definition.
  u32 bind(std::size_t k, u32 name, const MacroDef& d) {
    Frame& f = *frames_[k];
    if (auto it = f.binding_index.find(name); it != f.binding_index.end()) return it->second;
    u32 b = static_cast<u32>(f.out.bindings.size());
    contract_assert(b < bound_file);
    f.out.bindings.push_back(name);
    f.binding_index.emplace(name, b);
    if (k == 0) f.root_bindings.push_back({d.file, d.file_name, d.offset});
    else f.parent_bounds.push_back(bound_for(k - 1, name, d));
    return b;
  }

  // A change of the state by the innermost region is a change by every enclosing one.
  void touch(u32 name) {
    for (auto& f : frames_) f->touched.insert(name);
  }
  void mark_once(FileId file) {
    once_.insert(file);
    for (auto& f : frames_) f->once_touched.insert(file);
  }

  // --- reading tokens --------------------------------------------------------------------------

  void report(Frame& f, u32 offset, lex::LexDiag kind, u64 a = 0, u64 b = 0) {
    f.out.diags.push_back({0, offset, kind, {a, b}, 0, std::nullopt});
  }
  // At a token's site in the file: a replaced token is reported where its expansion began, but a
  // token written in a macro's argument where it is written.
  void report(Frame& f, const PTok& at, lex::LexDiag kind, u64 a = 0, u64 b = 0) { report(f, written(f, at), kind, a, b); }
  // Where a token is in the file: its site, but for a token written in a macro's argument where
  // it is written.
  static u32 written(const Frame& f, const PTok& t) {
    TokLoc l = t.loc;
    while (l.expansion != 0) {
      const Expansion& e = f.out.expansions[l.expansion];
      if (e.kind == ExpansionKind::argument && l.file == 0) return l.offset;
      l = TokLoc{e.site_file, e.parent, e.site_offset};
    }
    return l.offset;
  }

  // A classifier offset is in the logical spelling. Follow any paste to the
  // operand that supplies the byte, then map it to this file's physical text.
  u32 condition_site(const Frame& f, const PTok& t, u32 offset) const {
    const u32 fallback = written(f, t);
    if (offset == 0) return fallback;
    std::string_view spelling = s_->spellings.literal(t.tok.payload).spelling;
    TokLoc loc = t.loc;
    while (loc.expansion != 0 && f.out.expansions[loc.expansion].kind == ExpansionKind::paste) {
      const auto found = f.condition_pastes.find(loc.expansion);
      if (found == f.condition_pastes.end()) return fallback;
      const auto& paste = found->second;
      if (paste.left_size >= spelling.size()) return fallback;
      if (offset < paste.left_size) {
        spelling = spelling.substr(0, paste.left_size);
        loc.expansion = f.out.expansions[loc.expansion].parent;
      } else {
        spelling.remove_prefix(paste.left_size);
        offset -= paste.left_size;
        loc = paste.right;
      }
    }
    // Phase-4 diagnostics use the current file and its presumed locations.
    if (loc.file != 0) return fallback;
    return detail::physical_spelling_byte(*f.src, loc.offset, spelling, offset).value_or(fallback);
  }

  static u32 site(const Frame& f, const PTok& t) {
    TokLoc l = t.loc;
    while (l.expansion != 0) {
      const Expansion& e = f.out.expansions[l.expansion];
      l = TokLoc{e.site_file, e.parent, e.site_offset};
    }
    return l.offset;
  }

  // A lexer token as a phase-4 token: spellings moved to the session's table.
  PTok convert(Frame& f, const lex::PpToken& t) {
    PTok p{t.tok, TokLoc{0, 0, f.src->physical(t.begin)}, false};
    switch (t.tok.kind) {
    case Tk::identifier:
    case Tk::header_name: p.tok.payload = s_->spellings.name(f.tables.names[t.tok.payload]); break;
    case Tk::pp_number:
    case Tk::char_lit:
    case Tk::string_lit: {
      Literal l = f.tables.literals[t.tok.payload];
      if (l.ud_suffix != lex::no_name) l.ud_suffix = s_->spellings.name(f.tables.names[l.ud_suffix]);
      p.tok.payload = s_->spellings.literal(std::move(l));
      break;
    }
    default: break;
    }
    return p;
  }

  // The next token of the file, unexpanded and uninterpreted.
  PTok lex_next(Frame& f, bool header_name = false) {
    if (!f.pending.empty()) {
      PTok t = f.pending.front();
      f.pending.pop_front();
      return t;
    }
    return convert(f, header_name ? f.lexer->next_header_name() : f.lexer->next());
  }
  const PTok& peek(Frame& f, std::size_t n, bool header_name = false) {
    while (f.pending.size() <= n) f.pending.push_back(convert(f, header_name ? f.lexer->next_header_name() : f.lexer->next()));
    return f.pending[n];
  }
  static bool same_line(const PTok& t) { return t.tok.kind != Tk::eof && !t.tok.has(tok_flag::line_start); }
  bool is_name(const PTok& t, std::string_view s) const {
    return t.tok.kind == Tk::identifier && s_->spellings.name(t.tok.payload) == s;
  }

  // The rest of a directive's line; the next line's first token stays pending.
  std::vector<PTok> rest_of_line(Frame& f, bool header_probes = false) {
    std::vector<PTok> out;
    for (;;) {
      const bool after_probe = header_probes && out.size() >= 2 && out.back().tok.kind == Tk::l_paren &&
                               (is_name(out[out.size() - 2], "__has_embed") ||
                                is_name(out[out.size() - 2], "__has_include") ||
                                is_name(out[out.size() - 2], "__has_include_next"));
      PTok t = lex_next(f, after_probe);
      if (!same_line(t)) {
        f.pending.push_front(t);
        return out;
      }
      out.push_back(t);
    }
  }

  // [cpp.pre]/2: `#`, or `import`, `module` or `export` followed on the same line by the right
  // token.
  // `base` is how many tokens are pending before the ones after `t`.
  bool introduces_directive(Frame& f, const PTok& t, std::size_t base = 0) {
    if (t.tok.kind == Tk::hash) return true;
    if (language() == lex::SourceLanguage::c) return false;
    std::size_t at = base;
    PTok word = t;
    if (is_name(t, "export")) {
      const PTok& n = peek(f, base);
      if (!same_line(n) || !(is_name(n, "import") || is_name(n, "module"))) return false;
      word = n;
      at = base + 1;
    }
    if (is_name(word, "import")) {
      const PTok& n = peek(f, at, true);
      return same_line(n) && (n.tok.kind == Tk::header_name || n.tok.kind == Tk::less ||
                              n.tok.kind == Tk::identifier || n.tok.kind == Tk::colon);
    }
    if (is_name(word, "module")) {
      const PTok& n = peek(f, at);
      return same_line(n) && (n.tok.kind == Tk::identifier || n.tok.kind == Tk::colon || n.tok.kind == Tk::semi);
    }
    return false;
  }

  // [cpp.pre]: check the raw line before macro replacement can remove its tokens.
  void diagnose_global_module_text(Frame& f, const PTok& token) {
    if (s_->config.compatibility != ast::Compatibility::spec || !f.in_global_module_fragment ||
        f.diagnosed_global_module_text) return;
    report(f, token, lex::LexDiag::global_module_text);
    f.diagnosed_global_module_text = true;
  }

  // The next token to rescan: from the innermost context, else from the file, where directives are
  // carried out.
  PTok read(Frame& f) {
    while (!f.contexts.empty()) {
      Context& c = f.contexts.back();
      if (c.pos < c.toks.size()) return with_pending_space(f, c.toks[c.pos++]);
      if (c.barrier) return PTok{Tok{Tk::eof, 0, 0}, {}, false};
      if (c.space_after) f.pending_space = true;
      if (c.macro) {
        if (--f.active[*c.macro] == 0) f.active.erase(*c.macro);
      }
      f.contexts.pop_back();
    }
    for (;;) {
      if (fatal_) return PTok{Tok{Tk::eof, tok_flag::line_start, 0}, {}, false};
      PTok t = lex_next(f);
      if (t.tok.kind != Tk::eof && t.tok.has(tok_flag::line_start) && introduces_directive(f, t)) {
        directive(f, t);
        continue;
      }
      if (t.tok.kind != Tk::eof && t.tok.has(tok_flag::line_start)) diagnose_global_module_text(f, t);
      return with_pending_space(f, t);
    }
  }
  // Whether the next token read comes from the file and starts a directive.
  bool directive_next(Frame& f) {
    for (auto it = f.contexts.rbegin(); it != f.contexts.rend(); ++it) {
      if (it->pos < it->toks.size() || it->barrier) return false;
    }
    if (fatal_) return false;
    PTok t = peek(f, 0);
    return t.tok.kind != Tk::eof && t.tok.has(tok_flag::line_start) && introduces_directive(f, t, 1);
  }
  static PTok with_pending_space(Frame& f, PTok t) {
    if (f.pending_space) {
      t.tok.flags |= tok_flag::space_before;
      f.pending_space = false;
    }
    return t;
  }

  // The identifiers protected by [cpp.pre] and [cpp.cond] during embed replacement.
  static bool embed_macro_name(std::string_view name) {
    return name == "limit" || name == "prefix" || name == "suffix" || name == "if_empty";
  }

  // The next fully replaced token.
  PTok next(Frame& f) {
    for (;;) {
      PTok t = read(f);
      if (t.tok.kind != Tk::identifier) return t;
      std::string_view name = s_->spellings.name(t.tok.payload);
      if (f.in_embed_probe && language() == lex::SourceLanguage::cxx &&
          embed_macro_name(name) && is_defined(t.tok.payload)) {
        report(f, t, lex::LexDiag::embed_parameter_macro);
        return t;
      }
      if (t.painted) return t;
      if (f.in_condition && (name == "defined" || condition_operator(t.tok.payload) != CondOp::none)) {
        // A C macro argument can supply `defined` as an attribute name. Its
        // role is known when the enclosing conditional rescans the replacement.
        if (name == "defined" && f.replacing_argument != 0 && language() == lex::SourceLanguage::c) return t;
        if (!f.in_embed_probe) return condition(f, t);
        // A C probe can contain another probe in its limit expression. Finish
        // scanning the operand before deciding that this token is in that role.
        if (name != "__has_embed" || language() != lex::SourceLanguage::c)
          report(f, t, lex::LexDiag::embed_cond_operator);
        return t;
      }
      // _Pragma is carried out on rescanning, not while an argument is replaced ([cpp.pragma.op]).
      if (s_->spellings.name(t.tok.payload) == "_Pragma" && f.replacing_argument == 0) {
        if (f.guard_stage != 1) f.guard_stage = -1;
        pragma_operator(f, t);
        continue;
      }
      std::shared_ptr<const MacroDef> def = lookup(t.tok.payload);
      if (!def) return t;
      if (f.active.contains(def->name)) {
        t.painted = true;
        return t;
      }
      std::vector<Arg> args;
      if (def->function_like) {
        const bool object_conflict = has_imported_object_macro(def->name);
        if (object_conflict && !allow_macro_replacement(f, t, *def)) return t;
        PTok close;
        bool drop = false;
        auto a = invocation(f, t, *def, close, drop, object_conflict);
        if (!a) {
          if (drop) continue;
          return t;
        }
        args = std::move(*a);
        replace(f, t, *def, args, written(f, close) + 1);
        continue;
      }
      if (!allow_macro_replacement(f, t, *def)) return t;
      if (def->dynamic != MacroDef::Dynamic::none) return dynamic(f, t, *def);
      replace(f, t, *def, args, 0);
    }
  }

  u16 file_index(Frame& f, FileId file, u32 name) {
    auto [it, fresh] = f.file_index.emplace(file, u16(f.out.files.size()));
    if (fresh) {
      f.out.files.push_back(file);
      f.out.file_names.push_back(name);
    }
    return it->second;
  }

  // --- replacement ([cpp.replace], [cpp.subst], [cpp.stringize], [cpp.concat]) ------------------

  // An argument as written, its tokens unreplaced.
  struct Arg {
    std::vector<PTok> raw;
    // The variable arguments, left out of the invocation with the comma before them.
    bool omitted = false;
    // Its replacement, made once ([cpp.subst]/1) at its first use, whose argument expansion is
    // `tag`; later uses relocate it.
    std::optional<std::vector<PTok>> replaced;
    u32 tag = 0;
  };
  // A token of a replacement being built: a placemarker stands for an empty argument
  // ([cpp.concat]/2); `paste` marks a `##` operator of the replacement list.
  struct Item {
    PTok tok;
    bool placemarker = false;
    bool paste = false;
  };
  // Where the replacement list of a macro being replaced is: its file (or binding) and the base
  // its offsets are relative to.
  struct Where {
    u16 file = 0;
    u32 base = 0;
    u32 expansion = 0;
  };

  // [cpp.replace.general]/11: a function-like macro's name followed by `(` starts an invocation,
  // whose arguments run to the matching `)`; new-lines in it are whitespace. Nothing if the next
  // token is not `(` (it is read again), or if the invocation is ill-formed (reported; `drop`
  // when the name goes too, as it does when the invocation is unterminated). A directive ends
  // the search for `(`, as it ends a text line.
  std::optional<std::vector<Arg>> invocation(Frame& f, PTok& name, const MacroDef& def, PTok& close, bool& drop,
                                            bool checked_definition) {
    if (directive_next(f)) return std::nullopt;
    PTok n = read(f);
    if (n.tok.kind != Tk::l_paren || (!checked_definition && !allow_macro_replacement(f, name, def))) {
      f.contexts.push_back(Context{{n}, 0, std::nullopt, false});
      return std::nullopt;
    }
    std::vector<Arg> args(1);
    std::size_t depth = 0;
    const std::size_t named = def.params.size();
    ++f.collecting;
    struct Done {
      Frame& f;
      ~Done() { --f.collecting; }
    } done{f};
    for (;;) {
      PTok a = read(f);
      if (a.tok.kind == Tk::eof) {
        report(f, name, lex::LexDiag::invocation_unterminated);
        f.contexts.push_back(Context{{a}, 0, std::nullopt, false});
        drop = true;
        return std::nullopt;
      }
      if (a.tok.kind == Tk::l_paren) ++depth;
      else if (a.tok.kind == Tk::r_paren && depth-- == 0) {
        close = a;
        break;
      } else if (a.tok.kind == Tk::comma && depth == 0 && !(def.variadic && args.size() == named + 1)) {
        args.emplace_back();
        continue;
      }
      if (a.tok.has(tok_flag::line_start)) a.tok.flags = u8((a.tok.flags & ~tok_flag::line_start) | tok_flag::space_before);
      // [cpp.rescan]/2: a name read while its macro is disabled stays painted, even after the
      // macro is enabled again.
      if (a.tok.kind == Tk::identifier && f.active.contains(a.tok.payload)) a.painted = true;
      args.back().raw.push_back(a);
    }
    // [cpp.replace.general]/4: as many arguments as parameters; a variadic macro's variable
    // arguments may be omitted ([cpp.replace.general]/12).
    const std::size_t k = args.size();
    if (named == 0 && !def.variadic && k == 1 && args[0].raw.empty()) args.clear();
    // Ill-formed or not, the invocation ends at its `)`.
    f.out.continuations.push_back({static_cast<u32>(f.out.tokens.size()), site(f, name), site(f, close)});
    auto report_arity = [&](const PTok& at, lex::LexDiag kind) {
      const Bound binding = bound_for(frames_.size() - 1, def.name, def);
      // A reused region names the entry-state definition through a binding.
      const TokLoc definition{binding.outer ? u16(bound_file | binding.binding) : binding.file, 0,
                              binding.outer ? 0 : binding.offset};
      report(f, at, kind, named, args.size());
      f.out.diags.back().macro_arity = Diag::MacroArity{def.name, definition, def.variadic};
      name.rejected_macro_call = true;
    };
    if (k < named) {
      report_arity(name, lex::LexDiag::too_few_arguments);
      return std::nullopt;
    }
    if (def.variadic && k == named) args.emplace_back().omitted = true;
    if (args.size() > named + (def.variadic ? 1 : 0)) {
      const std::vector<PTok>& first = args[std::min(named, args.size() - 1)].raw;
      report_arity(first.empty() ? close : first.front(), lex::LexDiag::too_many_arguments);
      return std::nullopt;
    }
    return args;
  }

  // A macro's name is replaced by its replacement list, arguments substituted, and rescanned with
  // the macro disabled ([cpp.replace.general]/10–11, [cpp.rescan]).
  // `end` is 1 + the offset of the invocation's `)` in the file, which `-E` continues the line
  // after (0 for an object-like macro).
  void replace(Frame& f, const PTok& name, const MacroDef& def, std::span<Arg> args, u32 end) {
    Where w;
    w.expansion = static_cast<u32>(f.out.expansions.size());
    // A definition from the entry state is located through a binding, relative to its name.
    Bound where = bound_for(frames_.size() - 1, def.name, def);
    w.file = where.outer ? u16(bound_file | where.binding) : where.file;
    w.base = where.outer ? def.offset : 0;
    f.out.expansions.push_back(Expansion{def.function_like ? ExpansionKind::function : ExpansionKind::object, def.name,
                                         name.loc.expansion, name.loc.file, name.loc.offset, w.file, def.offset - w.base, end, 0});
    // [cpp.subst]/3: __VA_OPT__ is replaced when the variable arguments, replaced, are not empty.
    bool va = false;
    for (std::size_t i = 0; i < def.body.size(); ++i) {
      if (is_va_opt(def, def.body[i])) {
        va = !argument(f, def, w, args, def.params.size(), i, false).empty();
        break;
      }
    }
    std::vector<Item> items = substitute(f, def, w, args, 0, def.body.size(), va);
    Context c;
    c.macro = def.name;
    // A placemarker's whitespace goes to the token after it, as an empty replacement's does.
    bool space = false;
    for (const Item& i : items) {
      if (i.placemarker) {
        space = space || i.tok.tok.has(tok_flag::space_before);
        continue;
      }
      c.toks.push_back(i.tok);
      if (std::exchange(space, false)) c.toks.back().tok.flags |= tok_flag::space_before;
    }
    // The replacement takes the place of the name, and its whitespace.
    if (!c.toks.empty()) {
      Tok& first = c.toks.front().tok;
      first.flags = u8((first.flags & ~tok_flag::whitespace) | (name.tok.flags & tok_flag::whitespace));
    } else if (name.tok.has(tok_flag::space_before)) {
      f.pending_space = true;
    }
    c.space_after = space && !c.toks.empty();
    ++f.active[def.name];
    f.contexts.push_back(std::move(c));
  }

  TokLoc body_loc(const MacroDef& def, const Where& w, std::size_t i, u32 expansion) const {
    return TokLoc{w.file, expansion, def.offsets[i] - w.base};
  }

  // The parameter a replacement-list token names: its index, `params.size()` for the variable
  // arguments (`__VA_ARGS__`, or a named variadic parameter's name).
  std::optional<std::size_t> param(const MacroDef& def, const Tok& t) const {
    if (!def.function_like || t.kind != Tk::identifier) return std::nullopt;
    for (std::size_t k = 0; k < def.params.size(); ++k)
      if (def.params[k] == t.payload) return k;
    if (def.variadic && t.payload == (def.va_name ? *def.va_name : va_args_)) return def.params.size();
    return std::nullopt;
  }
  bool is_va_opt(const MacroDef& def, const Tok& t) const {
    return def.variadic && t.kind == Tk::identifier && t.payload == va_opt_;
  }
  // The `)` closing `__VA_OPT__(` at `i` (checked balanced at definition).
  static std::size_t va_opt_end(const MacroDef& def, std::size_t i) {
    std::size_t depth = 0;
    for (std::size_t j = i + 1; j < def.body.size(); ++j) {
      if (def.body[j].kind == Tk::l_paren) ++depth;
      else if (def.body[j].kind == Tk::r_paren && --depth == 0) return j;
    }
    std::unreachable();
  }

  // Argument `p` for its use at replacement-list token `at`: its tokens in an expansion of kind
  // argument, fully replaced unless `raw` ([cpp.subst]/1).
  std::vector<PTok> argument(Frame& f, const MacroDef& def, const Where& w, std::span<Arg> args, std::size_t p,
                             std::size_t at, bool raw) {
    u32 ae = static_cast<u32>(f.out.expansions.size());
    TokLoc site = body_loc(def, w, at, w.expansion);
    f.out.expansions.push_back(Expansion{ExpansionKind::argument, def.name, w.expansion, site.file, site.offset, w.file,
                                         def.offset - w.base, static_cast<u32>(p), raw});
    Arg& a = args[p];
    if (raw) {
      std::vector<PTok> toks = a.raw;
      for (PTok& t : toks) t.loc.expansion = ae;
      return toks;
    }
    if (!a.replaced) {
      std::vector<PTok> toks = a.raw;
      for (PTok& t : toks) t.loc.expansion = ae;
      ++f.replacing_argument;
      a.replaced = expand_line(f, std::move(toks));
      --f.replacing_argument;
      a.tag = ae;
      return *a.replaced;
    }
    std::vector<PTok> toks = *a.replaced;
    for (PTok& t : toks)
      if (t.loc.expansion == a.tag) t.loc.expansion = ae;
    return toks;
  }

  // [cpp.subst], [cpp.stringize], [cpp.concat] over replacement-list tokens [b, end).
  std::vector<Item> substitute(Frame& f, const MacroDef& def, const Where& w, std::span<Arg> args, std::size_t b,
                               std::size_t end, bool va) {
    std::vector<Item> out;
    const std::vector<Tok>& body = def.body;
    auto is_paste = [&](std::size_t j) { return j >= b && j < end && body[j].kind == Tk::hashhash; };
    for (std::size_t i = b; i < end; ++i) {
      const Tok& t = body[i];
      const u8 ws = t.flags & tok_flag::whitespace;
      if (def.function_like && t.kind == Tk::hash && i + 1 < end) {
        const Tok& n = body[i + 1];
        std::string text;
        if (is_va_opt(def, n)) {
          std::size_t j = va_opt_end(def, i + 1);
          std::vector<PTok> toks;
          if (va)
            for (const Item& it : substitute(f, def, w, args, i + 3, j, va))
              if (!it.placemarker) toks.push_back(it.tok);
          text = stringize(toks);
          i = j;
        } else {
          std::size_t p = *param(def, n);
          text = stringize(args[p].raw);
          i += 1;
        }
        PTok s = string_token(f, text, body_loc(def, w, i, w.expansion));
        s.tok.flags = ws;
        s.loc = body_loc(def, w, i, w.expansion);
        out.push_back({s});
        continue;
      }
      if (is_va_opt(def, t)) {
        std::size_t j = va_opt_end(def, i);
        std::vector<Item> content;
        if (va) content = substitute(f, def, w, args, i + 2, j, va);
        if (content.empty()) content.push_back(Item{PTok{Tok{}, body_loc(def, w, i, w.expansion), false}, true, false});
        content.front().tok.tok.flags = u8((content.front().tok.tok.flags & ~tok_flag::whitespace) | ws);
        out.insert(out.end(), content.begin(), content.end());
        i = j;
        continue;
      }
      // GNU comma elision (docs/EXTENSIONS.md): in `, ## __VA_ARGS__` the `##` pastes nothing,
      // and the comma goes too when the variable arguments are omitted, or empty in a macro
      // that has only them.
      if (t.kind == Tk::comma && is_paste(i + 1) && i + 2 < end && param(def, body[i + 2]) == def.params.size()) {
        const Arg& va = args[def.params.size()];
        if (va.raw.empty() && (va.omitted || def.params.empty())) {
          i += 2;
          continue;
        }
        out.push_back(Item{PTok{t, body_loc(def, w, i, w.expansion), false}, false, false});
        // The variable arguments follow the comma unreplaced, as an operand of `##` is, with the
        // whitespace they were written with rather than the replacement list's.
        std::vector<PTok> toks = argument(f, def, w, args, def.params.size(), i + 2, true);
        i += 2;
        if (toks.empty()) {
          out.push_back(Item{PTok{Tok{Tk::eof, 0, 0}, body_loc(def, w, i, w.expansion), false}, true, false});
          continue;
        }
        for (PTok& a : toks) out.push_back({a});
        continue;
      }
      if (auto p = param(def, t)) {
        bool raw = is_paste(i - 1) || is_paste(i + 1);
        std::vector<PTok> toks = argument(f, def, w, args, *p, i, raw);
        if (toks.empty()) {
          out.push_back(Item{PTok{Tok{Tk::eof, ws, 0}, body_loc(def, w, i, w.expansion), false}, true, false});
          continue;
        }
        toks.front().tok.flags = u8((toks.front().tok.flags & ~tok_flag::whitespace) | ws);
        for (PTok& a : toks) out.push_back({a});
        continue;
      }
      out.push_back(Item{PTok{t, body_loc(def, w, i, w.expansion), false}, false, t.kind == Tk::hashhash});
    }
    return paste(f, std::move(out));
  }

  // [cpp.concat]/3: each `##` is deleted and the tokens around it concatenated; placemarkers
  // vanish into their neighbours.
  std::vector<Item> paste(Frame& f, std::vector<Item> items) {
    std::vector<Item> out;
    for (std::size_t k = 0; k < items.size(); ++k) {
      if (!items[k].paste || out.empty() || k + 1 == items.size()) {
        out.push_back(items[k]);
        continue;
      }
      const PTok op = items[k].tok;
      Item rhs = items[++k];
      Item& lhs = out.back();
      if (rhs.placemarker) continue;
      if (lhs.placemarker) {
        u8 ws = lhs.tok.tok.flags & tok_flag::whitespace;
        lhs = rhs;
        lhs.tok.tok.flags = u8((lhs.tok.tok.flags & ~tok_flag::whitespace) | ws);
        lhs.paste = false;
        continue;
      }
      std::string text = spelling(lhs.tok.tok, s_->spellings);
      const u32 left_size = u32(text.size());
      text += spelling(rhs.tok.tok, s_->spellings);
      auto r = lex_one(text);
      if (!r) {
        report(f, op, lex::LexDiag::paste_invalid);
        rhs.paste = false;
        out.push_back(rhs);
        continue;
      }
      // ast.md §8.6: spelled where the first operand is, in an expansion of kind paste.
      u32 pe = static_cast<u32>(f.out.expansions.size());
      f.out.expansions.push_back(Expansion{ExpansionKind::paste, 0, lhs.tok.loc.expansion, lhs.tok.loc.file,
                                           lhs.tok.loc.offset, rhs.tok.loc.file, rhs.tok.loc.offset, 0, 0});
      if ((f.in_condition || f.in_embed_probe || f.in_embed_directive) && language() == lex::SourceLanguage::c)
        f.condition_pastes.emplace(pe, PasteSpelling{left_size, rhs.tok.loc});
      r->tok.flags = u8((r->tok.flags & ~tok_flag::whitespace) | (lhs.tok.tok.flags & tok_flag::whitespace));
      r->loc = TokLoc{lhs.tok.loc.file, pe, lhs.tok.loc.offset};
      lhs.tok = *r;
    }
    return out;
  }

  // [cpp.stringize]/2: the spellings, one space where there was whitespace, `"` and `\` escaped
  // inside string and character literals.
  std::string stringize(std::span<const PTok> toks) const {
    std::string s = "\"";
    for (std::size_t k = 0; k < toks.size(); ++k) {
      const Tok& t = toks[k].tok;
      if (k > 0 && t.has(tok_flag::whitespace)) s += ' ';
      std::string text = spelling(t, s_->spellings);
      if (t.kind == Tk::string_lit || t.kind == Tk::char_lit) {
        for (char c : text) {
          if (c == '\n') {  // in a raw string literal written across lines
            s += "\\n";
            continue;
          }
          if (c == '"' || c == '\\') s += '\\';
          s += c;
        }
      } else {
        s += text;
      }
    }
    return s + '"';
  }

  // [cpp.stringize]/2: the string literal stringizing made; one that is not valid is diagnosed and
  // kept as it is spelled, without a value.
  PTok string_token(Frame& f, const std::string& text, TokLoc at) {
    if (auto s = lex_one(text)) {
      s->loc = at;
      return *s;
    }
    report(f, PTok{Tok{}, at, false}, lex::LexDiag::stringize_invalid);
    Literal l;
    l.spelling = text;
    l.bad = true;
    return PTok{Tok{Tk::string_lit, 0, s_->spellings.literal(std::move(l))}, at, false};
  }

  // The one preprocessing token `text` spells, or nothing if it spells none or several.
  std::optional<PTok> lex_one(std::string_view text) {
    std::vector<lex::LexDiagnostic> diags;
    lex::Source src(text, diags, false, detail::line_splicing(s_->config));
    lex::Tables tables;
    lex::Lexer lx(src, tables, diags, language());
    lex::PpToken t = lx.next();
    if (t.tok.kind == Tk::eof || t.begin != 0 || t.end != text.size() || lx.next().tok.kind != Tk::eof || !diags.empty())
      return std::nullopt;
    PTok p{t.tok, {}, false};
    p.tok.flags &= tok_flag::alt;
    switch (t.tok.kind) {
    case Tk::identifier: p.tok.payload = s_->spellings.name(tables.names[t.tok.payload]); break;
    case Tk::pp_number:
    case Tk::char_lit:
    case Tk::string_lit: {
      Literal l = tables.literals[t.tok.payload];
      if (l.ud_suffix != lex::no_name) l.ud_suffix = s_->spellings.name(tables.names[l.ud_suffix]);
      p.tok.payload = s_->spellings.literal(std::move(l));
      break;
    }
    default: break;
    }
    return p;
  }

  // --- the file --------------------------------------------------------------------------------

  void process(Frame& f) {
    for (;;) {
      PTok t = next(f);
      if (t.tok.kind == Tk::eof) break;
      if (f.guard_stage != 1) f.guard_stage = -1;
      f.out.tokens.push_back(t);
    }
    // [cpp.cond]/? each #if is matched by an #endif in the same file.
    if (!fatal_)  // after a missing include, as Clang and GCC do, nothing more is reported
      for (const Frame::Cond& c : f.conds) report(f, c.offset, lex::LexDiag::cond_unterminated);
    f.conds.clear();
    if (f.guard_stage == 2) f.out.guard = f.guard;
  }

  // --- directives ([cpp.pre]) ------------------------------------------------------------------

  void directive(Frame& f, const PTok& intro) {
    if (intro.tok.kind != Tk::hash) return module_line(f, intro);
    PTok d = lex_next(f);
    if (!same_line(d)) {  // the null directive
      f.pending.push_front(d);
      return;
    }
    std::string_view word = d.tok.kind == Tk::identifier ? s_->spellings.name(d.tok.payload) : std::string_view();
    // The include guard: only `#ifndef X` first, and its `#endif` last, at the outermost level;
    // any other directive there means the file is more than its guarded group.
    if (f.conds.empty() && !(f.guard_stage == 0 && word == "ifndef") && f.guard_stage != 1) f.guard_stage = -1;
    if (word == "include") return include(f, d, IncludeForm{false, false});
    if (word == "include_next") return include(f, d, IncludeForm{false, true});
    if (word == "define") return define(f, d);
    if (word == "undef") return undef(f, d);
    if (word == "pragma") return pragma(f, intro, d);
    if (word == "if" || word == "ifdef" || word == "ifndef") return cond_if(f, d, word);
    if (word == "elif" || word == "elifdef" || word == "elifndef" || word == "else" || word == "endif")
      return cond_else(f, d, word);
    if (word == "line") return line_directive(f, d);
    if (word == "error" || word == "warning") return diagnostic_directive(f, d, word == "error");
    if (word == "embed") return embed(f, intro, d);
    report(f, d, lex::LexDiag::invalid_directive);
    rest_of_line(f);
  }

  void extra_tokens(Frame& f, const std::vector<PTok>& rest, std::size_t from) {
    if (from < rest.size()) report(f, rest[from], lex::LexDiag::extra_tokens);
  }

  // The macro name of `#define` and `#undef`, or nothing after reporting why.
  std::optional<PTok> macro_name(Frame& f, const PTok& directive, const std::vector<PTok>& line) {
    if (line.empty()) {
      report(f, directive, lex::LexDiag::macro_name_missing);
      return std::nullopt;
    }
    const PTok& n = line[0];
    if (n.tok.kind != Tk::identifier) {
      report(f, n, lex::LexDiag::macro_name_not_identifier);
      return std::nullopt;
    }
    if (is_name(n, "defined")) {
      report(f, n, lex::LexDiag::macro_name_defined);
      return std::nullopt;
    }
    return n;
  }

  // --- dynamic macros, #line, #error, _Pragma, module lines --------------------------------------

  Fp128 time_answer() const { return Hasher{}.bytes(s_->build_time.first).bytes(s_->build_time.second).finish(); }

  // The physical line of an offset in the frame's file.
  u32 physical_line(Frame& f, u32 offset) {
    if (f.line_starts.empty()) f.line_starts = line_starts_of(f.text);
    return static_cast<u32>(std::ranges::upper_bound(f.line_starts, offset) - f.line_starts.begin());
  }
  static std::vector<u32> line_starts_of(std::string_view text) {
    std::vector<u32> starts{0};
    for (std::size_t i = 0; i < text.size(); ++i)
      if (text[i] == '\n' || (text[i] == '\r' && (i + 1 == text.size() || text[i + 1] != '\n')))
        starts.push_back(static_cast<u32>(i + 1));
    return starts;
  }
  // [cpp.predefined]: the replacement of a dynamic macro, in an expansion of kind builtin at the
  // name.
  PTok dynamic(Frame& f, const PTok& name, const MacroDef& def) {
    using enum MacroDef::Dynamic;
    if (def.dynamic == has_builtin) return this->has_builtin(f, name);
    u32 e = static_cast<u32>(f.out.expansions.size());
    f.out.expansions.push_back(Expansion{ExpansionKind::builtin, def.name, name.loc.expansion, name.loc.file, name.loc.offset,
                                         name.loc.file, name.loc.offset, 0, 0});
    std::string text;
    switch (def.dynamic) {
    case line: {
      // A token written in an argument is on its own line. A token from a function-like macro's
      // replacement uses its invocation's closing line, or the opening site in GCC mode.
      u32 at = site(f, name);
      for (TokLoc l = name.loc; l.expansion != 0;) {
        const Expansion& x = f.out.expansions[l.expansion];
        if (x.kind == ExpansionKind::argument && l.file == 0) {
          at = l.offset;
          break;
        }
        if (s_->config.compatibility != ast::Compatibility::gcc &&
            x.kind == ExpansionKind::function && x.operand_a != 0) {
          at = x.operand_a - 1;
          break;
        }
        l = TokLoc{x.site_file, x.parent, x.site_offset};
      }
      text = std::to_string(static_cast<std::int64_t>(physical_line(f, at)) + f.line_delta);
      break;
    }
    case file: detail::append_quoted_source_name(text, f.presumed_name ? *f.presumed_name : f.presumed); break;
    case counter:
      ask(Question{Ask::counter, 0, 0, 0, 0, Fp128{counter_, 0}});
      text = std::to_string(counter_++);
      for (auto& fr : frames_) fr->counter_touched = true;
      break;
    case date:
    case time:
      ask(Question{Ask::time, 0, 0, 0, 0, time_answer()});
      text = def.dynamic == date ? s_->build_time.first : s_->build_time.second;
      break;
    case has_builtin:
    case none: std::unreachable();
    }
    PTok t = lex_one(text).value();
    t.tok.flags = u8(name.tok.flags & tok_flag::whitespace);
    t.loc = TokLoc{name.loc.file, e, name.loc.offset};
    return t;
  }

  // [cpp.line]: `#line digit-sequence "s-char-sequence"(opt)`, after macro replacement.
  void line_directive(Frame& f, const PTok& d) {
    std::vector<PTok> line = expand_line(f, rest_of_line(f));
    const auto line_number = [&](const PTok& t) -> std::optional<u32> {
      if (t.tok.kind != Tk::pp_number) return std::nullopt;
      std::string_view spelling = s_->spellings.literal(t.tok.payload).spelling;
      // C23 N3096 §6.10.5/4–6 (N3220 §6.10.6/4–6) and C++ [cpp.line]
      // use a decimal digit sequence. Remove only separators between digits.
      std::string digits;
      if (spelling.find('\'') != std::string_view::npos) {
        const auto is_decimal = [](char c) { return c >= '0' && c <= '9'; };
        digits.reserve(spelling.size());
        for (std::size_t i = 0; i < spelling.size(); ++i) {
          const char c = spelling[i];
          if (c != '\'') {
            digits += c;
          } else if (i == 0 || i + 1 == spelling.size() ||
                     !is_decimal(spelling[i - 1]) || !is_decimal(spelling[i + 1])) {
            return std::nullopt;
          }
        }
        spelling = digits;
      }
      u32 value = 0;
      const auto end = spelling.data() + spelling.size();
      const auto [ptr, error] = std::from_chars(spelling.data(), end, value, 10);
      if (error != std::errc{} || ptr != end || value == 0 || value > 2147483647u) return std::nullopt;
      return value;
    };
    const auto number = line.empty() ? std::nullopt : line_number(line.front());
    if (!number) {
      report(f, line.empty() ? d : line[0], lex::LexDiag::line_bad_number);
      return;
    }
    std::optional<std::string> name;
    std::size_t used = 1;
    if (line.size() > 1) {
      const PTok& s = line[1];
      const std::string* lit = s.tok.kind == Tk::string_lit ? &s_->spellings.literal(s.tok.payload).spelling : nullptr;
      if (!lit || !lit->starts_with('"') || !lit->ends_with('"')) {
        report(f, s, lex::LexDiag::line_bad_name);
        return;
      }
      // N3096 §6.10.5 and [cpp.line]: use the string value, not its spelling.
      // Decode a copy so a shared macro token retains its original spelling and state.
      Literal decoded = s_->spellings.literal(s.tok.payload);
      Literal* run[] = {&decoded};
      lex::concatenate_strings(std::span<Literal*>(run), [&](std::size_t, u32 offset, lex::LexDiag k, u64 a, u64 b) {
        report(f, condition_site(f, s, offset), k, a, b);
      }, language());
      if (decoded.bad) return;
      name.emplace(decoded.units.begin(), decoded.units.end());
      used = 2;
    }
    if (line.size() > used) {
      report(f, line[used], lex::LexDiag::line_extra);
      return;
    }
    // The line after the directive has the requested presumed number.
    u32 next = f.pending.empty() || f.pending.front().tok.kind == Tk::eof ? static_cast<u32>(f.text.size())
                                                                          : f.pending.front().loc.offset;
    u32 next_line = physical_line(f, site(f, d)) + 1;
    f.line_delta = static_cast<std::int32_t>(*number) - static_cast<std::int32_t>(next_line);
    if (name) f.presumed_name = *name;
    f.out.lines.push_back({next, f.line_delta, f.presumed_name ? std::optional(s_->spellings.name(*f.presumed_name)) : std::nullopt});
  }

  // [cpp.error]: `#error` is an error, `#warning` a warning; the message is the line's text.
  void diagnostic_directive(Frame& f, const PTok& d, bool error) {
    std::vector<PTok> line = rest_of_line(f);
    std::string text;
    for (const PTok& t : line) {
      if (!text.empty() && t.tok.has(tok_flag::whitespace)) text += ' ';
      text += spelling(t.tok, s_->spellings);
    }
    report(f, d, error ? lex::LexDiag::error_directive : lex::LexDiag::warning_directive, s_->spellings.name(text));
  }

  // [cpp.pragma.op]: `_Pragma ( string-literal )` is destringized and processed as a #pragma.
  void pragma_operator(Frame& f, const PTok& op) {
    PTok open = read(f);
    PTok str = open.tok.kind == Tk::l_paren ? read(f) : open;
    PTok close = str.tok.kind == Tk::string_lit ? read(f) : str;
    const Literal* lit = str.tok.kind == Tk::string_lit ? &s_->spellings.literal(str.tok.payload) : nullptr;
    const std::string_view spelling = lit ? lit->spelling : std::string_view{};
    std::size_t quote = spelling.starts_with("L\"") ? 1 : 0;
    // C23 removes the UTF encoding prefix in addition to L (N3096 §6.10.10/1).
    if (lit && !lit->bad && language() == lex::SourceLanguage::c) {
      switch (lit->encoding) {
      case lex::Encoding::utf8: quote = 2; break;
      case lex::Encoding::utf16:
      case lex::Encoding::utf32: quote = 1; break;
      default: break;
      }
    }
    if (open.tok.kind != Tk::l_paren || !lit || close.tok.kind != Tk::r_paren ||
        quote + 1 >= spelling.size() || spelling[quote] != '"') {
      report(f, op, lex::LexDiag::pragma_operator_malformed);
      // What was read but is not the operand is read again.
      std::vector<PTok> back;
      if (open.tok.kind != Tk::l_paren) back = {open};
      else if (!lit) back = {str};
      else back = {close};
      f.contexts.push_back(Context{std::move(back), 0, std::nullopt, false});
      return;
    }
    std::string_view body = spelling.substr(quote + 1);
    body.remove_suffix(1);
    std::string text;
    for (std::size_t i = 0; i < body.size(); ++i) {
      if (body[i] == '\\' && i + 1 < body.size() && (body[i + 1] == '"' || body[i + 1] == '\\')) ++i;
      text += body[i];
    }
    std::vector<PTok> toks = lex_all(text);
    for (PTok& t : toks) t.loc = op.loc;
    if (!toks.empty() && toks[0].tok.kind == Tk::identifier && s_->spellings.name(toks[0].tok.payload) == "once") {
      if (frames_.size() == 1 && header_depth_ == 0) report(f, op, lex::LexDiag::pragma_once_in_main);
      else mark_once(f.file);
      return;
    }
    expand_openmp_pragma(f, toks);
    Passthrough p{static_cast<u32>(f.out.tokens.size()), {}};
    p.tokens.push_back(PTok{Tok{Tk::hash, tok_flag::line_start, 0}, op.loc, false});
    p.tokens.push_back(PTok{Tok{Tk::identifier, 0, s_->spellings.name("pragma")}, op.loc, false});
    if (!toks.empty()) toks[0].tok.flags |= tok_flag::space_before;
    p.tokens.insert(p.tokens.end(), toks.begin(), toks.end());
    f.out.passthrough.push_back(std::move(p));
  }

  // The preprocessing tokens of a text, in the session's spellings.
  std::vector<PTok> lex_all(std::string_view text) {
    std::vector<lex::LexDiagnostic> diags;
    lex::Source src(text, diags, false, detail::line_splicing(s_->config));
    lex::Tables tables;
    lex::Lexer lx(src, tables, diags, language());
    std::vector<PTok> out;
    for (lex::PpToken t = lx.next(); t.tok.kind != Tk::eof; t = lx.next()) {
      PTok p{t.tok, {}, false};
      p.tok.flags &= u8(tok_flag::alt | tok_flag::space_before);
      switch (t.tok.kind) {
      case Tk::identifier: p.tok.payload = s_->spellings.name(tables.names[t.tok.payload]); break;
      case Tk::pp_number:
      case Tk::char_lit:
      case Tk::string_lit: {
        Literal l = tables.literals[t.tok.payload];
        if (l.ud_suffix != lex::no_name) l.ud_suffix = s_->spellings.name(tables.names[l.ud_suffix]);
        p.tok.payload = s_->spellings.literal(std::move(l));
        break;
      }
      default: break;
      }
      out.push_back(p);
    }
    return out;
  }

  // GCC leaves an angle import as ordinary tokens when a function-like macro supplies both
  // delimiters and replaces an argument between them. Raw operands of a paste in the same
  // replacement list keep their provenance when a paste with a placemarker retains a token.
  bool gcc_angle_import_argument(const Frame& f, std::span<const PTok> header) const {
    const u32 enclosing = header.front().loc.expansion;
    if (header.front().tok.kind != Tk::less || !enclosing ||
        header.back().loc.expansion != enclosing || f.out.expansions[enclosing].kind != ExpansionKind::function)
      return false;
    return std::ranges::any_of(header.subspan(1, header.size() - 2), [&](const PTok& token) {
      for (u32 at = token.loc.expansion; at && at != enclosing; at = f.out.expansions[at].parent) {
        const auto& expansion = f.out.expansions[at];
        if (expansion.kind == ExpansionKind::argument && expansion.parent == enclosing)
          return !expansion.operand_b;
      }
      return false;
    });
  }

  // [cpp.module], [cpp.import]: a module or import directive's tokens go on to phase 7. The module
  // name is not replaced, and must be followed by `;` or `[`; what follows it is replaced. Header
  // imports load macro definitions and retain their directive for phase 7.
  void module_line(Frame& f, const PTok& intro) {
    f.guard_stage = -1;
    std::vector<PTok> line = rest_of_line(f);
    line.insert(line.begin(), intro);
    std::size_t i = is_name(line[0], "export") ? 1 : 0;
    for (std::size_t k = 0; k <= i; ++k) line[k].tok.flags |= tok_flag::directive;
    std::size_t rest = line.size();
    if (is_name(line[i], "import")) {
      diagnose_global_module_text(f, intro);
      if (frames_.size() > 1 && frames_.front()->in_module_group &&
          s_->config.compatibility != ast::Compatibility::clang)
        report(f, intro, lex::LexDiag::module_import_inclusion);  // [cpp.import]/2
      // [cpp.import]/1, /3: recognize a header-name after replacement as well as a written one.
      const auto operands = line.begin() + std::ptrdiff_t(i + 1);
      auto arguments = expand_line(f, std::vector<PTok>(operands, line.end()));
      std::size_t header_tokens = 0;
      if (auto spelling = header_spelling(arguments, header_tokens, s_->config.compatibility, HeaderUse::header_import);
          !spelling.empty() && (s_->config.compatibility != ast::Compatibility::gcc ||
              !gcc_angle_import_argument(f, std::span(arguments).first(header_tokens)))) {
        PTok header = arguments.front();
        header.tok.kind = Tk::header_name;
        header.tok.payload = s_->spellings.name(spelling);
        if (spelling.size() < 3) {
          // GCC emits an empty quoted operand for an empty angle reconstruction.
          if (s_->config.compatibility != ast::Compatibility::gcc || arguments.front().tok.kind != Tk::less)
            report(f, header, lex::LexDiag::include_expected);
        } else if (arguments.back().tok.kind == Tk::semi) {
          header_import(f, header, spelling);
        } else {
          report(f, header, lex::LexDiag::header_import_semicolon);
        }
        arguments.front() = header;
        arguments.erase(arguments.begin() + 1, arguments.begin() + std::ptrdiff_t(header_tokens));
      }
      f.out.tokens.insert(f.out.tokens.end(), line.begin(), operands);
      f.out.tokens.append_range(arguments);
      return;
    } else {
      std::size_t k = i + 1;
      f.in_global_module_fragment = i == 0 && k < line.size() && line[k].tok.kind == Tk::semi;
      auto name_part = [&] {  // identifier ( . identifier )*
        for (;;) {
          if (k >= line.size() || line[k].tok.kind != Tk::identifier) return false;
          if (auto def = lookup(line[k].tok.payload); def && !def->function_like) report(f, line[k], lex::LexDiag::module_name_macro);
          ++k;
          if (k < line.size() && line[k].tok.kind == Tk::period) ++k;
          else return true;
        }
      };
      if (k < line.size() && line[k].tok.kind == Tk::semi) {
        rest = k;  // `module ;`
        if (frames_.size() == 1) f.in_module_group = false;
        if (k + 1 < line.size()) diagnose_global_module_text(f, line[k + 1]);
      } else if (k + 1 < line.size() && line[k].tok.kind == Tk::colon && is_name(line[k + 1], "private")) {
        rest = k + 2;  // `module : private`
        if (frames_.size() == 1) f.in_module_group = false;
      } else if (name_part() && (k >= line.size() || line[k].tok.kind != Tk::colon || (++k, name_part()))) {
        rest = k;
        // [cpp.module]: the name is followed by `;` or `[`, after replacement, perhaps on a later
        // line.
        std::vector<PTok> tail(line.begin() + std::ptrdiff_t(k), line.end());
        std::vector<PTok> replaced = expand_line(f, tail);
        const PTok& after = !replaced.empty() ? replaced[0] : peek(f, 0);
        if (after.tok.kind != Tk::semi && after.tok.kind != Tk::l_square)
          report(f, after, lex::LexDiag::module_name_end);
        else if (frames_.size() == 1)
          f.in_module_group = true;
      } else {
        report(f, k < line.size() ? line[k] : line.back(), lex::LexDiag::module_name_end);
        rest = std::min(k, line.size());
      }
    }
    for (std::size_t k = 0; k < rest && k < line.size(); ++k) f.out.tokens.push_back(line[k]);
    std::vector<PTok> tail(line.begin() + std::ptrdiff_t(std::min(rest, line.size())), line.end());
    for (PTok& t : expand_line(f, std::move(tail))) f.out.tokens.push_back(t);
  }

  // --- conditional inclusion ([cpp.cond]) -----------------------------------------------------

  // `#if`, `#ifdef`, `#ifndef`: a group, included if its condition holds, else skipped to the
  // next `#elif`, `#else` or `#endif` of the same level.
  void cond_if(Frame& f, const PTok& d, std::string_view word) {
    std::vector<PTok> line = rest_of_line(f, word == "if");
    bool v = word == "if" ? evaluate(f, d, std::move(line)) : test_defined(f, d, line, word == "ifndef");
    if (word == "ifndef" && f.guard_stage == 0 && f.conds.empty() && line.size() == 1 && line[0].tok.kind == Tk::identifier) {
      f.guard_stage = 1;
      f.guard = line[0].tok.payload;
    } else if (f.conds.empty()) {
      f.guard_stage = -1;
    }
    f.conds.push_back({v, false, site(f, d)});
    if (!v) skip_groups(f);
  }

  // `#ifdef`, `#ifndef`, `#elifdef`, `#elifndef`: whether the name is (`!negate`) a macro.
  bool test_defined(Frame& f, const PTok& d, const std::vector<PTok>& line, bool negate) {
    if (line.empty() || line[0].tok.kind != Tk::identifier) {
      report(f, line.empty() ? d : line[0], lex::LexDiag::macro_name_missing);
      return false;
    }
    extra_tokens(f, line, 1);
    return is_defined(line[0].tok.payload) != negate;
  }

  // `defined X` ([cpp.cond]/? ): the operators `__has_include` and the like count as defined.
  bool is_defined(u32 name) {
    if (condition_operator(name) != CondOp::none) return true;
    bool v = macro_definition(name) != nullptr;
    ask(Question{Ask::defined, name, 0, 0, 0, Fp128{v ? 1u : 0u, 0}});
    return v;
  }

  // `#elif`, `#elifdef`, `#elifndef`, `#else`, `#endif` reached in an included group: the group
  // ends, and the rest of the #if is skipped.
  void cond_else(Frame& f, const PTok& d, std::string_view word) {
    if (f.conds.empty()) {
      report(f, d, word == "endif" ? lex::LexDiag::cond_endif_without_if : lex::LexDiag::cond_else_without_if);
      rest_of_line(f);
      return;
    }
    Frame::Cond& c = f.conds.back();
    if (word == "endif") {
      extra_tokens(f, rest_of_line(f), 0);
      f.conds.pop_back();
      if (f.conds.empty() && f.guard_stage == 1) f.guard_stage = 2;
      return;
    }
    if (f.conds.size() == 1 && f.guard_stage == 1) f.guard_stage = -1;
    if (c.in_else) report(f, d, word == "else" ? lex::LexDiag::cond_else_after_else : lex::LexDiag::cond_elif_after_else);
    if (word == "else") {
      extra_tokens(f, rest_of_line(f), 0);
      c.in_else = true;
    } else {
      rest_of_line(f, word == "elif");  // not evaluated: a group was taken
    }
    skip_groups(f);
  }

  // Skips the lines of groups not included, up to the group to include or the #if's `#endif`.
  // Only conditional directives are looked at. Skipped lines are still lexed ([lex.phases]).
  // For an unmatched quote in skipped source, GCC warns and Clang suppresses the diagnostic.
  void skip_groups(Frame& f) {
    const auto mode = s_->config.compatibility;
    auto skip_line_text = [&](const PTok& first, bool header_probes = false) {
      rest_of_line(f, header_probes);
      if (f.lex_diags.empty()) return;
      if (mode == ast::Compatibility::spec && !f.system) return;
      const u32 next = f.pending.front().loc.offset;
      const auto unmatched = [&](const lex::LexDiagnostic& d) {
        return d.offset >= first.loc.offset && d.offset < next &&
               (d.kind == lex::LexDiag::unterminated_char || d.kind == lex::LexDiag::unterminated_string);
      };
      if (mode == ast::Compatibility::clang || f.system) {
        std::erase_if(f.lex_diags, unmatched);
      } else {
        for (auto& d : f.lex_diags)
          if (unmatched(d))
            d.kind = d.kind == lex::LexDiag::unterminated_char ? lex::LexDiag::skipped_unterminated_char
                                                            : lex::LexDiag::skipped_unterminated_string;
      }
    };
    std::size_t depth = 0;
    for (;;) {
      if (fatal_) return;
      PTok t = lex_next(f);
      if (t.tok.kind == Tk::eof) {
        f.pending.push_front(t);
        return;
      }
      if (t.tok.kind != Tk::hash || !t.tok.has(tok_flag::line_start)) {
        diagnose_global_module_text(f, t);
        skip_line_text(t);
        continue;
      }
      PTok d = lex_next(f);
      if (!same_line(d)) {
        f.pending.push_front(d);
        continue;
      }
      std::string_view word = d.tok.kind == Tk::identifier ? s_->spellings.name(d.tok.payload) : std::string_view();
      auto skip_line = [&] {
        if (word == "embed") {
          // Phase 3 must still see the header name: a slash inside it cannot open a comment.
          PTok header = lex_next(f, true);
          if (!same_line(header)) {
            f.pending.push_front(header);
            return;
          }
        }
        skip_line_text(t, word == "if" || word == "elif" || word == "embed");
      };
      if (word == "if" || word == "ifdef" || word == "ifndef") {
        ++depth;
        skip_line();
        continue;
      }
      if (depth > 0) {
        if (word == "endif") --depth;
        skip_line();
        continue;
      }
      Frame::Cond& c = f.conds.back();
      if (word == "endif") {
        extra_tokens(f, rest_of_line(f), 0);
        f.conds.pop_back();
        if (f.conds.empty() && f.guard_stage == 1) f.guard_stage = 2;
        return;
      }
      if (word != "else" && word != "elif" && word != "elifdef" && word != "elifndef") {
        skip_line();
        continue;
      }
      if (f.conds.size() == 1 && f.guard_stage == 1) f.guard_stage = -1;
      if (c.in_else) report(f, d, word == "else" ? lex::LexDiag::cond_else_after_else : lex::LexDiag::cond_elif_after_else);
      if (word == "else") {
        extra_tokens(f, rest_of_line(f), 0);
        c.in_else = true;
        if (!c.taken) {
          c.taken = true;
          return;
        }
        continue;
      }
      std::vector<PTok> line = rest_of_line(f, word == "elif");
      if (c.taken) continue;  // [cpp.cond]/? not evaluated once a group was included
      bool v = word == "elif" ? evaluate(f, d, std::move(line)) : test_defined(f, d, line, word == "elifndef");
      if (v) {
        c.taken = true;
        return;
      }
    }
  }

  // [cpp.cond]/12–14: the line macro-replaced, with `defined` and the `__has_*` operators
  // applied where they occur, then evaluated.
  bool evaluate(Frame& f, const PTok& d, std::vector<PTok> line) {
    bool saved = std::exchange(f.in_condition, true);
    std::vector<PTok> toks = expand_line(f, std::move(line));
    f.in_condition = saved;
    if (toks.empty()) {
      report(f, d, lex::LexDiag::cond_empty);
      return false;
    }
    Condition c(toks, s_->spellings, s_->config.target->char_signed, language(),
                s_->config.compatibility == ast::Compatibility::spec,
                [&](const PTok& at, u32 offset, lex::LexDiag k, u64 a, u64 b) {
                  report(f, condition_site(f, at, offset), k, a, b);
                });
    return c.run().value_or(false);
  }

  // The operators of a #if expression that are not macros ([cpp.cond]/1).
  enum class CondOp { none, defined, has_include, has_include_next, has_embed, has_attribute };
  // GCC also exposes this operator to C. Its presence does not establish
  // that the C frontend implements any particular attribute (#4065).
  bool has_cpp_attribute_operator() const {
    return language() == lex::SourceLanguage::cxx || s_->config.compatibility == ast::Compatibility::gcc;
  }

  CondOp condition_operator(u32 name) const {
    std::string_view n = s_->spellings.name(name);
    if (n == "__has_include") return CondOp::has_include;
    if (n == "__has_include_next") return CondOp::has_include_next;
    if (n == "__has_embed") return CondOp::has_embed;
    if (n == "__has_cpp_attribute") return has_cpp_attribute_operator() ? CondOp::has_attribute : CondOp::none;
    if (n == "__has_attribute" || n == "__has_c_attribute" ||
        n == "__has_feature" || n == "__has_extension")
      return CondOp::has_attribute;
    return CondOp::none;
  }

  // A number for a #if expression.
  PTok number_token(const PTok& at, u64 v) {
    Literal l;
    l.spelling = std::to_string(v);
    return PTok{Tok{Tk::pp_number, u8(at.tok.flags & tok_flag::whitespace), s_->spellings.literal(std::move(l))}, at.loc, false};
  }

  // A builtin feature query's numeric replacement, in an expansion of kind builtin at the operator.
  PTok builtin_number(Frame& f, const PTok& at, u64 v) {
    u32 e = static_cast<u32>(f.out.expansions.size());
    f.out.expansions.push_back(Expansion{ExpansionKind::builtin, at.tok.payload, at.loc.expansion, at.loc.file,
                                         at.loc.offset, at.loc.file, at.loc.offset, 0, 0});
    PTok out = number_token(at, v);
    out.loc = TokLoc{at.loc.file, e, at.loc.offset};
    return out;
  }

  struct ProbeOperand {
    std::vector<PTok> tokens;
    PTok close;
  };

  // The opening delimiter and the body can have different macro replacement
  // rules. Keep the closing token for diagnostics and builtin continuations.
  std::optional<ProbeOperand> probe_operand(Frame& f, const PTok& op, PTok open, auto take) {
    if (open.tok.kind != Tk::l_paren) {
      report(f, open.tok.kind == Tk::eof ? op : open, lex::LexDiag::cond_expected_lparen);
      return std::nullopt;
    }
    ProbeOperand result;
    for (std::size_t depth = 0;;) {
      const auto token = take();
      if (token.tok.kind == Tk::eof) {
        report(f, op, lex::LexDiag::cond_expected_rparen);
        return std::nullopt;
      }
      if (token.tok.kind == Tk::l_paren) ++depth;
      if (token.tok.kind == Tk::r_paren) {
        if (depth == 0) {
          result.close = token;
          return result;
        }
        --depth;
      }
      result.tokens.push_back(token);
    }
  }

  // DECISIONS §1.5: `__has_builtin ( identifier )` in directives and ordinary expressions (#1626).
  PTok has_builtin(Frame& f, const PTok& t) {
    const bool gcc = s_->config.compatibility == ast::Compatibility::gcc;
    const bool saved_cond = f.in_condition;
    const bool saved_embed = f.in_embed_probe;
    if (gcc) {
      f.in_condition = false;
      f.in_embed_probe = false;
    }
    struct Restore {
      Frame& f;
      bool cond;
      bool embed;
      ~Restore() {
        f.in_condition = cond;
        f.in_embed_probe = embed;
      }
    } restore{f, saved_cond, saved_embed};
    auto step = [&] { return gcc ? next(f) : read(f); };
    const auto parsed = probe_operand(f, t, step(), step);
    if (!parsed) return builtin_number(f, t, 0);
    const auto& [operand, close] = *parsed;
    if (!saved_cond)
      f.out.continuations.push_back({static_cast<u32>(f.out.tokens.size()), site(f, t), site(f, close)});
    if (operand.size() != 1 || operand[0].tok.kind != Tk::identifier) {
      const PTok& bad = operand.empty() ? close : operand[0].tok.kind != Tk::identifier ? operand[0] : operand[1];
      report(f, bad, lex::LexDiag::cond_expected_rparen);
      return builtin_number(f, t, 0);
    }
    // C has no native compiler builtin analysis yet (#3563). Target support alone is insufficient.
    if (language() == lex::SourceLanguage::c) return builtin_number(f, t, 0);
    std::string_view name = s_->spellings.name(operand[0].tok.payload);
    if (name == lex::builtin_offsetof_name) return builtin_number(f, t, 1);
    const bool variadic = lex::va_builtin(name).has_value();
    const auto* function = lex::builtin_function(name);
    const bool ordinary = function && function->advertised && (function->type != 'l' ||
        ast::native_values((*s_->config.target)[ast::Builtin::long_double].format)) &&
        (function->function != lex::BuiltinFunction::source_location ||
         s_->config.target->supports(ast::NativeOperation::source_location_descriptor)) &&
        (function->function != lex::BuiltinFunction::atomic ||
         s_->config.target->supports(ast::NativeOperation::gnu_atomic32));
    const auto* trait = lex::type_trait(name);
    const bool supported = (trait && trait->advertised) || lex::builtin_template(name) || ordinary || variadic;
    return builtin_number(f, t, supported ? 1 : 0);
  }

  bool c_attribute_identifier(const PTok& token) const {
    if (token.tok.kind != Tk::identifier) return false;
    const auto name = s_->spellings.name(token.tok.payload);
    // N3096 §6.10.1/11 reserves these names for their conditional inclusion roles.
    return name != "__has_include" && name != "__has_embed" && name != "__has_c_attribute";
  }

  PTok c_attribute_probe(Frame& f, const PTok& t) {
    // N3096 §6.10.1/9,13: recognize the attribute token after macro replacement.
    // Consume the replaced delimiters without running nested conditional operators.
    const auto replaced = [&] {
      const bool saved = std::exchange(f.in_condition, false);
      const auto token = next(f);
      f.in_condition = saved;
      return token;
    };
    const auto open = s_->config.compatibility == ast::Compatibility::clang ? read(f) : replaced();
    const auto parsed = probe_operand(f, t, open, replaced);
    if (!parsed) return builtin_number(f, t, 0);
    const auto& [operand, close] = *parsed;
    const PTok* bad = nullptr;
    if (operand.empty()) bad = &close;
    else if (!c_attribute_identifier(operand[0])) bad = &operand[0];
    else if (operand.size() > 1) {
      if (operand[1].tok.kind != Tk::coloncolon) bad = &operand[1];
      else if (operand.size() < 3) bad = &close;
      else if (!c_attribute_identifier(operand[2])) bad = &operand[2];
      else if (operand.size() > 3) bad = &operand[3];
    }
    if (bad) report(f, *bad, lex::LexDiag::cond_bad_token);
    // The C frontend does not yet admit written standard or scoped attributes.
    return builtin_number(f, t, 0);
  }

  // Applies `defined` or a `__has_*` operator whose name `t` was read in a #if expression.
  PTok condition(Frame& f, const PTok& t) {
    std::string_view n = s_->spellings.name(t.tok.payload);
    if (n == "defined") {
      PTok a = read(f);
      bool paren = a.tok.kind == Tk::l_paren;
      if (paren) a = read(f);
      if (a.tok.kind != Tk::identifier) {
        report(f, a.tok.kind == Tk::eof ? t : a, lex::LexDiag::cond_defined_operand);
        return number_token(t, 0);
      }
      if (paren) {
        PTok close = read(f);
        if (close.tok.kind != Tk::r_paren) report(f, close.tok.kind == Tk::eof ? a : close, lex::LexDiag::cond_expected_rparen);
      }
      return number_token(t, is_defined(a.tok.payload) ? 1 : 0);
    }
    CondOp op = condition_operator(t.tok.payload);
    if (op == CondOp::has_embed) return has_embed(f, t);
    if (n == "__has_c_attribute" && language() == lex::SourceLanguage::c) return c_attribute_probe(f, t);
    // `__has_x ( balanced tokens )`.
    auto parsed = probe_operand(f, t, read(f), [&] { return read(f); });
    if (!parsed) return number_token(t, 0);
    auto& operand = parsed->tokens;
    if (op == CondOp::has_attribute) {
      if (language() == lex::SourceLanguage::cxx && n == "__has_cpp_attribute" && operand.size() == 3 &&
          operand[0].tok.kind == Tk::identifier && operand[1].tok.kind == Tk::coloncolon &&
          operand[2].tok.kind == Tk::identifier) {
        const std::string_view ns = s_->spellings.name(operand[0].tok.payload);
        const std::string_view attr = s_->spellings.name(operand[2].tok.payload);
        if ((ns == "gnu" || ns == "__gnu__") && (attr == "may_alias" || attr == "__may_alias__"))
          return number_token(t, 1);
      }
      return number_token(t, 0);
    }
    // [cpp.cond]/? the header, as for #include: a string literal, `<...>`, or tokens that become
    // one after replacement.
    if (operand.empty() || (operand[0].tok.kind != Tk::string_lit && operand[0].tok.kind != Tk::less))
      operand = expand_line(f, std::move(operand));
    std::size_t used = 0;
    std::string spelled = header_spelling(operand, used, s_->config.compatibility, HeaderUse::probe);
    if (spelled.empty()) {
      report(f, operand.empty() ? t : operand[0], lex::LexDiag::include_expected);
      return number_token(t, 0);
    }
    if (used != operand.size()) {
      report(f, operand[used], lex::LexDiag::extra_tokens);
      return number_token(t, 0);
    }
    IncludeForm form{spelled.starts_with('<'), op == CondOp::has_include_next};
    std::string_view header = std::string_view(spelled).substr(1, spelled.size() - 2);
    auto r = resolve(s_->files, s_->config, header, form, f.here, f.found_dir);
    ask(Question{Ask::include, s_->spellings.name(spelled), u32(form.angled) | u32(form.next) << 1,
                 std::to_underlying(f.file), f.found_dir, include_answer(r)});
    return number_token(t, r ? 1 : 0);
  }

  enum class EmbedParam { limit, offset, prefix, suffix, if_empty };
  struct EmbedParams {
    u64 limit = std::numeric_limits<u64>::max();
    u64 offset = 0;
    std::span<const PTok> prefix, suffix, if_empty;
    bool supported = true;
  };

  // [cpp.pre]: balanced preprocessing tokens match parentheses, brackets and braces.
  std::span<const PTok> embed_argument(std::span<const PTok> line, std::size_t& i) {
    const std::size_t begin = ++i;
    std::vector<Tk> closing{Tk::r_paren};
    for (; i < line.size(); ++i) {
      switch (Tk kind = line[i].tok.kind) {
      case Tk::l_paren: closing.push_back(Tk::r_paren); break;
      case Tk::l_square: closing.push_back(Tk::r_square); break;
      case Tk::l_brace: closing.push_back(Tk::r_brace); break;
      case Tk::r_paren:
      case Tk::r_square:
      case Tk::r_brace:
        if (closing.back() != kind) return {};
        closing.pop_back();
        if (closing.empty()) return line.subspan(begin, i++ - begin);
        break;
      default: break;
      }
    }
    return {};
  }

  bool reject_nested_embed_operator(Frame& f, const PTok& token) {
    if (!is_name(token, "__has_embed")) return false;
    report(f, token, lex::LexDiag::embed_cond_operator);
    return true;
  }

  std::optional<EmbedParams> embed_parameters(Frame& f, std::span<const PTok> line, bool probe) {
    EmbedParams result;
    std::set<EmbedParam> seen;
    const bool c = language() == lex::SourceLanguage::c;
    const bool c_probe = c && probe;
    for (std::size_t i = 0; i < line.size();) {
      const PTok& at = line[i++];
      if (at.tok.kind != Tk::identifier) {
        report(f, at, lex::LexDiag::embed_bad_parameter);
        return std::nullopt;
      }
      if (c_probe && reject_nested_embed_operator(f, at)) return std::nullopt;
      std::string_view name = s_->spellings.name(at.tok.payload);
      const auto compatibility = s_->config.compatibility;
      std::optional<EmbedParam> parameter;
      const bool scoped = i < line.size() && line[i].tok.kind == Tk::coloncolon;
      // C23 standard parameter identifiers have equivalent __name__ spellings (N3096 §6.10/5).
      if (c && !scoped && name.size() > 4 && name.starts_with("__") && name.ends_with("__"))
        name = name.substr(2, name.size() - 4);
      if (scoped) {
        ++i;
        if (i == line.size() || line[i++].tok.kind != Tk::identifier) {
          report(f, at, lex::LexDiag::embed_bad_parameter);
          return std::nullopt;
        }
        if (c_probe && reject_nested_embed_operator(f, line[i - 1])) return std::nullopt;
        const std::string_view member = s_->spellings.name(line[i - 1].tok.payload);
        if ((compatibility == ast::Compatibility::gcc && (name == "gnu" || name == "__gnu__") &&
             (member == "offset" || member == "__offset__")) ||
            (compatibility == ast::Compatibility::clang && name == "clang" && member == "offset"))
          parameter = EmbedParam::offset;
      } else if (name == "limit") parameter = EmbedParam::limit;
      else if (name == "offset" && !c && compatibility == ast::Compatibility::spec) parameter = EmbedParam::offset;
      else if (name == "prefix") parameter = EmbedParam::prefix;
      else if (name == "suffix") parameter = EmbedParam::suffix;
      else if (name == "if_empty") parameter = EmbedParam::if_empty;

      std::span<const PTok> argument;
      if (i < line.size() && line[i].tok.kind == Tk::l_paren) {
        argument = embed_argument(line, i);
        if (argument.data() == nullptr) {
          report(f, at, lex::LexDiag::embed_bad_parameter);
          return std::nullopt;
        }
      } else if (parameter || !scoped) {
        report(f, at, lex::LexDiag::embed_bad_parameter);
        return std::nullopt;
      }
      const bool nested_probe_limit = c_probe && parameter == EmbedParam::limit;
      if (c_probe && !nested_probe_limit) {
        for (const PTok& token : argument)
          if (reject_nested_embed_operator(f, token)) return std::nullopt;
      }
      if (!parameter) {
        if (!probe) {
          report(f, at, lex::LexDiag::embed_unsupported_parameter);
          return std::nullopt;
        }
        result.supported = false;
        continue;
      }
      if (*parameter == EmbedParam::prefix || *parameter == EmbedParam::suffix || *parameter == EmbedParam::if_empty) {
        for (const PTok& token : argument) {
          if (token.tok.kind == Tk::header_name || is_name(token, "__has_include") ||
              is_name(token, "__has_embed") || (has_cpp_attribute_operator() && is_name(token, "__has_cpp_attribute"))) {
            report(f, token, lex::LexDiag::embed_cond_operator);
            return std::nullopt;
          }
        }
      }
      if (!seen.insert(*parameter).second) {
        report(f, at, lex::LexDiag::embed_duplicate_parameter);
        return std::nullopt;
      }
      switch (*parameter) {
      case EmbedParam::prefix: result.prefix = argument; break;
      case EmbedParam::suffix: result.suffix = argument; break;
      case EmbedParam::if_empty: result.if_empty = argument; break;
      case EmbedParam::limit:
      case EmbedParam::offset: {
        if (argument.empty()) {
          report(f, at, lex::LexDiag::cond_expected_value);
          return std::nullopt;
        }
        for (const PTok& tok : argument) {
          if (*parameter == EmbedParam::limit && is_name(tok, "defined")) {
            report(f, tok, lex::LexDiag::embed_cond_operator);
            return std::nullopt;
          }
        }
        std::vector<PTok> with_operators;
        const auto pending_operator = [&](const PTok& token) {
          if (probe) return is_name(token, "__has_embed");
          return token.tok.kind == Tk::identifier && condition_operator(token.tok.payload) != CondOp::none;
        };
        if ((!probe || nested_probe_limit) && std::ranges::any_of(argument, pending_operator)) {
          // Rescan only the balanced argument, so each nested probe consumes a smaller
          // token range. Ordinary macro replacement has already run on the operand.
          with_operators.assign(argument.begin(), argument.end());
          for (PTok& token : with_operators)
            token.painted = token.tok.kind == Tk::identifier && !pending_operator(token);
          const auto prior_diagnostics = f.out.diags.size();
          const bool saved = std::exchange(f.in_condition, true);
          with_operators = expand_line(f, std::move(with_operators));
          f.in_condition = saved;
          if (c && std::ranges::any_of(std::span(f.out.diags).subspan(prior_diagnostics),
                [](const Diag& diag) { return lex::message_of(diag.kind).severity == lex::Severity::error; }))
            return std::nullopt;
          argument = with_operators;
        }
        Condition expression(argument, s_->spellings, s_->config.target->char_signed, language(),
                             s_->config.compatibility == ast::Compatibility::spec,
                             [&](const PTok& token, u32 offset, lex::LexDiag k, u64 a, u64 b) {
                               report(f, condition_site(f, token, offset), k, a, b);
                             });
        auto value = expression.value();
        if (!value) return std::nullopt;
        if (!value->uns && static_cast<std::int64_t>(value->bits) < 0) {
          report(f, at, lex::LexDiag::embed_negative);
          return std::nullopt;
        }
        (*parameter == EmbedParam::limit ? result.limit : result.offset) = value->bits;
        break;
      }
      }
    }
    return result;
  }

  struct EmbedResource {
    FileId file;
    std::string_view bytes;
  };

  std::optional<EmbedResource> embed_bytes(Frame& f, std::string_view spelled, const EmbedParams& params) {
    // Both the resolution (including a miss) and the selected bytes are dependencies.
    const IncludeForm form{spelled.starts_with('<'), false};
    const auto resolved = resolve(s_->files, s_->config, spelled.substr(1, spelled.size() - 2),
                                  form, f.here, f.found_dir, SearchKind::resource);
    const Ask kind = s_->config.embed_dirs.empty() ? Ask::include : Ask::embed_resource;
    ask(Question{kind, s_->spellings.name(spelled), u32(form.angled),
                 std::to_underlying(f.file), f.found_dir, include_answer(resolved)});
    if (!resolved) return std::nullopt;
    const Files::Content* c = s_->files.content(resolved->file);
    ask(Question{Ask::content, std::to_underlying(resolved->file), 0, 0, 0, c ? c->fp : Fp128{}});
    if (!c) return std::nullopt;
    std::string_view bytes(c->text);
    bytes.remove_prefix(std::min<u64>(params.offset, bytes.size()));
    return EmbedResource{resolved->file, bytes.substr(0, params.limit)};
  }

  static bool valid_embed_name(std::string_view spelled) {
    return spelled.size() >= 3 && spelled.find(spelled.front() == '<' ? '>' : '"', 1) == spelled.size() - 1;
  }

  // [cpp.cond]: replace the operand once. Directly written resource names are already
  // header-name tokens; the interiors of macro-produced <...> token sequences are replaced.
  PTok has_embed(Frame& f, const PTok& t) {
    const bool saved = std::exchange(f.in_condition, false);
    PTok open = next(f);
    f.in_condition = saved;
    if (open.tok.kind != Tk::l_paren) {
      report(f, open.tok.kind == Tk::eof ? t : open, lex::LexDiag::cond_expected_lparen);
      return number_token(t, 0);
    }
    std::vector<PTok> line;
    f.in_embed_probe = true;
    bool angle = false;
    std::size_t depth = 0;
    for (;;) {
      PTok at = next(f);
      if (at.tok.kind == Tk::eof) {
        f.in_embed_probe = false;
        report(f, t, lex::LexDiag::cond_expected_rparen);
        return number_token(t, 0);
      }
      if (line.empty() && at.tok.kind == Tk::less) angle = true;
      if (angle) {
        if (at.tok.kind == Tk::greater) angle = false;
      } else {
        if (at.tok.kind == Tk::r_paren) {
          if (depth == 0) break;
          --depth;
        }
        if (at.tok.kind == Tk::l_paren) ++depth;
      }
      line.push_back(at);
    }
    f.in_embed_probe = false;
    std::size_t used = 0;
    std::string spelled = header_spelling(line, used);
    if (language() == lex::SourceLanguage::c && !line.empty()) {
      // A literal header-name token is opaque. A computed angle operand can
      // instead contain the reserved identifier as a preprocessing token.
      for (const PTok& token : std::span(line).first(std::max<std::size_t>(used, 1)))
        if (reject_nested_embed_operator(f, token)) return number_token(t, 0);
    }
    if (!valid_embed_name(spelled)) {
      report(f, line.empty() ? t : line[0], lex::LexDiag::include_expected);
      return number_token(t, 0);
    }
    // C23 limit expressions can rescan nested probes. Each active rescan keeps
    // the enclosing operand alive. Consume the balanced operand before failing
    // so the next tokens still belong to the enclosing condition.
    constexpr unsigned max_probe_depth = 64;
    if (f.embed_probe_depth >= max_probe_depth) {
      report(f, t, lex::LexDiag::embed_probe_depth);
      return number_token(t, 0);
    }
    ++f.embed_probe_depth;
    struct Restore {
      Frame& f;
      ~Restore() { --f.embed_probe_depth; }
    } restore{f};
    auto params = embed_parameters(f, std::span(line).subspan(used), true);
    if (!params || !params->supported) return number_token(t, 0);
    auto resource = embed_bytes(f, spelled, *params);
    return number_token(t, resource ? resource->bytes.empty() ? 2 : 1 : 0);
  }

  // [cpp.embed]: a direct resource name is lexed as such; otherwise replace the entire line.
  void embed(Frame& f, const PTok& intro, const PTok& d) {
    PTok header = lex_next(f, true);
    const bool direct = header.tok.kind == Tk::header_name && same_line(header);
    if (!direct) f.pending.push_front(header);
    std::vector<PTok> line = rest_of_line(f, true);
    if (f.collecting > 0) {
      report(f, d, lex::LexDiag::embed_in_arguments);
      return;
    }
    // C uses ordinary macro replacement for computed operands and arguments (N3096 §6.10.3.1/11).
    if (language() == lex::SourceLanguage::cxx) {
      for (const PTok& token : line) {
        if (token.tok.kind == Tk::identifier && embed_macro_name(s_->spellings.name(token.tok.payload)) &&
            is_defined(token.tok.payload)) {
          report(f, token, lex::LexDiag::embed_parameter_macro);
          return;
        }
      }
    }
    const bool saved = std::exchange(f.in_embed_directive, true);
    line = expand_line(f, std::move(line), direct ? LineMode::embed_params : LineMode::embed_name);
    f.in_embed_directive = saved;
    std::size_t used = 0;
    std::string spelled = direct ? std::string(s_->spellings.name(header.tok.payload)) : header_spelling(line, used);
    if (!direct && !line.empty()) header = line[0];
    if (!valid_embed_name(spelled)) {
      report(f, same_line(header) ? header : d, lex::LexDiag::include_expected);
      return;
    }
    auto params = embed_parameters(f, std::span(line).subspan(used), false);
    if (!params) return;
    auto resource = embed_bytes(f, spelled, *params);
    if (!resource) {
      report(f, header, lex::LexDiag::embed_not_found);
      return;
    }
    if (resource->bytes.empty() && params->if_empty.empty()) return;
    u16 file = file_index(f, resource->file, s_->spellings.name(s_->files.path(resource->file)));
    u32 expansion = static_cast<u32>(f.out.expansions.size());
    f.out.expansions.push_back(Expansion{ExpansionKind::embed, d.tok.payload, 0, intro.loc.file,
                                        intro.loc.offset, file});
    // The operand was already replaced as normal text. Keep the replacement together at
    // the directive's site and the spelling locations of the parameter tokens.
    auto append = [&](std::span<const PTok> tokens) {
      for (PTok token : tokens) {
        TokLoc loc = token.loc;
        u32 parameter_expansion = static_cast<u32>(f.out.expansions.size());
        f.out.expansions.push_back(Expansion{ExpansionKind::argument, d.tok.payload, expansion,
                                            intro.loc.file, intro.loc.offset, loc.file, loc.offset});
        token.loc.expansion = parameter_expansion;
        f.out.tokens.push_back(token);
      }
    };
    if (resource->bytes.empty()) {
      append(params->if_empty);
    } else {
      append(params->prefix);
      f.out.tokens.push_back(PTok{Tok{Tk::embed, intro.tok.flags, s_->spellings.resource(resource->bytes)},
                                  TokLoc{intro.loc.file, expansion, intro.loc.offset}, false});
      append(params->suffix);
    }
  }

  enum class HeaderUse { include, header_import, probe };

  // A header name from tokens, or empty if they form none. `used` counts its tokens.
  // [cpp.include]/7 leaves whitespace treatment open. Spec keeps internal separators.
  std::string header_spelling(const std::vector<PTok>& line, std::size_t& used,
                              ast::Compatibility mode = ast::Compatibility::spec, HeaderUse use = HeaderUse::include) {
    used = 0;
    if (line.empty()) return {};
    if (line[0].tok.kind == Tk::header_name) {
      used = 1;
      return std::string(s_->spellings.name(line[0].tok.payload));
    }
    if (line[0].tok.kind == Tk::string_lit) {
      const std::string& sp = s_->spellings.literal(line[0].tok.payload).spelling;
      if (!sp.starts_with('"') || !sp.ends_with('"')) return {};
      used = 1;
      return sp;
    }
    if (line[0].tok.kind != Tk::less) return {};
    std::string spelled = "<";
    std::size_t i = 1;
    for (; i < line.size() && line[i].tok.kind != Tk::greater; ++i) {
      if ((i > 1 || mode != ast::Compatibility::spec) && line[i].tok.has(tok_flag::space_before)) spelled += ' ';
      spelled += spelling(line[i].tok, s_->spellings);
    }
    if (i == line.size()) return {};
    const bool trailing_space = line[i].tok.has(tok_flag::space_before);
    const bool keep_trailing = mode == ast::Compatibility::clang ||
                               (mode == ast::Compatibility::gcc && use == HeaderUse::probe && i == 1);
    if (keep_trailing && trailing_space) spelled += ' ';
    if (spelled.size() == 1) {
      if (mode != ast::Compatibility::gcc || use != HeaderUse::header_import) return {};
      used = i + 1;
      return "\"\"";
    }
    used = i + 1;
    return spelled + '>';
  }

  // [cpp.replace.general]
  void define(Frame& f, const PTok& d) {
    std::vector<PTok> line = rest_of_line(f);
    auto name = macro_name(f, d, line);
    if (!name) return;
    auto def = std::make_shared<MacroDef>();
    def->name = name->tok.payload;
    def->file = f.file;
    def->file_name = f.out.presumed;
    def->offset = name->loc.offset;
    std::size_t i = 1;
    // A `(` right after the name starts the parameters of a function-like macro.
    if (i < line.size() && line[i].tok.kind == Tk::l_paren && !line[i].tok.has(tok_flag::space_before)) {
      def->function_like = true;
      ++i;
      for (bool first = true;; first = false) {
        if (i < line.size() && line[i].tok.kind == Tk::r_paren && first) break;
        if (i < line.size() && line[i].tok.kind == Tk::ellipsis) {
          def->variadic = true;
          ++i;
        } else if (i < line.size() && line[i].tok.kind == Tk::identifier && line[i].tok.payload != va_args_ &&
                   line[i].tok.payload != va_opt_) {
          if (std::ranges::contains(def->params, line[i].tok.payload)) {
            report(f, line[i], lex::LexDiag::macro_param_duplicate);
            return;
          }
          // A GNU named variadic parameter, `rest...`, names the variable arguments
          // (docs/EXTENSIONS.md).
          if (i + 1 < line.size() && line[i + 1].tok.kind == Tk::ellipsis) {
            def->variadic = true;
            def->va_name = line[i].tok.payload;
            i += 2;
          } else {
            def->params.push_back(line[i++].tok.payload);
          }
        } else {
          report(f, i < line.size() ? line[i] : line.back(), lex::LexDiag::macro_param_expected);
          return;
        }
        if (i < line.size() && line[i].tok.kind == Tk::r_paren) break;
        if (def->variadic || i >= line.size() || line[i].tok.kind != Tk::comma) {
          report(f, i < line.size() ? line[i] : line.back(), lex::LexDiag::macro_param_expected);
          return;
        }
        ++i;
      }
      ++i;
    } else if (language() == lex::SourceLanguage::c && i < line.size() && !line[i].tok.has(tok_flag::space_before)) {
      // N3096 §6.10.4p3 requires whitespace before a nonempty object-like replacement list.
      const PTok& at = s_->config.compatibility == ast::Compatibility::gcc ? *name : line[i];
      report(f, at, lex::LexDiag::c23_macro_name_spacing);
    }
    for (std::size_t k = i; k < line.size(); ++k) {
      Tok t = line[k].tok;
      t.flags &= u8(~tok_flag::line_start);
      if (k == i) t.flags &= u8(~tok_flag::space_before);
      def->body.push_back(t);
      def->offsets.push_back(line[k].loc.offset);
    }
    if (auto bad = check_body(*def)) {
      // At the offending token, or just past the line's last.
      std::size_t at = i + bad->first;
      if (at < line.size()) report(f, line[at], bad->second);
      else report(f, site(f, line.back()) + static_cast<u32>(spelling(line.back().tok, s_->spellings).size()), bad->second);
      return;
    }
    def->fp = fingerprint(*def);
    std::shared_ptr<const MacroDef> old = lookup(def->name);
    // Clang hides ordinary redefinition warnings in system headers. The WASI sysroot also
    // redefines __wasip1__ with an empty body.
    const bool clang = s_->config.compatibility == ast::Compatibility::clang;
    const bool suppress_system_redef = f.system && (clang || (s_->config.target && s_->config.target->is_wasm()));
    const auto history = header_macros_.find(def->name);
    const bool imported_disagreement = imported_macro_disagrees(def->name, *def, false);
    if (imported_disagreement) {
      if (!clang) report(f, *name, lex::LexDiag::imported_macro_conflict);
      else if (!f.system) report(f, *name, lex::LexDiag::imported_macro_redefined);
    } else if (old && !old->same_as(*def) && !suppress_system_redef) {
      report(f, *name, lex::LexDiag::macro_redefined);
    }
    if (clang && history != header_macros_.end()) history->second.clang_local_override = true;
    if (track_local_macros_) {
      const std::string_view word = s_->spellings.name(def->name);
      if (!lex::keyword(word) && word != "module" && word != "import")
        header_macros_[def->name].definitions.push_back({def, true, false});
    }
    macros_.insert_or_assign(def->name, std::move(def));
    touch(name->tok.payload);
  }

  // The constraints on a replacement list: the first violated, at its token.
  std::optional<std::pair<std::size_t, lex::LexDiag>> check_body(const MacroDef& def) const {
    const std::vector<Tok>& b = def.body;
    // [cpp.concat]/1: not at either end, nor at either end of a __VA_OPT__'s replacement.
    if (!b.empty() && b.front().kind == Tk::hashhash) return std::pair{std::size_t(0), lex::LexDiag::paste_at_edge};
    if (!b.empty() && b.back().kind == Tk::hashhash) return std::pair{b.size() - 1, lex::LexDiag::paste_at_edge};
    for (std::size_t k = 0; k < b.size(); ++k) {
      const Tok& t = b[k];
      // [cpp.replace.general]/5–6: __VA_ARGS__ and __VA_OPT__ only in a variadic macro.
      if (t.kind == Tk::identifier && (t.payload == va_args_ || t.payload == va_opt_) && !def.variadic)
        return std::pair{k, lex::LexDiag::va_outside_variadic};
      // Nor __VA_ARGS__ where the variable arguments have a name (GCC and Clang warn, and keep it).
      if (t.kind == Tk::identifier && t.payload == va_args_ && def.va_name)
        return std::pair{k, lex::LexDiag::va_args_named};
      if (is_va_opt(def, t)) {
        // [cpp.subst]/3: `__VA_OPT__ ( pp-tokens )`, not nested.
        if (k + 1 >= b.size() || b[k + 1].kind != Tk::l_paren) return std::pair{k + 1, lex::LexDiag::va_opt_malformed};
        std::size_t depth = 0, j = k + 1;
        for (; j < b.size(); ++j) {
          if (b[j].kind == Tk::l_paren) ++depth;
          else if (b[j].kind == Tk::r_paren && --depth == 0) break;
          else if (is_va_opt(def, b[j])) return std::pair{j, lex::LexDiag::va_opt_malformed};
        }
        if (j >= b.size()) return std::pair{k, lex::LexDiag::va_opt_malformed};
        if (j > k + 2 && (b[k + 2].kind == Tk::hashhash || b[j - 1].kind == Tk::hashhash))
          return std::pair{b[k + 2].kind == Tk::hashhash ? k + 2 : j, lex::LexDiag::paste_at_edge};  // a trailing one at `)`
      }
      // [cpp.stringize]/1: in a function-like macro, `#` is followed by a parameter.
      if (def.function_like && t.kind == Tk::hash &&
          (k + 1 >= b.size() || (!param(def, b[k + 1]) && !is_va_opt(def, b[k + 1]))))
        return std::pair{k + 1, lex::LexDiag::stringize_not_parameter};
    }
    return std::nullopt;
  }

  void undef(Frame& f, const PTok& d) {
    std::vector<PTok> line = rest_of_line(f);
    auto name = macro_name(f, d, line);
    if (!name) return;
    extra_tokens(f, line, 1);
    macros_.erase(name->tok.payload);
    if (auto history = header_macros_.find(name->tok.payload); history != header_macros_.end())
      for (HeaderMacro& macro : history->second.definitions) macro.active = false;
    touch(name->tok.payload);
  }

  // The answer of `macro(name)` for a definition: its spelling, whitespace, and its tokens'
  // offsets relative to its name.
  Fp128 fingerprint(const MacroDef& m) const {
    Hasher h;
    h.bytes(s_->spellings.name(m.name)).uint(u8(m.function_like)).uint(u8(m.variadic));
    for (u32 p : m.params) h.bytes(s_->spellings.name(p)).uint(u8(0));
    if (m.va_name) h.bytes(s_->spellings.name(*m.va_name)).uint(u8(1));  // unlike `rest, ...`
    h.uint(m.body.size());
    for (std::size_t i = 0; i < m.body.size(); ++i) {
      const Tok& t = m.body[i];
      h.uint(std::to_underlying(t.kind)).uint(t.flags).bytes(spelling(t, s_->spellings)).uint(u8(0)).uint(m.offsets[i] - m.offset);
    }
    return h.finish();
  }

  // [cpp.pragma]: `#pragma once` here; other pragmas pass through to `-E`.
  void pragma(Frame& f, const PTok& hash, const PTok& word) {
    std::vector<PTok> line = rest_of_line(f);
    if (f.collecting > 0) {  // as for #include: Clang rejects it too
      report(f, word, lex::LexDiag::directive_in_arguments);
      return;
    }
    if (!line.empty() && is_name(line[0], "once")) {
      if (frames_.size() == 1 && header_depth_ == 0)
        report(f, line[0], lex::LexDiag::pragma_once_in_main);
      else
        mark_once(f.file);
      extra_tokens(f, line, 1);
      return;
    }
    expand_openmp_pragma(f, line);
    Passthrough p{static_cast<u32>(f.out.tokens.size()), {}};
    p.tokens.push_back(hash);
    p.tokens.push_back(word);
    p.tokens.back().tok.flags &= u8(~tok_flag::space_before);  // `#pragma`, as Clang prints it
    p.tokens.insert(p.tokens.end(), line.begin(), line.end());
    f.out.passthrough.push_back(std::move(p));
  }

  // OpenMP 6.1 §5.1 expands the directive specification while preserving the `omp` introducer.
  void expand_openmp_pragma(Frame& f, std::vector<PTok>& line) {
    if (!s_->config.openmp || line.empty() || !is_name(line.front(), "omp")) return;
    auto expanded = expand_line(f, std::vector<PTok>(line.begin() + 1, line.end()));
    line.resize(1);
    line.insert(line.end(), expanded.begin(), expanded.end());
  }

  std::optional<Resolved> resolve_header(Frame& f, std::string_view spelled, IncludeForm form) {
    form.angled = spelled.starts_with('<');
    const auto r = resolve(s_->files, s_->config, spelled.substr(1, spelled.size() - 2), form, f.here, f.found_dir);
    ask(Question{Ask::include, s_->spellings.name(spelled), u32(form.angled) | u32(form.next) << 1,
                 std::to_underlying(f.file), f.found_dir, include_answer(r)});
    return r;
  }

  // [cpp.import]/4–6: each definition has one point of import and can be made inactive once.
  void import_header_macros(const HeaderUnit& unit) {
    for (const auto& [name, imported] : unit.macros) {
      auto& history = header_macros_[name];
      for (const HeaderMacro& incoming : imported.definitions) {
        const auto known = std::ranges::find(history.definitions, incoming.definition, &HeaderMacro::definition);
        if (known == history.definitions.end()) {
          history.definitions.push_back({incoming.definition, incoming.active, true});
          if (incoming.active) history.clang_local_override = false;
        } else if (!incoming.active) {
          known->active = false;
        }
      }
      touch(name);
    }
  }

  void header_import(Frame& f, const PTok& at, std::string_view spelling) {
    // The textual region cache stores a delta by spelling. Definition identities are local to
    // this import graph, so only the complete main file may be cached after an import.
    cacheable_ = false;
    const auto r = resolve_header(f, spelling, {});
    if (!r) {
      report(f, at, lex::LexDiag::include_not_found);
      fatal_ = true;
      return;
    }
    const Files::Content* content = s_->files.content(r->file);
    contract_assert(content);
    ask(Question{Ask::content, std::to_underlying(r->file), 0, 0, 0, content->fp});
    const auto known = headers_->find(r->file);
    if (known != headers_->end()) {
      if (known->second) import_header_macros(*known->second);
      else report(f, at, lex::LexDiag::header_unit_cycle);
      return;
    }
    if (header_depth_ >= max_include_depth) {
      report(f, at, lex::LexDiag::header_unit_depth);
      return;
    }
    auto& slot = (*headers_)[r->file];
    Unit child(*s_, headers_, header_depth_ + 1);
    const std::string path = s_->files.path(r->file);
    Tree processed = child.run(r->file, path, r->dir, s_->config.system_header(r->dir, false));
    slot.emplace(HeaderUnit{std::move(processed), std::move(child.header_macros_)});
    if (!slot->tree.main) return;
    // Keep filesystem observations from the import's separate macro scope.
    for (const Question& q : slot->tree.main->trace)
      if (q.ask == Ask::include || q.ask == Ask::embed_resource || q.ask == Ask::content) ask(q);
    std::vector<Bound> bindings;
    for (const RootBinding& b : slot->tree.main_bindings)
      bindings.push_back({file_index(f, b.file, b.file_name), b.offset, false, 0});
    f.out.includes.push_back({static_cast<u32>(f.out.tokens.size()), written(f, at),
                              slot->tree.main, std::move(bindings), true});
    if (slot->tree.main->fatal) {
      fatal_ = true;
      return;
    }
    import_header_macros(*slot);
  }

  static std::optional<std::pair<u32, u32>> written_include_range(const Frame& f, std::span<const PTok> operand) {
    const TokLoc first = operand.front().loc;
    const TokLoc last = operand.back().loc;
    bool directly_written = first.expansion == 0;
    if (first.expansion != 0) {
      const Expansion& argument = f.out.expansions[first.expansion];
      const Expansion& call = f.out.expansions[argument.parent];
      directly_written = argument.kind == ExpansionKind::argument && call.kind == ExpansionKind::function &&
                         call.site_file == 0 && call.parent == 0 && first.offset > call.site_offset &&
                         last.offset < call.operand_a;
    }
    if (operand.front().tok.kind == Tk::string_lit && first.file == 0 && directly_written) return std::nullopt;
    if (operand.front().tok.kind == Tk::less && first.file == 0 && first.offset < last.offset && directly_written &&
        std::ranges::all_of(operand, [&](const PTok& token) {
          return token.loc.file == first.file && token.loc.expansion == first.expansion;
        }) && std::ranges::is_sorted(operand, {}, [](const PTok& token) { return token.loc.offset; }))
      return std::pair{first.offset, last.offset};

    // Nested substitutions can assemble a header out of a different order of written tokens.
    // In that case, point to the complete outer invocation that produced the header.
    for (TokLoc at = first; at.expansion != 0;) {
      const Expansion& expansion = f.out.expansions[at.expansion];
      if (expansion.kind == ExpansionKind::function && expansion.site_file == 0 && expansion.parent == 0 &&
          expansion.operand_a != 0)
        return std::pair{expansion.site_offset, expansion.operand_a - 1};
      at = {expansion.site_file, expansion.parent, expansion.site_offset};
    }
    return std::nullopt;
  }

  // [cpp.include]
  void include(Frame& f, const PTok& d, IncludeForm form) {
    if (f.collecting > 0) {  // [cpp.replace.general]/13 leaves it undefined; Clang rejects it too
      report(f, d, lex::LexDiag::directive_in_arguments);
      rest_of_line(f);
      return;
    }
    PTok h = lex_next(f, true);
    std::string spelled;
    std::vector<PTok> line;
    std::size_t used = 0;
    if (h.tok.kind == Tk::header_name && same_line(h)) {
      spelled = s_->spellings.name(h.tok.payload);
      line = rest_of_line(f);
      extra_tokens(f, line, 0);
    } else {
      // [cpp.include]/7: the line is macro-replaced and must form a header name.
      f.pending.push_front(h);
      line = expand_line(f, rest_of_line(f));
      spelled = header_spelling(line, used, s_->config.compatibility);
      if (spelled.size() < 3) {
        report(f, line.empty() ? d : line[0], lex::LexDiag::include_expected);
        return;
      }
      extra_tokens(f, line, used);
      h = line[0];
    }
    std::string_view header = std::string_view(spelled).substr(1, spelled.size() - 2);
    auto r = resolve_header(f, spelled, form);
    auto unavailable = lex::LexDiag::include_not_found;
    if (header.starts_with('/')) unavailable = lex::LexDiag::include_absolute_not_readable;
    else if (form.next) unavailable = lex::LexDiag::include_next_not_found;
    const auto report_unavailable = [&] {
      const auto range = used == 0 ? std::nullopt : written_include_range(f, std::span(line).first(used));
      report(f, range ? range->first : written(f, h), unavailable);
      Diag& diagnostic = f.out.diags.back();
      diagnostic.header_spelling = spelled;
      if (range) diagnostic.last_token_offset = range->second;
      fatal_ = true;
    };
    if (!r) {
      report_unavailable();
      return;
    }
    bool once = once_.contains(r->file);
    ask(Question{Ask::once, std::to_underlying(r->file), 0, 0, 0, Fp128{once ? 1u : 0u, 0}});
    if (once) return;
    if (frames_.size() >= max_include_depth) {
      report(f, h, lex::LexDiag::include_too_deep);
      fatal_ = true;
      return;
    }
    const Files::Content* c = s_->files.content(r->file);
    ask(Question{Ask::content, std::to_underlying(r->file), 0, 0, 0, c ? c->fp : Fp128{}});
    if (!c) {
      report_unavailable();
      return;
    }
    // The presumed name: as spelled, in the includer's presumed directory or the search directory.
    std::string presumed;
    if (header.starts_with('/')) presumed = header;
    else if (r->dir == includer_dir) {
      std::string dir = directory_of(f.presumed);
      presumed = (dir.empty() ? std::string(".") : dir) + "/" + std::string(header);
    } else {
      u32 nq = static_cast<u32>(s_->config.quote_dirs.size());
      std::string dir = r->dir < nq ? s_->config.quote_dirs[r->dir] : s_->config.angle_dirs[r->dir - nq];
      presumed = dir + (dir.ends_with('/') ? "" : "/") + std::string(header);
    }
    u32 at = static_cast<u32>(f.out.tokens.size());
    std::vector<Bound> bounds;
    std::shared_ptr<const FileRegion> child =
        enter(r->file, presumed, r->dir, s_->config.system_header(r->dir, f.system), *c, bounds);
    // Placed after the directive's own diagnostics, at its last token.
    u32 end = line.empty() ? site(f, h) : site(f, line.back());
    f.out.includes.push_back(Include{at, end, std::move(child), std::move(bounds)});
  }

  enum class LineMode { normal, embed_name, embed_params };

  // A directive's tokens, fully macro-replaced; replacement does not read past them.
  std::vector<PTok> expand_line(Frame& f, std::vector<PTok> toks, LineMode mode = LineMode::normal) {
    auto saved = std::exchange(f.contexts, {});
    bool space = std::exchange(f.pending_space, false);
    f.contexts.push_back(Context{std::move(toks), 0, std::nullopt, true});
    std::vector<PTok> out;
    const bool condition = f.in_condition;
    bool angle = false, offset = false;
    std::size_t depth = 0;
    for (;;) {
      PTok t = next(f);
      Tk kind = t.tok.kind;
      if (kind == Tk::eof) break;
      if (mode == LineMode::embed_name) {
        if (out.empty()) angle = kind == Tk::less;
        if (!angle || kind == Tk::greater) mode = LineMode::embed_params;
      } else if (mode == LineMode::embed_params) {
        if (depth == 0) {
          // The standard C++ offset uses [cpp.cond], protecting a defined operand from replacement.
          // Limit's explicit ban on defined is checked when its expression is parsed.
          if (kind == Tk::l_paren) f.in_condition = offset;
          offset = language() == lex::SourceLanguage::cxx && is_name(t, "offset") &&
                   (out.empty() || out.back().tok.kind != Tk::coloncolon);
        }
        if (kind == Tk::l_paren) ++depth;
        if (kind == Tk::r_paren && depth != 0 && --depth == 0) f.in_condition = condition;
      }
      out.push_back(t);
    }
    f.in_condition = condition;
    // Pop the barrier and whatever replacement ended with it.
    while (!f.contexts.empty()) {
      Context& c = f.contexts.back();
      if (c.macro) {
        if (--f.active[*c.macro] == 0) f.active.erase(*c.macro);
      }
      f.contexts.pop_back();
    }
    f.contexts = std::move(saved);
    f.pending_space = space;
    return out;
  }

  Session* s_;
  HeaderUnits root_headers_;
  HeaderUnits* headers_;
  std::size_t header_depth_;
  u32 counter_ = 0;  // `__COUNTER__`
  u32 va_args_ = s_->spellings.name("__VA_ARGS__");
  u32 va_opt_ = s_->spellings.name("__VA_OPT__");
  std::vector<std::unique_ptr<Frame>> frames_;
  std::unordered_map<u32, std::shared_ptr<const MacroDef>> macros_;
  std::map<u32, MacroHistory> header_macros_;
  std::set<FileId> once_;
  bool fatal_ = false;
  bool cacheable_ = true;
  bool track_local_macros_ = false;
};

}  // namespace ycxx::pp
