// Read-only descriptions and semantic comparisons of build plans (#1256).
module;
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

export module ycxx.build.inspection;

import std;
import ycxx.ast;
import ycxx.build.inspection_html;
import ycxx.build.inspection_model;
import ycxx.build.manifest;
import ycxx.build.module_graph_diff;
import ycxx.build.plan;
import ycxx.build.project;
import ycxx.lex;
import ycxx.lsp;
import ycxx.pipeline;

export namespace ycxx::build {

enum class InspectionFormat { text, json, source, html, tree };

std::expected<std::string, pipeline::Message> show_project(
    const std::filesystem::path& cwd, std::string_view target, InspectionFormat format,
    const RuleToolchain& toolchain, const std::optional<std::filesystem::path>& against = std::nullopt,
    const ast::Target* selected_target = nullptr);

std::expected<std::string, pipeline::Message> show_targets(
    const std::filesystem::path& cwd, InspectionFormat format);

}  // namespace ycxx::build

namespace ycxx::build {

struct PlanComparison {
  int schema = 1;
  std::string target;
  std::vector<PlanChange> changes;
  std::optional<ModuleGraphChanges> module_changes = std::nullopt;
  std::optional<std::vector<DependencyOccurrenceChange>> dependency_changes = std::nullopt;
  std::optional<std::vector<ValueBindingOccurrenceChange>> value_binding_changes = std::nullopt;
};

namespace {

using FactKey = std::tuple<std::string_view, std::string_view, std::string_view>;
using FactIndex = std::map<FactKey, const PlanFact*>;

std::expected<FactIndex, std::string> index_facts(const PlanInspection& plan) {
  FactIndex index;
  for (const PlanFact& fact : plan.facts) {
    if (!index.emplace(FactKey{fact.kind, fact.target, fact.name}, &fact).second)
      return std::unexpected(std::format("duplicate {} '{}' in '{}'", fact.kind, fact.name, fact.target));
  }
  return index;
}

std::expected<PlanComparison, std::string> compare(const PlanInspection& before, const PlanInspection& after) {
  if (before.schema != after.schema)
    return std::unexpected(std::format("unsupported build snapshot schema {}", before.schema));
  if (before.target != after.target)
    return std::unexpected(std::format("snapshot is for '{}', expected '{}'", before.target, after.target));
  const auto unresolved = [](const PlanFact& fact) { return fact.kind == unresolved_fact_kind; };
  if (std::ranges::any_of(before.facts, unresolved) || std::ranges::any_of(after.facts, unresolved))
    return std::unexpected("cannot compare plans with unresolved rules. Build the targets before taking and comparing snapshots.");
  auto old_facts = index_facts(before);
  if (!old_facts) return std::unexpected(old_facts.error());
  auto new_facts = index_facts(after);
  if (!new_facts) return std::unexpected(new_facts.error());

  PlanComparison diff{.target = after.target, .changes = {}};
  for (const auto& [key, fact] : *old_facts) {
    const auto found = new_facts->find(key);
    if (found == new_facts->end()) diff.changes.push_back({"removed", *fact, std::nullopt});
    else if (found->second->value != fact->value) diff.changes.push_back({"changed", *fact, *found->second});
  }
  for (const auto& [key, fact] : *new_facts)
    if (!old_facts->contains(key)) diff.changes.push_back({"added", std::nullopt, *fact});
  return diff;
}

auto dependency_identity(const PlanDependencyEdge& edge) {
  using Key = std::tuple<std::string_view, std::string_view, std::string_view,
                         std::optional<std::string_view>, std::optional<std::string_view>>;
  const auto view = [](const std::string& text) { return std::string_view(text); };
  return Key{edge.consumer, edge.usage, edge.producer, edge.output.transform(view), edge.binding.transform(view)};
}

auto value_binding_identity(const PlanValueDependencyEdge& edge) {
  using Key = std::tuple<std::string_view, std::string_view, std::string_view, std::string_view, std::string_view>;
  return Key{edge.consumer, edge.usage, edge.binding, edge.producer, edge.export_name};
}

template<class Edge, class Identity>
std::vector<OccurrenceChange<Edge>> compare_dependency_occurrences(
    const std::vector<Edge>& before, const std::vector<Edge>& after, Identity identity) {
  using Key = std::invoke_result_t<Identity, const Edge&>;
  struct Occurrences {
    std::vector<const Edge*> before;
    std::vector<const Edge*> after;
  };
  std::map<Key, Occurrences> grouped;
  for (const auto& edge : before) grouped[identity(edge)].before.push_back(&edge);
  for (const auto& edge : after) grouped[identity(edge)].after.push_back(&edge);

  const auto ordered_sites = [](const std::vector<const Edge*>& occurrences) {
    std::vector<Edge> result;
    result.reserve(occurrences.size());
    for (const auto* edge : occurrences) result.push_back(*edge);
    std::ranges::sort(result, {}, [](const auto& edge) {
      const auto& [path, line, column] = edge.location;
      return std::tie(path, line, column);
    });
    return result;
  };
  std::vector<OccurrenceChange<Edge>> changes;
  for (const auto& [old_edges, new_edges] : grouped | std::views::values) {
    if (old_edges.size() != new_edges.size())
      changes.push_back({ordered_sites(old_edges), ordered_sites(new_edges)});
  }
  return changes;
}

std::string as_tree(const PlanInspection& inspection) {
  struct Edge {
    std::string_view producer;
    std::string label;
  };
  std::map<std::string_view, std::vector<Edge>> dependencies;
  const auto& graph = *inspection.dependency_graph;
  const auto quoted = [](std::string_view text) {
    return lsp::dump(lsp::to_json(std::string(text)));
  };
  for (const auto& edge : graph.edges) {
    auto label = edge.usage;
    if (edge.output) label += std::format(" {}", quoted(*edge.output));
    dependencies[edge.consumer].push_back({edge.producer, std::move(label)});
  }
  if (graph.value_edges)
    for (const auto& edge : *graph.value_edges)
      dependencies[edge.consumer].push_back({edge.producer, std::format("{} {}", edge.usage, quoted(edge.export_name))});

  std::string out = quoted(inspection.target) + "\n";
  std::set<std::string_view> seen{inspection.target};
  const auto render = [&](this const auto& visit, std::string_view name, const std::string& indent) -> void {
    const auto children = dependencies.find(name);
    if (children == dependencies.end()) return;
    for (const auto& [i, edge] : std::views::enumerate(children->second)) {
      const bool last = static_cast<std::size_t>(i + 1) == children->second.size();
      const bool first = seen.insert(edge.producer).second;
      std::format_to(std::back_inserter(out), "{}{}{} ({}){}\n", indent, last ? "└─ " : "├─ ",
                     quoted(edge.producer), edge.label, first ? "" : " · shown above");
      if (first) visit(edge.producer, indent + (last ? "   " : "│  "));
    }
  };
  render(inspection.target, {});
  if (!graph.complete) {
    out += "Partial tree · some rules need build results.\n";
    for (const auto& fact : inspection.facts)
      if (fact.kind == unresolved_fact_kind)
        std::format_to(std::back_inserter(out), "  Waiting for {} ({})\n", quoted(fact.target), quoted(fact.name));
  }
  return out;
}

std::expected<std::string, std::string> read_text(const std::filesystem::path& path, std::string_view kind) {
  const auto name = path.generic_string<char>();
  std::error_code error;
  std::ifstream file;
  if (!std::filesystem::is_directory(path, error)) file.open(path, std::ios::binary);
  if (!file.is_open()) return std::unexpected(std::format("cannot open {} '{}'", kind, name));
  std::string text;
  std::array<char, 8192> buffer;
  while (file.read(buffer.data(), buffer.size()) || file.gcount() != 0)
    text.append(buffer.data(), static_cast<std::size_t>(file.gcount()));
  if (!file.eof() || file.bad()) return std::unexpected(std::format("cannot read {} '{}'", kind, name));
  return text;
}

std::expected<std::string, std::string> read_catalog_manifest(const std::filesystem::path& path) {
  const auto name = path.generic_string<char>();
  std::error_code error;
  const auto status = std::filesystem::status(path, error);
  if (error || !std::filesystem::exists(status))
    return std::unexpected(std::format("cannot open build definition '{}'", name));
  const auto not_regular = [&] {
    return std::unexpected(std::format("build definition '{}' is not a regular file", name));
  };
  if (!std::filesystem::is_regular_file(status)) return not_regular();

  struct Fd {
    explicit Fd(int value) : value(value) {}
    Fd(const Fd&) = delete;
    ~Fd() { if (value >= 0) ::close(value); }
    int value;
  };
  // The path can change after status(). Check the opened file before reading it.
  const Fd file(::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC));
  if (file.value < 0) return std::unexpected(std::format("cannot open build definition '{}'", name));
  struct stat opened{};
  if (::fstat(file.value, &opened) != 0)
    return std::unexpected(std::format("cannot stat build definition '{}'", name));
  if (!S_ISREG(opened.st_mode)) return not_regular();

