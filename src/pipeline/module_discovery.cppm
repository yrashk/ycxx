// Discover named module declarations and imports in the selected preprocessing view (#1349).
export module ycxx.pipeline:module_discovery;

import std;
import ycxx.engine;
import ycxx.items;
import ycxx.lex;
import ycxx.pp;
import :lines;

export namespace ycxx::pipeline {

bool module_identifier_spelling(std::string_view text) {
  const auto first = lex::unicode::decode_utf8(text);
  if (!first || !lex::unicode::is_identifier_start(first->c)) return false;
  text.remove_prefix(first->length);
  while (!text.empty()) {
    const auto next = lex::unicode::decode_utf8(text);
    if (!next || !lex::unicode::is_identifier_continue(next->c)) return false;
    text.remove_prefix(next->length);
  }
  return true;
}

bool primary_module_spelling(std::string_view name) {
  return !name.empty() && std::ranges::all_of(std::views::split(name, '.'), [](auto part) {
    const std::string_view component(part.begin(), part.end());
    return component != "module" && component != "import" && !lex::keyword(component) &&
           !lex::alternative_token(component) && module_identifier_spelling(component);
  });
}

enum class ModuleDirectiveKind { interface_unit, implementation_unit, import, exported_import };

std::string_view module_directive_name(ModuleDirectiveKind kind) {
  switch (kind) {
    case ModuleDirectiveKind::interface_unit: return "interface unit";
    case ModuleDirectiveKind::implementation_unit: return "implementation unit";
    case ModuleDirectiveKind::import: return "import";
    case ModuleDirectiveKind::exported_import: return "export import";
  }
  std::unreachable();
}

struct ModuleDirective {
  ModuleDirectiveKind kind;
  std::string name;
  std::string path;  // physical file containing the first keyword
  std::uint32_t line;
  std::uint32_t column;  // both from 1, in physical lines and byte columns
  bool operator==(const ModuleDirective&) const = default;
};

struct ModuleScan {
  std::vector<ModuleDirective> directives;
  bool complete = false;
  bool operator==(const ModuleScan&) const = default;
};

struct ModuleDirectives {
  using Key = pp::FileId;
  using Value = ModuleScan;
  static engine::query_task<Value> run(engine::Ctx& cx, Key file);
  static std::string show(const Value& scan);
  static engine::SourceSpan trace_span(const engine::Db& db, Key file) { return pp::file_span(db, file); }
};

}  // namespace ycxx::pipeline

namespace ycxx::pipeline {
engine::query_task<ModuleScan> ModuleDirectives::run(engine::Ctx& cx, Key file) {
  ModuleScan scan;
  const auto& source = cx.fetch<pp::SourceOf>(file);
  const bool disk = source.config.view == pp::View::disk;
  if (const auto* overlay = pp::host_overlay_content(source.config, source.cwd, source.path)) {
    if (!*overlay) co_return scan;
  } else if (!disk && !pp::source_content(cx, source, source.path)) {
    co_return scan;
  }
  const auto& region = co_await cx.fetch<pp::Pp>(file);
  const auto& diagnostics = co_await cx.fetch<engine::DiagsOf>(cx.cell_of<pp::Pp>(file));
  scan.complete = std::ranges::none_of(diagnostics, [](const engine::Diagnostic& d) {
    const auto kind = lex::lex_diag_of(d.id);
    // This check leaves all directives in the phase-4 result, including the
    // import it may report in a global fragment.
    return kind && *kind != lex::LexDiag::global_module_text &&
           lex::message_of(*kind).severity == lex::Severity::error;
  });

  std::string enclosing;
  std::map<std::uint16_t, LineTable> lines;
  for (std::uint32_t i = 0; i < region.size(); ++i) {
    const auto directive = items::module_directive(region, i);
    if (region.tokens[i].kind == lex::Tk::kw_export && region.tokens[i].has(lex::tok_flag::directive) && !directive) {
      ++i;  // the following keyword is also marked, including on a malformed directive
      continue;
    }
    if (!directive) continue;
    const auto site = region.site(i);
    i = directive->end - 1;
    using Syntax = items::ModuleDirectiveKind;
    if (directive->kind != Syntax::import && directive->kind != Syntax::declaration) continue;
    const bool is_import = directive->kind == Syntax::import;
    std::string name = directive->name;
    if (is_import && name.starts_with(':')) name.insert(0, enclosing);
    if (!is_import) enclosing = name.substr(0, name.find(':'));

    const std::string& path = region.files[site.file];
    auto table = lines.find(site.file);
    if (table == lines.end()) {
      if (disk && path == region.files.front())
        table = lines.try_emplace(site.file, cx.fetch<pp::FileText>(file)).first;
      else {
        const auto& text = pp::source_content(cx, source, path);
        if (!text) {
          scan.complete = false;
          continue;
        }
        table = lines.try_emplace(site.file, *text).first;
      }
    }
    const auto [line, column] = table->second.line_column(site.offset);
    using Kind = ModuleDirectiveKind;
    const auto kind = is_import ? (directive->exported ? Kind::exported_import : Kind::import)
                                : (directive->exported ? Kind::interface_unit : Kind::implementation_unit);
    scan.directives.push_back({kind, std::move(name), path, line, column});
  }
  co_return scan;
}

std::string ModuleDirectives::show(const Value& scan) {
  std::string out = scan.complete ? "complete" : "incomplete";
  for (const auto& d : scan.directives)
    std::format_to(std::back_inserter(out), "\n{}:{}:{}: {} {}", d.path, d.line, d.column,
                   module_directive_name(d.kind), d.name);
  return out;
}

}  // namespace ycxx::pipeline