  std::string contents;
  std::array<char, 8192> buffer;
  for (;;) {
    const auto size = ::read(file.value, buffer.data(), buffer.size());
    if (size == 0) return contents;
    if (size < 0) {
      if (errno == EINTR) continue;
      return std::unexpected(std::format("cannot read build definition '{}'", name));
    }
    contents.append(buffer.data(), static_cast<std::size_t>(size));
  }
}

std::optional<SourceLocation> invalid_utf8_location(std::string_view text) {
  auto rest = text;
  while (!rest.empty()) {
    const auto decoded = lex::unicode::decode_utf8(rest);
    if (!decoded) {
      const auto prefix = text.substr(0, text.size() - rest.size());
      const auto line = static_cast<std::size_t>(std::ranges::count(prefix, '\n')) + 1;
      const auto newline = prefix.rfind('\n');
      const auto column = newline == std::string_view::npos ? prefix.size() + 1 : prefix.size() - newline;
      return SourceLocation{line, column};
    }
    rest.remove_prefix(decoded->length);
  }
  return std::nullopt;
}

pipeline::Message inspection_error(std::string text, std::string code = "build.inspection") {
  // A command-line operand or a path on POSIX can contain bytes that JSON cannot represent.
  if (invalid_utf8_location(text)) {
    std::string escaped;
    std::string_view rest = text;
    while (!rest.empty()) {
      if (const auto decoded = lex::unicode::decode_utf8(rest)) {
        escaped.append(rest.substr(0, decoded->length));
        rest.remove_prefix(decoded->length);
      } else {
        std::format_to(std::back_inserter(escaped), "\\x{:02x}", static_cast<unsigned char>(rest.front()));
        rest.remove_prefix(1);
      }
    }
    text = std::move(escaped);
  }
  return {.offset = std::nullopt, .text = std::move(text), .where = "ycxx", .code = std::move(code)};
}

pipeline::Message manifest_diagnostic(std::string_view bytes, const ManifestError& error) {
  auto result = inspection_error(error.message, "build.manifest.syntax");
  if (error.assignment_field)
    result.text += std::format(" after field {:?}", *error.assignment_field);
  result.where = std::format("build.ycxx:{}:{}", error.location.line, error.location.column);
  const auto offset = manifest_byte_offset(bytes, error.location);
  if (!offset || !std::in_range<std::uint32_t>(bytes.size())) return result;

  const pipeline::LineTable lines(bytes);
  auto first = lines.line_column(static_cast<std::uint32_t>(*offset));
  const auto start = lines.start_of(first.line);
  const auto excerpt = bytes.substr(start, bytes.find_first_of("\r\n", start) - start);
  const auto column = std::min<std::size_t>(first.column - 1, excerpt.size());
  first.column = static_cast<std::uint32_t>(column + 1);
  const auto token = lex::unicode::decode_utf8(excerpt.substr(column));
  const auto width = static_cast<std::uint32_t>(token ? token->length : column < excerpt.size());
  const pipeline::LineColumn end{first.line, first.column + width};
  std::uint32_t first_utf16 = 0;
  auto prefix = excerpt.substr(0, column);
  while (!prefix.empty()) {
    const auto decoded = lex::unicode::decode_utf8(prefix);
    first_utf16 += decoded && decoded->c > 0xffff ? 2 : 1;
    prefix.remove_prefix(decoded ? decoded->length : 1);
  }
  const auto end_utf16 = first_utf16 + (width ? token && token->c > 0xffff ? 2 : 1 : 0);
  result.where = std::format("build.ycxx:{}:{}", first.line, first.column);
  result.offset = static_cast<std::uint32_t>(*offset);
  result.source = pipeline::DiagnosticSource{"build.ycxx", first, end, std::string(excerpt), first_utf16, end_utf16};

  if (error.assignment_field && width != 0) {
    const std::string edit = "= ";
    auto repaired = std::string(bytes);
    repaired.insert(*offset, edit);
    if (parse_manifest(repaired))
      result.insertion = pipeline::DiagnosticInsertion{"build.ycxx", first, first_utf16, edit};
  }
  return result;
}

pipeline::Message manifest_encoding_diagnostic(std::string_view bytes, SourceLocation location) {
  auto result = manifest_diagnostic(bytes, {location, "invalid UTF-8 in build definition"});
  result.code = "build.manifest.encoding";
  return result;
}

std::expected<PlanInspection, std::string> read_snapshot(const std::filesystem::path& path) {
  const auto text = read_text(path, "build snapshot");
  if (!text) return std::unexpected(text.error());
  const auto name = path.generic_string<char>();
  auto json = lsp::parse(*text);
  if (!json) return std::unexpected(std::format("{}: {}", name, json.error()));
  auto plan = lsp::from_json<PlanInspection>(*json);
  if (!plan) return std::unexpected(std::format("{}: {}", name, plan.error()));
  return std::move(*plan);
}

std::string fact_text(const PlanFact& fact) {
  const std::string value = fact.name == fact.value
      ? fact.value : std::format("{}  {}", fact.name, fact.value);
  std::string text = std::format("{}  {}  {}", fact.target, fact.kind, value);
  if (!fact.origin.empty()) text += std::format("  · {}", fact.origin);
  if (fact.line) text += std::format("  · build.ycxx:{}:{}", fact.line, fact.column);
  return text;
}

std::string as_text(const PlanInspection& plan) {
  std::string text = std::format("{}\n", plan.target);
  for (const PlanFact& fact : plan.facts) text += std::format("  {}\n", fact_text(fact));
  return text;
}

std::string diff_text(const PlanComparison& diff) {
  if (diff.changes.empty()) return std::format("{}  ·  no semantic changes\n", diff.target);
  std::string text = std::format("{}  ·  changes\n", diff.target);
  for (const PlanChange& change : diff.changes) {
    if (change.before) text += std::format("  - {}\n", fact_text(*change.before));
    if (change.after) text += std::format("  + {}\n", fact_text(*change.after));
  }
  return text;
}

}  // namespace

std::expected<std::string, pipeline::Message> show_targets(const std::filesystem::path& cwd, InspectionFormat format) {
  if (format == InspectionFormat::source || format == InspectionFormat::tree)
    return std::unexpected(inspection_error("--targets requires text, JSON, or HTML output"));
  const auto text = read_catalog_manifest(cwd / "build.ycxx");
  if (!text) return std::unexpected(inspection_error(text.error(), "build.inspection.manifest"));
  if (const auto location = invalid_utf8_location(*text))
    return std::unexpected(manifest_encoding_diagnostic(*text, *location));
  auto manifest = parse_manifest(*text);
  if (!manifest) return std::unexpected(manifest_diagnostic(*text, manifest.error()));

  TargetCatalog catalog;
  for (auto& target : manifest->targets)
    catalog.targets.push_back({std::move(target.name), std::move(target.kind),
                               {.line = target.location.line, .column = target.location.column}});
  std::ranges::sort(catalog.targets, {}, &TargetCatalogEntry::name);
  if (format == InspectionFormat::json) return lsp::dump(lsp::to_json(catalog)) + "\n";
  if (format == InspectionFormat::html) return render_target_catalog_html(catalog, *text);

  std::string out = "Workspace targets\n";
  if (catalog.targets.empty()) out += "  No target declarations.\n";
  for (const auto& entry : catalog.targets) {
    const auto& [path, line, column] = entry.location;
    std::format_to(std::back_inserter(out), "  {}  {}  {}:{}:{}\n",
                   lsp::dump(lsp::to_json(entry.name)), entry.kind, path, line, column);
  }
  return out;
}

std::expected<std::string, pipeline::Message> show_project(
    const std::filesystem::path& cwd, std::string_view target, InspectionFormat format,
    const RuleToolchain& toolchain, const std::optional<std::filesystem::path>& against,
    const ast::Target* selected_target) {
  if (format == InspectionFormat::source) {
    if (against) return std::unexpected(inspection_error("--against requires text, JSON, or HTML output"));
    auto text = read_text(cwd / "build.ycxx", "build definition");
    if (!text) return std::unexpected(inspection_error(std::move(text.error()), "build.inspection.manifest"));
    return std::move(*text);
  }
  if (against && format == InspectionFormat::tree)
    return std::unexpected(inspection_error("--tree cannot be combined with --against"));
  std::optional<ManifestParseEvidence> syntax;
  auto inspected = inspect_built_project(cwd, target, toolchain, syntax, selected_target,
                                         format == InspectionFormat::tree);
  if (!inspected) {
    if (syntax) {
      if (const auto location = invalid_utf8_location(syntax->definition))
        return std::unexpected(manifest_encoding_diagnostic(syntax->definition, *location));
      return std::unexpected(manifest_diagnostic(syntax->definition, syntax->error));
    }
    return std::unexpected(inspection_error(std::move(inspected.error())));
  }
  if (format == InspectionFormat::tree) return as_tree(*inspected);

  if (against) {
    auto before = read_snapshot(cwd / *against);
    if (!before) return std::unexpected(inspection_error(std::move(before.error()), "build.inspection.snapshot"));
    auto diff = compare(*before, *inspected);
    if (!diff) return std::unexpected(inspection_error(std::move(diff.error()), "build.inspection.snapshot"));
    if (format == InspectionFormat::json || format == InspectionFormat::html) {
      if (before->module_graph && inspected->module_graph) {
        auto modules = compare_module_graph(*before->module_graph, *inspected->module_graph);
        if (!modules) return std::unexpected(inspection_error(std::move(modules.error()), "build.inspection.snapshot"));
        diff->module_changes = std::move(*modules);
      }
      const auto& old_dependencies = before->dependency_graph;
      const auto& new_dependencies = inspected->dependency_graph;
      if (old_dependencies && new_dependencies && old_dependencies->complete && new_dependencies->complete) {
        diff->dependency_changes = compare_dependency_occurrences(old_dependencies->edges, new_dependencies->edges,
                                                                   dependency_identity);
        if (old_dependencies->value_edges && new_dependencies->value_edges)
          diff->value_binding_changes = compare_dependency_occurrences(*old_dependencies->value_edges,
                                                                       *new_dependencies->value_edges,
                                                                       value_binding_identity);
      }
    }
    if (format == InspectionFormat::json) return lsp::dump(lsp::to_json(*diff)) + "\n";
    if (format == InspectionFormat::html) {
      std::optional<ModuleGraphComparison> modules;
      if (diff->module_changes) modules.emplace(ModuleGraphComparison{*before->module_graph, *diff->module_changes});
      return render_inspection_html(*inspected, &diff->changes, modules, diff->dependency_changes,
                                    diff->value_binding_changes);
    }
    return diff_text(*diff);
  }

  if (format == InspectionFormat::json) return lsp::dump(lsp::to_json(*inspected)) + "\n";
  if (format == InspectionFormat::html) return render_inspection_html(*inspected);
  return as_text(*inspected);
}

}  // namespace ycxx::build
