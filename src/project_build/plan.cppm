// Resolve reachable declarations and capture the external action inputs for a build request.
module;
#include <unistd.h>

export module ycxx.build.plan;

import std;
import ycxx.build.action;
import ycxx.build.inspection_model;
import ycxx.build.manifest;
import ycxx.build.publication;
import ycxx.build.rule_compilers;
import ycxx.build.rule_protocol;
import ycxx.ast.target;
import ycxx.diagnostics;
import ycxx.hash;
import ycxx.lex;
import ycxx.pp;
import ycxx.proposals;
import ycxx.sema.check_catalog;

export namespace ycxx::build {

struct ArtifactInputPlan {
  std::string name;
  std::string path;
  std::size_t producer;
  std::size_t output;
};

struct HostArtifactInputPlan {
  std::string name;
  std::string path;
  std::size_t executable;
};

struct GeneratorPlan {
  std::string name;
  Action action;
  std::vector<ActionInput> inputs;
  std::string tool_fingerprint;
  std::vector<ArtifactInputPlan> artifact_inputs = {};
  bool native_outputs = false;
  std::vector<HostArtifactInputPlan> host_inputs = {};
  bool host_dependent = false;
};

struct SourcePlan {
  std::string path;
  std::vector<std::string> includes;
  // The proposals its translation unit is compiled with (`-fproposal=`, DECISIONS §1.9).
  proposals::Set proposals = {};
  // Its compatibility mode (`-fcompat=`, DECISIONS §1.8).
  ast::Compatibility compatibility = ast::Compatibility::spec;
  std::vector<sema::query::SourceCheck> checks = {};
  lex::SourceStandard standard = lex::SourceStandard::cxx26;
};

struct ArtifactOutputPlan {
  std::size_t producer;
  std::size_t output;
};

struct HostExecutablePlan {
  std::string name;
  std::vector<SourcePlan> sources;
  std::vector<ArtifactOutputPlan> generated_inputs = {};
  std::size_t first_own_source = 0;
  std::vector<ArtifactOutputPlan> link_inputs = {};
  sema::query::CheckLevel policies = sema::query::CheckLevel::off;
};

using LinkInputPlan = ArtifactOutputPlan;

struct ProjectPlan {
  std::vector<GeneratorPlan> generators;
  std::vector<SourcePlan> sources;
  std::vector<ArtifactOutputPlan> runtime_assets = {};
  std::vector<LinkInputPlan> link_inputs = {};
  std::vector<HostExecutablePlan> host_executables = {};
  sema::query::CheckLevel policies = sema::query::CheckLevel::off;
  struct ModuleFile {
    std::string name;
    std::string path;
    SourceLocation location;
  };
  std::vector<ModuleFile> module_files = {};
};

struct UnknownManifestField {
  SourceLocation location;
  std::optional<SourceRange> range;
  std::string message;
  std::string help;
  std::string path = "build.ycxx";
  std::optional<std::string> snapshot{};
  std::string context{};
};

struct RuleInputPlan {
  ProjectPlan producers;
  std::vector<ArtifactInputPlan> inputs;
};

struct RuleWitnessPlan {
  GeneratorPlan witness;
  ProjectPlan producers;
  std::optional<std::string> schema;
};

struct ProjectWatchState {
  Fp128 stamp;
  std::vector<std::string> paths;
  std::optional<RuleDemand> pending = std::nullopt;
};

struct RuleToolchain {
  std::string executable;
  std::uint64_t executable_build;
  std::optional<std::string> path;
};

// Successful content reads shared by compiler aliases and packages in one validation pass.
// Start a new pass after an effect and for each watch poll.
using RuleCompilerFingerprints = std::map<std::string, Fp128>;

struct RulePackageAction {
  Action action;
  std::string tool_fingerprint;
  bool native = false;
  bool cxx = false;
};

struct RulePackagePlan {
  std::vector<RulePackageAction> candidates;
  std::vector<ActionInput> inputs;
  std::vector<std::string> observed_paths;
  std::vector<std::string> probe_flags;
  std::vector<std::string> probe_inputs;
};

std::string generated_path(const std::filesystem::path& cwd, std::string_view generator,
                           std::string_view filename, std::string_view native_triple = {});
std::string host_generated_path(const std::filesystem::path& cwd, std::string_view generator,
                                std::string_view filename);
std::optional<diagnostics::DiagnosticSource> manifest_diagnostic_source(std::string_view definition, SourceRange range);
diagnostics::Message manifest_syntax_diagnostic(const ManifestError& error, std::string_view definition,
                                                std::string_view path = "build.ycxx");
// Reobserve planning inputs without launching any actions. Native source contents and include
// probes are tracked separately by the daemon's file table.
ProjectWatchState watch_project(const std::filesystem::path& cwd, std::string_view target,
                                std::span<const RuleExpansion> expansions, std::string_view native_triple = {});
std::expected<PlanInspection, std::string> inspect_project(
    const std::filesystem::path& cwd, std::string_view target, std::span<const RuleExpansion> expansions,
    std::string_view native_triple, ProjectPlan& resolved, std::optional<UnknownManifestField>& field,
    std::optional<ManifestParseEvidence>& syntax,
    std::optional<diagnostics::Message>& planning_error);
std::expected<std::variant<ProjectPlan, RuleDemand>, std::string> plan_with_rules(
    const std::filesystem::path& cwd, std::string_view target, std::span<const RuleExpansion> expansions,
    std::optional<Fp128>* definition = nullptr, ProjectWatchState* watch = nullptr,
    std::string_view native_triple = {}, std::optional<UnknownManifestField>* diagnostic = nullptr,
    std::optional<ManifestParseEvidence>* syntax = nullptr,
    std::optional<diagnostics::Message>* planning_error = nullptr);
std::expected<RulePackageRef, std::string> capability_package(std::string_view package);
std::expected<RulePackagePlan, std::string> plan_rule_package(
    const std::filesystem::path& cwd, const RulePackageRef& package, std::string_view sdk_header,
    const RuleToolchain& toolchain, std::vector<std::string>* failed_paths = nullptr,
    RuleCompilerFingerprints* compiler_fingerprints = nullptr,
    std::optional<UnknownManifestField>* diagnostic = nullptr,
    std::optional<ManifestParseEvidence>* syntax = nullptr, std::string_view requesting_rule = {});
// Reobserve the reachable producers of a rule's generated planning inputs.
// Include paths observed before an incomplete plan.
std::expected<RuleInputPlan, std::string> plan_rule_inputs(
    const std::filesystem::path& cwd, const RuleDemand& demand, std::span<const RuleExpansion> expansions,
    std::string_view native_triple, std::vector<std::string>* paths = nullptr,
    std::optional<UnknownManifestField>* diagnostic = nullptr,
    std::optional<diagnostics::Message>* planning_error = nullptr);
// Capture the witness and its artifact producers, or demand the first missing rule expansion.
// Include paths observed before an incomplete plan.
std::expected<std::variant<RuleWitnessPlan, RuleDemand>, std::string> plan_rule_witness(
    const std::filesystem::path& cwd, const RuleExpansion& expansion, std::span<const RuleExpansion> expansions,
    std::string_view native_triple, std::vector<std::string>* paths = nullptr,
    std::optional<UnknownManifestField>* diagnostic = nullptr,
    std::optional<diagnostics::Message>* planning_error = nullptr);

}  // namespace ycxx::build

namespace ycxx::build {
namespace {

namespace fs = std::filesystem;

constexpr char standard_manifest[] = {
#embed "../../resources/rules/standard/build.ycxx"
    , 0};
constexpr char standard_source[] = {
#embed "../../resources/rules/standard/rules.cc"
    , 0};
const RulePackageRef standard_package{RulePackageRef::Kind::standard, "standard/rules"};
constexpr std::string_view builtin_cpp = "builtin:cpp";

constexpr char capabilities_manifest[] = {
#embed "../../resources/rules/capabilities/build.ycxx"
    , 0};
constexpr char capabilities_source[] = {
#embed "../../resources/rules/capabilities/rules.cc"
    , 0};
const RulePackageRef capabilities_package{RulePackageRef::Kind::capabilities, "builtin:capabilities"};

struct EmbeddedInput {
  std::string_view path;
  std::string_view contents;
};

constexpr EmbeddedInput standard_inputs[] = {
    {"rules.cc", {standard_source, sizeof(standard_source) - 1}},
};
constexpr EmbeddedInput capabilities_inputs[] = {
    {"rules.cc", {capabilities_source, sizeof(capabilities_source) - 1}},
};

std::string path_text(const fs::path& path) {
  return path.generic_string<char>();
}

struct ExpansionFailure {
  SourceRange invocation;
  // The caller owns the expansion until the planning exception has been handled.
  std::string_view package;
  std::string_view generated;
  std::string cause;
  std::string help;
  std::optional<ManifestNote> evidence;
  std::optional<ManifestNote> related;
  std::optional<ManifestNote> authored;
};

struct MissingTarget {
  std::string text;
  std::string help;
  std::optional<SourceRange> reference;
  std::optional<ManifestNote> suggestion;
};

struct LibraryDependency {
  std::string from;
  std::string to;
  SourceLocation location;
  std::optional<SourceRange> written;
};

struct LibraryDependencyCycle {
  std::vector<LibraryDependency> edges;
  std::optional<std::string> host;
};

struct InvalidSourcePath {
  SourceLocation location;
  std::optional<SourceRange> written;
  std::string cause;
  std::string help;
};

struct InvalidRuleFieldName {
  SourceLocation location;
  std::optional<SourceRange> written;
  std::string spelling;
};

struct InvalidCheckConfiguration {
  SourceLocation location;
  std::optional<SourceRange> written;
  std::string_view code;
  std::string cause;
  std::string help;
  std::optional<diagnostics::DiagnosticNote> catalog_note;
};

struct PlanningError {
  std::string message;
  std::optional<UnknownManifestField> field{};
  std::optional<ExpansionFailure> expansion{};
  std::optional<MissingTarget> missing_target{};
  std::optional<LibraryDependencyCycle> library_cycle{};
  std::optional<InvalidSourcePath> source_path{};
  std::optional<InvalidCheckConfiguration> check_configuration{};
  std::optional<InvalidRuleFieldName> rule_field_encoding{};
  std::optional<diagnostics::Message> diagnostic{};
  std::optional<SourceRange> diagnostic_range{};
};

struct WatchObservations {
  std::optional<Fp128> manifest;
  std::set<std::string> paths;
  // Keep observations made before a failed plan, when there is no ProjectPlan to fingerprint.
  std::vector<Fp128> values;
};

struct ExecutableObservation {
  std::string canonical;
  Fp128 contents;
};

struct HelperToolIdentity {
  std::string_view name;
  std::string_view spelling;
  std::string_view canonical;
  Fp128 contents;
};

std::string tool_digest(Fp128 fp) { return std::format("{:016x}{:016x}", fp.lo, fp.hi); }

[[noreturn]] void fail(SourceLocation at, std::string why) {
  throw PlanningError{std::format("build.ycxx:{}:{}: {}", at.line, at.column, why)};
}

[[noreturn]] void invalid_catalog(std::string_view path, std::string_view contents, const sema::query::CatalogError& error);
diagnostics::DiagnosticNote unavailable_catalog_note(std::string_view path, std::string_view contents,
                                                      const sema::query::UnavailableCheck& unavailable);

[[noreturn]] void reject_check_configuration(const Value& value, std::optional<SourceRange> written,
                                             std::string_view code, std::string cause, std::string help,
                                             std::optional<diagnostics::DiagnosticNote> catalog_note = std::nullopt) {
  const auto at = written ? written->location : value.location;
  auto message = std::format("build.ycxx:{}:{}: {}", at.line, at.column, cause);
  throw PlanningError{.message = std::move(message),
                      .check_configuration = InvalidCheckConfiguration{at, written, code, std::move(cause),
                                                                       std::move(help), std::move(catalog_note)}};
}

[[noreturn]] void reject_expansion(const TargetDecl& original, const RuleExpansion& expansion,
                                   std::string cause, std::string help,
                                   std::optional<ManifestNote> evidence = std::nullopt,
                                   std::optional<ManifestNote> related = std::nullopt,
                                   std::optional<ManifestNote> authored = std::nullopt) {
  const auto at = original.location;
  auto message = std::format("build.ycxx:{}:{}: {}", at.line, at.column, cause);
  throw PlanningError{std::move(message), {}, ExpansionFailure{original.header, expansion.demand.package.target,
      expansion.definition, std::move(cause), std::move(help), std::move(evidence), std::move(related),
      std::move(authored)}};
}

template <class T>
const T& as(const Value& value, std::string_view what) {
  if (const auto* data = std::get_if<T>(&value.data)) return *data;
  fail(value.location, std::format("expected {}", what));
}

const Value* field(const Record& fields, std::string_view name) {
  for (const auto& [key, val] : fields)
    if (key == name) return &val;
  return nullptr;
}

const Value* field(const TargetDecl& decl, std::string_view name) {
  return field(decl.fields, name);
}

const Value& require_field(const TargetDecl& decl, std::string_view name) {
  if (const auto* val = field(decl, name)) return *val;
  fail(decl.location, std::format("target '{}' requires '{}'", decl.name, name));
}

bool one_name_edit(std::string_view a, std::string_view b) {
  if (a.size() > b.size()) std::swap(a, b);
  if (b.size() - a.size() > 1) return false;
  const auto first_difference = std::ranges::mismatch(a, b).in1;
  const auto prefix = static_cast<std::size_t>(first_difference - a.begin());
  a.remove_prefix(prefix);
  b.remove_prefix(prefix);
  if (a.size() != b.size()) return a == b.substr(1);
  if (a.empty()) return false;
  if (a.substr(1) == b.substr(1)) return true;
  return a.size() >= 2 && a[0] == b[1] && a[1] == b[0] && a.substr(2) == b.substr(2);
}

struct GeneratedFields {
  const TargetDecl& invocation;
  const RuleExpansion& expansion;
  std::map<std::string, SourceRange> ranges;
};

void check_fields(const TargetDecl& decl, std::initializer_list<std::string_view> allowed,
                  const GeneratedFields* generated) {
  for (const auto& [key, val] : decl.fields) {
    if (std::ranges::contains(allowed, key)) continue;
    auto text = std::format("unknown field '{}' for {}", key, decl.kind);
    if (!val.field_name && !generated) {
      const auto at = val.location;
      throw PlanningError{std::format("build.ycxx:{}:{}: {}", at.line, at.column, text),
                          UnknownManifestField{at, std::nullopt, std::move(text), {}}};
    }
    std::string_view suggestion;
    for (const auto candidate : allowed) {
      if (field(decl, candidate) || !one_name_edit(key, candidate)) continue;
      if (!suggestion.empty()) {
        suggestion = {};
        break;
      }
      suggestion = candidate;
    }
    if (!val.field_name) {
      const auto spelling = diagnostics::display_diagnostic_text(key);
      auto help = suggestion.empty() ? "remove the unknown field from the definition emitted by the rule"
          : std::format("change the rule to emit '{}' instead of '{}'", suggestion, spelling);
      std::optional<ManifestNote> evidence;
      if (const auto written = generated->ranges.find(key); written != generated->ranges.end())
        evidence = ManifestNote{written->second, "the rule emitted the unknown field here"};
      reject_expansion(generated->invocation, generated->expansion, std::move(text), std::move(help), std::move(evidence));
    }
    const auto at = val.field_name->location;
    auto help = suggestion.empty() ? std::string{} : std::format("did you mean '{}'?", suggestion);
    throw PlanningError{std::format("build.ycxx:{}:{}: {}", at.line, at.column, text),
                        UnknownManifestField{at, val.field_name, std::move(text), std::move(help)}};
  }
}

bool basename(std::string_view name) {
  return !name.empty() && name != "." && name != ".." && !name.contains('/') && !name.contains('\0');
}

void add_input_path(std::set<std::string>& paths, const std::string& path, SourceLocation at) {
  if (paths.contains(path)) fail(at, "duplicate staged input path");
  for (auto parent = fs::path(path).parent_path(); !parent.empty(); parent = parent.parent_path())
    if (paths.contains(path_text(parent))) fail(at, "overlapping staged input paths");
  const auto directory = path + '/';
  const auto child = paths.lower_bound(directory);
  if (child != paths.end() && child->starts_with(directory)) fail(at, "overlapping staged input paths");
  paths.insert(path);
}

enum class WorkspacePathProblem { empty, null_byte, absolute, parent, no_filename, reserved };

std::expected<fs::path, WorkspacePathProblem> check_relative_path(std::string_view text, bool allow_root) {
  using enum WorkspacePathProblem;
  const fs::path path(text);
  if (text.empty()) return std::unexpected(empty);
  if (text.contains('\0')) return std::unexpected(null_byte);
  if (!path.is_relative()) return std::unexpected(absolute);
  if (std::ranges::any_of(path, [](const auto& part) { return part == ".."; })) return std::unexpected(parent);
  auto normal = path.lexically_normal();
  if (!allow_root && (normal == "." || normal.filename().empty())) return std::unexpected(no_filename);
  if (*normal.begin() == ".ycxx") return std::unexpected(reserved);
  return normal;
}

fs::path relative_path(std::string_view text, SourceLocation at, bool allow_root = false) {
  auto path = check_relative_path(text, allow_root);
  if (path) return std::move(*path);
  if (path.error() != WorkspacePathProblem::no_filename && path.error() != WorkspacePathProblem::reserved)
    fail(at, std::format("expected a workspace-relative path, got '{}'", text));
  fail(at, std::format("invalid workspace path '{}'", text));
}

std::string source_path_cause(std::string_view path, WorkspacePathProblem problem, std::string_view language) {
  using enum WorkspacePathProblem;
  switch (problem) {
    case empty: return std::format("a {} source path is empty", language);
    case null_byte: return std::format("a {} source path contains a null byte", language);
    case absolute: return std::format("{} source path '{}' is absolute", language, path);
    case parent: return std::format("{} source path '{}' contains a '..' component", language, path);
    case no_filename: return std::format("{} source path '{}' does not name a file", language, path);
    case reserved: return std::format("{} source path '{}' uses '.ycxx', which is reserved for build state", language, path);
  }
  std::unreachable();
}

std::string_view source_path_help(WorkspacePathProblem problem, std::string_view language) {
  using enum WorkspacePathProblem;
  switch (problem) {
    case absolute:
      return "write the path from the workspace root. If the file is outside the workspace, move it inside first";
    case parent:
      return "write the path from the workspace root without '..' components. "
             "If the file is outside the workspace, move it inside first";
    case reserved: return "move the source out of '.ycxx' or use artifact(...) for a declared generator output";
    case empty:
    case null_byte:
    case no_filename:
      return language == "C" ? "write a path from the workspace root that names a C source file"
                             : "write a path from the workspace root that names a C++ source file";
  }
  std::unreachable();
}

RulePackageRef workspace_package(std::string_view text, SourceLocation at) {
  return {RulePackageRef::Kind::workspace, path_text(relative_path(text, at))};
}

RulePackageRef resolve_capability_package(std::string_view text, SourceLocation at) {
  if (text == builtin_cpp) return standard_package;
  if (text.starts_with("builtin:")) fail(at, std::format("unknown built-in probe package '{}'", text));
  return workspace_package(text, at);
}

template<class ReadBlock>
void read_file_blocks(const fs::path& path, SourceLocation at, ReadBlock read_block) {
  std::ifstream in(path, std::ios::binary);
  if (!in) fail(at, std::format("cannot open '{}'", path_text(path)));
  std::array<char, 16384> buffer;
  while (in.read(buffer.data(), buffer.size()) || in.gcount() != 0)
    read_block(std::string_view{buffer.data(), static_cast<std::size_t>(in.gcount())});
  if (!in.eof() || in.bad()) fail(at, std::format("cannot read '{}'", path_text(path)));
}

std::string read_file(const fs::path& path, SourceLocation at) {
  std::string contents;
  read_file_blocks(path, at, [&](std::string_view block) { contents.append(block); });
  return contents;
}

bool executable(fs::perms permissions) {
  return (permissions & (fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec)) != fs::perms::none;
}

fs::file_status regular_file(const fs::path& path, SourceLocation at) {
  std::error_code ec;
  const auto status = fs::status(path, ec);
  if (ec || !fs::is_regular_file(status)) fail(at, std::format("'{}' is not a readable file", path_text(path)));
  return status;
}

std::expected<std::vector<DirectoryEntry>, std::string> list_directory(const fs::path& root, std::string_view relative) {
  const auto path = root / relative;
  std::error_code ec;
  std::vector<DirectoryEntry> entries;
  for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
    const auto name = path_text(it->path().filename());
    if (relative == "." && name == ".ycxx") continue;
    const auto status = it->symlink_status(ec);
    if (ec == std::errc::no_such_file_or_directory) {
      ec.clear();
      continue;
    }
    if (ec) break;
    EntryKind kind = EntryKind::other;
    if (fs::is_directory(status)) kind = EntryKind::directory;
    if (fs::is_regular_file(status)) kind = EntryKind::regular;
    entries.push_back({name, kind});
  }
  if (ec == std::errc::no_such_file_or_directory) return std::vector<DirectoryEntry>{};
  if (ec) return std::unexpected(std::format("cannot list '{}': {}", path_text(path), ec.message()));
  return entries;
}

struct IncludeOrigin {
  std::string text;
  SourceLocation location;
  bool generated;
};

struct TargetLinkInput {
  LinkInputPlan artifact;
  std::string origin;
  SourceLocation location;
};

struct CxxTargetPlan {
  const TargetDecl* declaration;
  std::size_t order;
  std::vector<std::string> paths;
  std::vector<IncludeOrigin> origins;
  std::vector<const CxxTargetPlan*> dependencies;
  std::vector<TargetLinkInput> link_inputs;
  bool role_bound_includes = false;
  // Proposals for the target's own sources, and those its dependents' sources inherit.
  proposals::Set proposals = {};
  proposals::Set public_proposals = {};
  // The compatibility mode of its sources: declared in `compat`, else its libraries' (DECISIONS
  // §1.8). Modes change the ABI, so a target and its libraries use one mode.
  ast::Compatibility compatibility = ast::Compatibility::spec;
  bool compatibility_declared = false;
  std::string compatibility_from = {};  // the library it was inherited from, or empty
  sema::query::CheckLevel policies = sema::query::CheckLevel::off;
  std::vector<ProjectPlan::ModuleFile> module_files = {};
};

struct CxxTraversal {
  std::vector<SourcePlan>& sources;
  bool generated;
  HostExecutablePlan* host = nullptr;
  std::map<std::string, std::size_t, std::less<>> active = {};
  std::vector<LibraryDependency> dependencies = {};
  std::map<std::string, CxxTargetPlan> finished = {};
  std::size_t next_order = 0;
};

std::string library_dependency_text(const LibraryDependency& edge) {
  if (edge.written) return std::format("'{}' depends on '{}'", edge.from, edge.to);
  return std::format("the rule output for '{}' depends on '{}'", edge.from, edge.to);
}

[[noreturn]] void reject_library_cycle(const CxxTraversal& traversal, std::size_t first) {
  const auto edges = std::span(traversal.dependencies).subspan(first);
  const auto& closing = edges.back();
  auto fallback = std::format("build.ycxx:{}:{}: {}, closing a C++ library dependency cycle",
                              closing.location.line, closing.location.column, library_dependency_text(closing));
  LibraryDependencyCycle cycle{{edges.begin(), edges.end()},
                               traversal.host ? std::optional{traversal.host->name} : std::nullopt};
  throw PlanningError{.message = std::move(fallback), .library_cycle = std::move(cycle)};
}

struct ArtifactOperand {
  const ArtifactRef& ref;
  SourceLocation location;
  std::optional<std::string_view> binding = std::nullopt;
};

ArtifactOperand artifact_operand(const Value& value, std::string_view binding_field, bool for_host) {
  if (const auto* choices = binding_field.empty() ? nullptr : std::get_if<Record>(&value.data)) {
    const auto* host = field(*choices, "host");
    const auto* target = field(*choices, "target");
    if (choices->size() != 2 || !host || !target)
      fail(value.location, std::format("{} binding requires exactly 'host' and 'target' fields", binding_field));
    const auto* host_ref = std::get_if<ArtifactRef>(&host->data);
    const auto* target_ref = std::get_if<ArtifactRef>(&target->data);
    if (!host_ref) fail(host->location, std::format("expected an artifact reference for 'host' in {}", binding_field));
    if (!target_ref)
      fail(target->location, std::format("expected an artifact reference for 'target' in {}", binding_field));
    return for_host ? ArtifactOperand{*host_ref, host->location, "host"}
                    : ArtifactOperand{*target_ref, target->location, "target"};
  }
  return {as<ArtifactRef>(value, "an artifact reference"), value.location};
}

std::string artifact_origin(const ArtifactRef& ref, std::optional<std::string_view> binding = std::nullopt) {
  if (binding) return std::format("{} = artifact({:?}, {:?})", *binding, ref.target, ref.output);
  return std::format("artifact({:?}, {:?})", ref.target, ref.output);
}

std::string glob_origin(const Glob& glob) {
  std::string text = std::format("glob({:?}", glob.pattern);
  if (!glob.exclusions.empty()) {
    text += ", exclude = [";
    for (std::size_t i = 0; i < glob.exclusions.size(); ++i) {
      if (i != 0) text += ", ";
      text += std::format("{:?}", glob.exclusions[i]);
    }
    text += ']';
  }
  text += ')';
  return text;
}

// Normalize arguments with the manifest grammar so a rule can pass structured fields through.
void quote(std::string& out, std::string_view text) {
  out += '"';
  for (const char c : text) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out += c; break;
    }
  }
  out += '"';
}

void append_value(std::string& out, const Value& value);

void append_record(std::string& out, const Record& fields,
                   std::initializer_list<std::string_view> omitted = {}) {
  out += '{';
  for (const auto& [key, value] : fields) {
    if (std::ranges::contains(omitted, key)) continue;
    out += ' ';
    quote(out, key);
    out += " = ";
    append_value(out, value);
  }
  out += " }";
}

void append_value(std::string& out, const Value& value) {
  std::visit([&]<class T>(const T& data) {
    if constexpr (std::same_as<T, std::string>) {
      quote(out, data);
    } else if constexpr (std::same_as<T, List>) {
      out += '[';
      for (std::size_t i = 0; i < data.size(); ++i) {
        if (i != 0) out += ", ";
        append_value(out, data[i]);
      }
      out += ']';
    } else if constexpr (std::same_as<T, Record>) {
      append_record(out, data);
    } else if constexpr (std::same_as<T, Glob>) {
      out += "glob(";
      quote(out, data.pattern);
      if (!data.exclusions.empty()) {
        out += ", exclude = [";
        for (std::size_t i = 0; i < data.exclusions.size(); ++i) {
          if (i != 0) out += ", ";
          quote(out, data.exclusions[i]);
        }
        out += ']';
      }
      out += ')';
    } else if constexpr (std::same_as<T, ArtifactRef>) {
      out += "artifact(";
      quote(out, data.target);
      out += ", ";
      quote(out, data.output);
      out += ')';
    } else if constexpr (std::same_as<T, CxxTool>) {
      out += "cxx(";
      if (data.compiler) quote(out, *data.compiler);
      out += ')';
    } else if constexpr (std::same_as<T, TargetTriple>) {
      out += "target_triple()";
    } else if constexpr (std::same_as<T, HostTriple>) {
      out += "host_triple()";
    } else if constexpr (std::same_as<T, ProbeRef>) {
      fail(value.location, "probe() requires a named rule capability binding");
    } else if constexpr (std::same_as<T, ValueRef>) {
      fail(value.location, "value() requires a named rule capability or fact binding");
    } else {
      if constexpr (std::same_as<T, InputArg>) out += "input(";
      else out += "output(";
      quote(out, data.name);
      out += ')';
    }
  }, value.data);
}

bool has_capability_bindings(const Value& value) {
  const auto* record = std::get_if<Record>(&value.data);
  return record && std::ranges::any_of(*record, [](const auto& binding) {
    return std::holds_alternative<ProbeRef>(binding.second.data) ||
           std::holds_alternative<ValueRef>(binding.second.data);
  });
}

void check_rule_field_names(const Value& value);

void check_rule_field_names(const Record& fields) {
  for (const auto& [name, field] : fields) {
    if (!lex::unicode::valid_utf8(name)) {
      const auto at = field.field_name ? field.field_name->location : field.location;
      auto message = std::format("build.ycxx:{}:{}: rule field name contains invalid UTF-8", at.line, at.column);
      throw PlanningError{.message = std::move(message),
                          .rule_field_encoding = InvalidRuleFieldName{at, field.field_name, name}};
    }
    check_rule_field_names(field);
  }
}

void check_rule_field_names(const Value& value) {
  if (const auto* fields = std::get_if<Record>(&value.data)) check_rule_field_names(*fields);
  else if (const auto* entries = std::get_if<List>(&value.data))
    for (const auto& entry : *entries) check_rule_field_names(entry);
}

std::vector<RulePlanInput> rule_plan_inputs(const TargetDecl& decl, std::span<const std::string> reads) {
  std::vector<RulePlanInput> result;
  if (const auto* value = field(decl, "plan_inputs")) {
    for (const auto& [name, entry] : as<Record>(*value, "a record of named planning inputs")) {
      if (!basename(name)) fail(entry.location, "expected a planning input name with a single path component");
      if (std::ranges::contains(reads, name))
        fail(entry.location, std::format("planning input '{}' conflicts with a rule read path", name));
      const auto& ref = as<ArtifactRef>(entry, "artifact(target, output) for a planning input");
      result.push_back({name, ref.target, ref.output});
    }
  }
  std::ranges::sort(result, {}, &RulePlanInput::name);
  return result;
}

RuleDemand rule_demand(const TargetDecl& decl, std::string_view rule, const RulePackageRef& package) {
  // Rule field names cross the worker's UTF-8 JSON protocol; keep their authored ranges at validation.
  check_rule_field_names(decl.fields);
  RuleDemand demand{decl.name, std::string(rule), package, {}, {}, {}};
  const bool capability_header = package.kind == RulePackageRef::Kind::capabilities && rule == "header";
  if (capability_header) {
    for (const auto name : {"namespace", "filename"})
      if (const auto* value = field(decl, name); value && !std::holds_alternative<std::string>(value->data))
        fail(value->location, std::format("expected a string for capability header field '{}'", name));
    (void)require_field(decl, "capabilities");
  }
  for (const auto& [name, value] : decl.fields) {
    if (name == "plan_inputs") continue;
    if (name == "reads") {
      std::set<std::string> paths;
      for (const auto& entry : as<List>(value, "a list of rule read paths")) {
        const auto path = relative_path(as<std::string>(entry, "a rule read path"), entry.location);
        const auto spelling = path_text(path);
        if (!paths.insert(spelling).second) fail(entry.location, "duplicate rule read path");
        demand.reads.push_back(spelling);
      }
    } else if (name == "capabilities" && (capability_header || has_capability_bindings(value))) {
      const auto& bindings = as<Record>(value, "a record of named capability bindings");
      if (bindings.empty()) fail(value.location, "rule capabilities record is empty");
      for (const auto& [binding, entry] : bindings) {
        if (binding.empty()) fail(entry.location, "rule capability name is empty");
        if (const auto* ref = std::get_if<ValueRef>(&entry.data)) {
          demand.capabilities.push_back({binding, {}, {}, RuleValueReference{ref->target, ref->field}});
          continue;
        }
        const auto& ref = as<ProbeRef>(entry, "probe(package, id) or value(target, export) for a rule capability binding");
        auto provider = resolve_capability_package(ref.package, entry.location);
        auto spelling = ref.package == builtin_cpp ? ref.package : std::move(provider.target);
        demand.capabilities.push_back({binding, std::move(spelling), ref.probe});
      }
    } else if (name == "facts") {
      const auto& bindings = as<Record>(value, "a record of named fact bindings");
      if (bindings.empty()) fail(value.location, "rule facts record is empty");
      for (const auto& [binding, entry] : bindings) {
        if (binding.empty()) fail(entry.location, "rule fact name is empty");
        const auto& ref = as<ValueRef>(entry, "value(target, export) for a rule fact binding");
        demand.facts.push_back({binding, {ref.target, ref.field}});
      }
    } else if (const auto* text = std::get_if<std::string>(&value.data)) {
      if (name.empty()) fail(value.location, "rule attribute name is empty");
      demand.attributes.push_back({name, *text});
    }
  }
  demand.plan_inputs = rule_plan_inputs(decl, demand.reads);
  std::ranges::sort(demand.capabilities, {}, &RuleCapabilityBinding::name);
  std::ranges::sort(demand.facts, {}, &RuleFactReference::name);
  if (demand.capabilities.empty()) append_record(demand.definition, decl.fields, {"reads", "facts", "plan_inputs"});
  else append_record(demand.definition, decl.fields, {"reads", "capabilities", "facts", "plan_inputs"});
  return demand;
}

enum class Primitive { unknown, executable, library, generator, observer, host_action, host_executable };
constexpr std::string_view host_executable_output = "executable";

struct GeneratedSourceList {
  // An authored source list already carries its own locations.
  const RuleExpansion* expansion = nullptr;
  std::vector<std::optional<SourceRange>> entries;
};

struct LoweredTarget {
  TargetDecl declaration;
  Primitive kind;
  GeneratedSourceList generated_sources{};
  GeneratedFields generated_fields;
};

struct ResolvedTarget {
  const TargetDecl& declaration;
  Primitive kind;
};

Primitive emitted_kind(std::string_view kind) {
  if (kind == "native.executable") return Primitive::executable;
  if (kind == "native.host_executable") return Primitive::host_executable;
  if (kind == "native.library") return Primitive::library;
  if (kind == "action.generate") return Primitive::generator;
  if (kind == "action.observe") return Primitive::observer;
  return Primitive::unknown;
}

void require_value_export(const TargetDecl& decl, Primitive kind, std::string_view requested, SourceLocation at) {
  if (kind != Primitive::observer)
    fail(at, std::format("target '{}' must emit action.observe for value export '{}'", decl.name, requested));
  const auto& name = require_field(decl, "export");
  const auto& actual = as<std::string>(name, "a value export name");
  if (requested.empty() || actual != requested)
    fail(at, std::format("target '{}' exports '{}', requested '{}'", decl.name, actual, requested));
}

std::optional<std::string_view> observation_schema(const TargetDecl& decl) {
  const auto* value = field(decl, "schema");
  if (!value) return std::nullopt;
  const auto& schema = as<std::string>(*value, "an observation schema name");
  if (schema.empty() || schema.contains('\0')) fail(value->location, "invalid observation schema name");
  return schema;
}

void set_location(Value& value, SourceLocation at) {
  value.location = at;
  value.field_name.reset();
  value.written_value.reset();
  if (auto* list = std::get_if<List>(&value.data)) {
    for (auto& entry : *list) set_location(entry, at);
  } else if (auto* record = std::get_if<Record>(&value.data)) {
    for (auto& [key, entry] : *record) set_location(entry, at);
  }
}

std::vector<LoweredTarget> primitives(const TargetDecl& original, const RuleExpansion& expansion) {
  auto parsed = parse_manifest(expansion.definition);
  if (!parsed) {
    auto& error = parsed.error();
    reject_expansion(original, expansion, std::format("invalid expansion for '{}': {}", original.name, error.message),
                     error.help.empty() ? "correct the definition emitted by the rule" : std::move(error.help),
                     ManifestNote{error.range, "the generated definition fails to parse here"}, std::move(error.note));
  }
  if (!parsed->plugins.empty())
    reject_expansion(original, expansion, "rule expansions cannot import plugins",
                     "declare the plugin import in the workspace manifest",
                     ManifestNote{parsed->plugins.front().header, "this import appears in the generated definition"});
  const auto entry = std::ranges::find(parsed->targets, original.name, &TargetDecl::name);
  if (entry == parsed->targets.end()) {
    std::optional<ManifestNote> evidence;
    if (!parsed->targets.empty()) {
      const auto& first = parsed->targets.front();
      evidence = ManifestNote{first.header, "first declaration in the generated definition"};
    }
    reject_expansion(original, expansion, std::format("rule must emit a declaration named '{}'", original.name),
                     "have the rule use the requested target name for its public declaration", std::move(evidence));
  }
  if (parsed->targets.size() > 1 && emitted_kind(entry->kind) != Primitive::generator)
    reject_expansion(original, expansion, "only an action.generate expansion can have private declarations",
                     "emit private declarations only from a public action.generate declaration",
                     ManifestNote{entry->header, "the generated public declaration is here"});
  std::ranges::iter_swap(parsed->targets.begin(), entry);

  std::vector<LoweredTarget> lowered;
  lowered.reserve(parsed->targets.size());
  for (auto& decl : parsed->targets) {
    const auto kind = emitted_kind(decl.kind);
    if (kind == Primitive::unknown)
      reject_expansion(original, expansion, std::format("rule emitted unsupported primitive '{}'", decl.kind),
                       "emit action.generate, action.observe, native.executable, native.host_executable, or native.library",
                       ManifestNote{decl.header, "the unsupported generated declaration is here"});
    decl.location = original.location;
    const bool is_public = lowered.empty();
    if (is_public) {
      decl.kind = original.kind;
    } else {
      if (kind != Primitive::generator || !basename(decl.name))
        reject_expansion(original, expansion, "private rule declarations must be action.generate with local names",
                         "emit a private action.generate declaration whose name is a single path component",
                         ManifestNote{decl.header, "the invalid private declaration is here"});
      decl.name = original.name + '/' + decl.name;
    }
    GeneratedSourceList generated_sources;
    GeneratedFields generated_fields{original, expansion, {}};
    for (auto& [key, value] : decl.fields) {
      if (const auto* authored = is_public ? field(original, key) : nullptr) {
        std::string declared, emitted;
        append_value(declared, *authored);
        append_value(emitted, value);
        if (declared == emitted) {
          value = *authored;
          continue;
        }
      }
      if (is_public && key == "sources") {
        if (const auto* entries = std::get_if<List>(&value.data)) {
          generated_sources.expansion = &expansion;
          auto& written = generated_sources.entries;
          written.reserve(entries->size());
          for (const auto& entry : *entries) written.push_back(entry.written_string());
        }
      }
      if (value.field_name) generated_fields.ranges.emplace(key, *value.field_name);
      set_location(value, original.location);
    }
    lowered.push_back({std::move(decl), kind, std::move(generated_sources), std::move(generated_fields)});
  }
  return lowered;
}

class Planner {
 public:
  Planner(const fs::path& cwd, const Manifest& manifest, WatchObservations* watch, PlanInspection* inspection,
          std::span<const RuleExpansion> expansions = {}, std::string_view native_triple = {})
      : cwd_(cwd), watch_(watch), inspection_(inspection), expansions_(expansions), native_triple_(native_triple) {
    for (const auto& decl : manifest.targets) declarations_.emplace(decl.name, &decl);
    for (const auto& imported : manifest.plugins)
      prefixes_.emplace(imported.alias, imported.package == capabilities_package.target
          ? capabilities_package : workspace_package(imported.package, imported.location));
    prefixes_.try_emplace("cpp", standard_package);
  }

  ProjectPlan run(std::string_view target) {
    const auto [root, kind] = find(target, {});
    if (inspection_ && kind == Primitive::generator) {
      resolve_generator(root);
      return std::move(plan_);
    }
    if (inspection_ && kind == Primitive::host_executable) {
      resolve_host_executable(root);
      return std::move(plan_);
    }
    if (kind != Primitive::executable && !(inspection_ && kind == Primitive::library))
      reject_root_kind(*declarations_.find(target)->second, kind);
    CxxTraversal traversal{plan_.sources, true};
    const auto& native = cxx_target(root, kind, traversal);
    if (kind == Primitive::executable && plan_.sources.empty()) fail(root.location, "build has no C++ source files");
    append_link_inputs(native, traversal);
    std::set<std::pair<std::string, std::string>> seen_modules;
    for (const auto& [name, target_plan] : traversal.finished)
      for (const auto& module : target_plan.module_files)
        if (seen_modules.emplace(module.name, module.path).second) plan_.module_files.push_back(module);
    plan_.policies = native.policies;
    return std::move(plan_);
  }

  RulePackagePlan package(std::string_view target, std::string_view sdk_header,
                          const fs::path& invoking_directory, const RuleToolchain& toolchain,
                          std::span<const EmbeddedInput> embedded, RuleCompilerFingerprints& compiler_fingerprints) {
    const auto declaration = declarations_.find(target);
    if (declaration == declarations_.end()) fail({}, std::format("unknown target '{}'", target));
    const auto& decl = *declaration->second;
    if (decl.kind != "host_action") fail(decl.location, "rule package target must be a host_action");
    auto plan = generator(decl, sdk_header, embedded);
    if (plan.action.outputs.size() != 1 || plan.action.outputs.front().name != "plugin")
      fail(decl.location, "rule package must declare exactly one output named 'plugin'");
    const auto& tool = require_field(decl, "tool");
    const auto* selector = std::get_if<CxxTool>(&tool.data);
    const auto* native_args = field(decl, "native_args");
    const auto* probe_flags = field(decl, "probe_flags");
    const auto* probe_inputs = field(decl, "probe_inputs");
    if (!selector) {
      if (native_args) fail(native_args->location, "native_args requires a cxx() tool");
      if (probe_flags) fail(probe_flags->location, "probe_flags requires a cxx() tool");
      if (probe_inputs) fail(probe_inputs->location, "probe_inputs requires a cxx() tool");
      std::vector<RulePackageAction> candidates;
      candidates.push_back({std::move(plan.action), std::move(plan.tool_fingerprint)});
      return {std::move(candidates), std::move(plan.inputs), {}, {}, {}};
    }

    std::vector<std::string> flags;
    if (probe_flags)
      for (const auto& value : as<List>(*probe_flags, "a list of compiler probe flags")) {
        const auto& flag = as<std::string>(value, "a compiler probe flag");
        if (flag.contains('\0')) fail(value.location, "invalid compiler probe flag");
        flags.push_back(flag);
      }
    std::vector<std::string> resources;
    if (probe_inputs)
      for (const auto& value : as<List>(*probe_inputs, "a list of toolchain input paths")) {
        const auto& text = as<std::string>(value, "a toolchain input path");
        if (text.empty() || text.contains('\0')) fail(value.location, "invalid toolchain input path");
        auto path = fs::path(text);
        if (path.is_relative()) path = cwd_ / relative_path(text, value.location);
        observe(path);
        resources.push_back(path_text(path));
      }

    using enum ActionArg::Kind;
    std::vector<ActionArg> prefix{{literal, "cxx"}, {literal, "--no-daemon"}, {literal, "-nostdlib"}};
    if (native_args) {
      for (const auto& value : as<List>(*native_args, "a list of native compiler arguments"))
        prefix.push_back({literal, as<std::string>(value, "a native compiler argument")});
    }
    const auto compilers = discover_rule_compilers(invoking_directory, toolchain.path,
                                                  toolchain.executable, selector->compiler);
    if (!compilers) fail(tool.location, compilers.error());
    if (watch_) watch_->paths.insert(compilers->observed_paths.begin(), compilers->observed_paths.end());
    if (toolchain.path && std::ranges::none_of(plan.action.environment, [](const auto& variable) {
          return variable.first == "PATH";
        })) plan.action.environment.emplace_back("PATH", compilers->search_path);

    std::vector<RulePackageAction> candidates;
    for (const auto& compiler : compilers->tools) {
      auto action = plan.action;
      action.tool = compiler.executable;
      std::string fingerprint;
      if (compiler.native) {
        action.args.insert_range(action.args.begin(), prefix);
        fingerprint = std::format("ycxx:{:016x}", toolchain.executable_build);
      } else {
        try {
          fingerprint = fingerprint_tool(action.tool, tool.location, &compiler_fingerprints);
        } catch (const PlanningError&) {
          // An executable without a readable identity is unavailable for a tracked action.
          continue;
        }
      }
      candidates.push_back({std::move(action), std::move(fingerprint), compiler.native, true});
    }
    return {std::move(candidates), std::move(plan.inputs), {}, std::move(flags), std::move(resources)};
  }

  RuleInputPlan planning_inputs(const RuleDemand& demand) {
    const auto original = declarations_.find(demand.target);
    if (original == declarations_.end()) fail({}, std::format("unknown target '{}'", demand.target));
    const auto& decl = *original->second;
    if (rule_plan_inputs(decl, demand.reads) != demand.plan_inputs)
      fail(decl.location, std::format("planning inputs changed for target '{}'", decl.name));
    resolving_rules_.emplace(decl.name, planning_edges_);
    auto inputs = resolve_rule_inputs(decl, demand.plan_inputs);
    return {std::move(plan_), std::move(inputs)};
  }

  RuleWitnessPlan witness(const RuleExpansion& expansion) {
    const auto& demand = expansion.demand;
    if (!demand.value_export) fail({}, std::format("target '{}' has no requested value export", demand.target));
    const auto original = declarations_.find(demand.target);
    if (original == declarations_.end()) fail({}, std::format("unknown target '{}'", demand.target));
    const auto lowered = primitives(*original->second, expansion);
    const auto& decl = lowered.front().declaration;
    const auto kind = lowered.front().kind;
    require_value_export(decl, kind, *demand.value_export, decl.location);
    const auto schema = observation_schema(decl);
    // A producer may reach this observer through another rule's value bindings.
    resolving_rules_.emplace(decl.name, planning_edges_);
    auto witness = generator(decl, std::nullopt, {}, true, &lowered.front().generated_fields);
    return {std::move(witness), std::move(plan_), schema ? std::optional<std::string>(*schema) : std::nullopt};
  }

 private:
  struct HostGeneratedInput {
    std::string_view owner;
    std::string_view kind;
  };

  struct RestoreHostGeneratedInput {
    const HostGeneratedInput*& current;
    const HostGeneratedInput* previous;
    ~RestoreHostGeneratedInput() { current = previous; }
  };

  std::string display_path(const fs::path& path) const {
    const auto relative = path.lexically_relative(cwd_);
    return relative.empty() || *relative.begin() == ".." ? path_text(path) : path_text(relative);
  }

  void fact(std::string_view kind, const TargetDecl& target, std::string_view name, std::string_view value,
            std::string_view origin, SourceLocation at) {
    inspection_->facts.push_back({std::string(kind), target.name, std::string(name), std::string(value),
                                  std::string(origin), at.line, at.column});
  }

  void dependency(const TargetDecl& consumer, std::string_view producer, std::string_view usage, SourceLocation at,
                  std::optional<std::string_view> output = std::nullopt,
                  std::optional<std::string_view> binding = std::nullopt) {
    const auto own = [](std::string_view name) { return std::string(name); };
    inspection_->dependency_graph->edges.push_back({
        consumer.name, std::string(producer), std::string(usage), output.transform(own), binding.transform(own),
        {.line = at.line, .column = at.column}});
  }

  void artifact_dependency(const TargetDecl& consumer, ArtifactOutputPlan artifact, std::string_view usage,
                           SourceLocation at, std::optional<std::string_view> binding = std::nullopt) {
    if (!inspection_) return;
    const auto& generator = plan_.generators[artifact.producer];
    dependency(consumer, generator.name, usage, at, generator.action.outputs[artifact.output].name, binding);
  }

  [[noreturn]] void host_generated_cycle(SourceLocation at) const {
    fail(at, std::format("host executable generated {} dependency cycle at target '{}'",
                         host_generated_input_->kind, host_generated_input_->owner));
  }

  [[noreturn]] void host_generated_dependency_error(SourceLocation at) const {
    fail(at, std::format("generated {}s for host executables require a producer chain without host executable inputs",
                         host_generated_input_->kind));
  }

  void reject_host_generated_dependency(const TargetDecl& executable, SourceLocation at) const {
    if (!host_generated_input_) return;
    if (executable.name == host_generated_input_->owner) host_generated_cycle(at);
    host_generated_dependency_error(at);
  }

  void observe(const fs::path& path) const {
    if (!watch_) return;
    auto normalized = path.lexically_normal();
    if (normalized != normalized.root_path() && normalized.filename().empty())
      normalized = normalized.parent_path();
    watch_->paths.insert(path_text(normalized));
  }

  const ExecutableObservation& observe_tool(std::string_view spelling, SourceLocation at,
                                           RuleCompilerFingerprints* compiler_fingerprints = nullptr) {
    if (const auto known = tools_.find(spelling); known != tools_.end())
      return known->second;
    std::error_code ec;
    const auto tool_path = fs::canonical(spelling, ec);
    if (ec) fail(at, std::format("cannot locate tool '{}': {}", spelling, ec.message()));
    observe(tool_path);
    const auto status = regular_file(tool_path, at);
    if (!executable(status.permissions())) fail(at, std::format("tool '{}' is not executable", spelling));
    auto canonical = path_text(tool_path);
    const auto fp = [&] {
      if (!compiler_fingerprints) return Hasher{}.bytes(read_file(tool_path, at)).finish();
      if (const auto cached = compiler_fingerprints->find(canonical); cached != compiler_fingerprints->end()) {
        if (!std::ifstream(tool_path, std::ios::binary)) fail(at, std::format("cannot open '{}'", canonical));
        return cached->second;
      }
      Hasher contents;
      read_file_blocks(tool_path, at, [&](std::string_view block) { contents.bytes(block); });
      return compiler_fingerprints->emplace(canonical, contents.finish()).first->second;
    }();
    if (watch_) watch_->values.push_back(fp);
    return tools_.emplace(std::string(spelling), ExecutableObservation{std::move(canonical), fp}).first->second;
  }

  std::string fingerprint_tool(std::string_view spelling, SourceLocation at,
                               RuleCompilerFingerprints* compiler_fingerprints = nullptr) {
    observe(spelling);
    return tool_digest(observe_tool(spelling, at, compiler_fingerprints).contents);
  }

  std::vector<HelperToolIdentity> observe_helper_tools(const TargetDecl& decl, const Value& field) {
    const auto& tools = as<Record>(field, "a record of named helper executables");
    // Collect every spelling before accessing the filesystem. Keep `..` for paths whose
    // symlink components affect resolution.
    for (const auto& [name, value] : tools) {
      const auto& path = as<std::string>(value, "an absolute helper executable path");
      if (name.empty() || name.contains('\0')) fail(value.location, "invalid helper executable name");
      if (path.contains('\0') || !fs::path(path).is_absolute())
        fail(value.location, "expected an absolute helper executable path");
      if (watch_) watch_->paths.insert(path);
    }
    std::vector<HelperToolIdentity> result;
    for (const auto& [name, value] : tools) {
      const auto& path = as<std::string>(value, "an absolute helper executable path");
      try {
        const auto& observation = observe_tool(path, value.location);
        if (::access(path.c_str(), X_OK) != 0) fail(value.location, std::format("tool '{}' is not executable", path));
        if (inspection_)
          fact("tool-input", decl, name, path,
               std::format("declared in tool_inputs · canonical {} · fingerprint {}", observation.canonical,
                           tool_digest(observation.contents)), value.location);
        else
          result.push_back({name, path, observation.canonical, observation.contents});
      } catch (const PlanningError& error) {
        if (!inspection_) throw;
        fact("tool-input", decl, name, path, std::format("unavailable · {}", error.message), value.location);
      }
    }
    std::ranges::sort(result, {}, &HelperToolIdentity::name);
    return result;
  }

  std::vector<ArtifactInputPlan> resolve_rule_inputs(const TargetDecl& decl,
                                                    std::span<const RulePlanInput> inputs) {
    std::vector<ArtifactInputPlan> result;
    if (inputs.empty()) return result;
    const auto& bindings = as<Record>(require_field(decl, "plan_inputs"), "a record of named planning inputs");
    constexpr auto host_error = "host executable artifacts are not available in rule planning inputs";
    result.reserve(inputs.size());
    for (const auto& input : inputs) {
      const auto& binding = *field(bindings, input.name);
      const auto& ref = as<ArtifactRef>(binding, "artifact(target, output) for a planning input");
      ++planning_edges_;
      const auto target = find(ref.target, binding.location);
      if (target.kind == Primitive::host_executable) fail(binding.location, host_error);
      const auto requested = generator_artifact(target, ref.output, binding.location);
      --planning_edges_;
      const auto [producer, output] = requested;
      const auto& gen = plan_.generators[producer];
      artifact_dependency(decl, requested, "plan_inputs", binding.location, input.name);
      auto path = display_path(generated_path(cwd_, gen.name, gen.action.outputs[output].filename, native_triple_));
      result.push_back({input.name, std::move(path), producer, output});
    }
    return result;
  }

  Primitive declared_kind(const TargetDecl& declaration) const {
    const auto resolved = primitives_.find(declaration.name);
    if (resolved != primitives_.end()) return resolved->second.kind;
    if (declaration.kind == "generate") return Primitive::generator;
    if (prefixes_.at("cpp").kind == RulePackageRef::Kind::standard) {
      if (declaration.kind == "cpp.library") return Primitive::library;
      if (declaration.kind == "cpp.executable") return Primitive::executable;
      if (declaration.kind == "cpp.host_executable") return Primitive::host_executable;
    }
    return Primitive::unknown;
  }

  [[noreturn]] void reject_root_kind(const TargetDecl& declaration, Primitive kind) const {
    auto rule = std::format("uses rule '{}'", declaration.kind);
    auto help = inspection_ ? "run 'ycxx show --targets' to choose an inspectable target"
                            : "run 'ycxx show --targets' to choose an executable target";
    auto guide = "https://ycxx.org/guides/projects/#build-a-workspace";
    if (kind == Primitive::host_executable) {
      rule = "is a host executable";
      help = "use this host executable as a generator input, or select an application target to build";
      guide = "https://ycxx.org/guides/projects/#generators-and-host-tools";
    } else if (kind == Primitive::library) {
      rule = "is a library";
      help = "build an executable target that lists this library in 'deps'";
    } else if (kind == Primitive::unknown) {
      rule = std::format("uses unrecognized rule '{}'", declaration.kind);
      help = "check the rule name and import its package in 'build.ycxx'";
    }

    const auto at = declaration.location;
    const auto operation = inspection_ ? "inspected" : "built";
    diagnostics::Message message{
        .offset = std::nullopt,
        .text = diagnostics::display_diagnostic_text(
            std::format("target '{}' {} and cannot be {} directly", declaration.name, rule, operation)),
        .where = std::format("build.ycxx:{}:{}", at.line, at.column),
        .code = "build.target_kind",
        .help = help,
        .documentation_url = guide};
    throw PlanningError{.message = std::format("{}: {}", message.where, message.text),
                        .diagnostic = std::move(message),
                        .diagnostic_range = SourceRange{at, at.offset, at.offset + declaration.kind.size()}};
  }

  [[noreturn]] void missing_target(std::string_view name, SourceLocation at, std::optional<SourceRange> reference) {
    const TargetDecl* match = nullptr;
    for (const auto& [candidate, declaration] : declarations_) {
      if (!one_name_edit(name, candidate)) continue;
      const auto kind = declared_kind(*declaration);
      const bool compatible = reference ? kind == Primitive::library
          : kind == Primitive::executable ||
            (inspection_ && (kind == Primitive::generator || kind == Primitive::host_executable || kind == Primitive::library));
      if (!compatible) continue;
      if (match) {
        match = nullptr;
        break;
      }
      match = declaration;
    }
    MissingTarget missing{.text = std::format("unknown target '{}'", name), .help = {},
                          .reference = reference, .suggestion = {}};
    if (match) {
      missing.help = std::format("did you mean '{}'?", match->name);
      missing.suggestion = ManifestNote{match->name_range, "this target is declared here"};
    }
    if (!reference) {
      if (match) missing.help += " ";
      missing.help += "Run 'ycxx show --targets' to list the declared targets";
    } else if (!match) {
      missing.help = "refer to a declared library or add a library declaration for this dependency";
    }
    auto fallback = std::format("build.ycxx:{}:{}: {}", at.line, at.column, missing.text);
    throw PlanningError{std::move(fallback), {}, {}, std::move(missing)};
  }

  ResolvedTarget find(std::string_view name, std::optional<SourceLocation> location,
                      std::optional<std::string_view> value_export = std::nullopt,
                      std::optional<SourceRange> reference = std::nullopt) {
    const auto at = location.value_or(SourceLocation{});
    if (!basename(name)) fail(at, std::format("invalid target name '{}'", name));
    if (const auto active = resolving_rules_.find(name); active != resolving_rules_.end()) {
      if (active->second != planning_edges_)
        fail(at, std::format("planning input dependency cycle at target '{}'", name));
      fail(at, std::format("value dependency cycle at target '{}'", name));
    }
    const auto match = declarations_.find(name);
    if (match == declarations_.end()) {
      if (!location || reference) missing_target(name, at, reference);
      fail(at, std::format("unknown target '{}'", name));
    }
    const auto& decl = *match->second;
    if (const auto resolved = primitives_.find(name); resolved != primitives_.end())
      return {resolved->second.declaration, resolved->second.kind};
    if (emitted_kind(decl.kind) != Primitive::unknown)
      fail(decl.location, std::format("primitive '{}' can only be emitted by a rule", decl.kind));
    if (decl.kind == "host_action") return {decl, Primitive::host_action};

    const auto dot = decl.kind.find('.');
    std::string_view rule = decl.kind;
    const RulePackageRef* package = nullptr;
    if (dot != std::string::npos) {
      const auto alias = rule.substr(0, dot);
      rule = rule.substr(dot + 1);
      if (const auto supplied = prefixes_.find(alias); supplied != prefixes_.end())
        package = &supplied->second;
    } else if (decl.kind == "generate") {
      package = &standard_package;
    }
    if (!package) return {decl, Primitive::unknown};
    if (rule.empty()) fail(decl.location, "missing imported rule name");
    resolving_rules_.emplace(decl.name, planning_edges_);
    auto demand = rule_demand(decl, rule, *package);
    if (value_export) demand.value_export = *value_export;
    if (watch_) {
      if (package->kind == RulePackageRef::Kind::workspace)
        observe(cwd_ / fs::path(package->target).parent_path() / "build.ycxx");
      for (const auto& path : demand.reads) observe(cwd_ / path);
      for (const auto& binding : demand.capabilities)
        if (!binding.value && binding.package != builtin_cpp)
          observe(cwd_ / fs::path(binding.package).parent_path() / "build.ycxx");
    }
    // Rule prerequisites resolve separately from the emitted action's input graph.
    const RestoreHostGeneratedInput prerequisites{host_generated_input_, std::exchange(host_generated_input_, nullptr)};
    const auto find_bindings = [&](std::string_view name) {
      const auto* value = field(decl, name);
      return value ? std::get_if<Record>(&value->data) : nullptr;
    };
    const auto require_binding = [&](const RuleValueReference& ref, std::string_view binding,
                                     SourceLocation location, bool structured) {
      const auto [provider, kind] = find(ref.target, location, ref.field);
      require_value_export(provider, kind, ref.field, location);
      if (observation_schema(provider).has_value() != structured)
        fail(location, std::format("value export '{}.{}' requires a {} binding", ref.target, ref.field,
                                  structured ? "capability" : "fact"));
      if (inspection_)
        inspection_->dependency_graph->value_edges->push_back({
            decl.name, provider.name, structured ? "facts" : "capabilities", std::string(binding), ref.field,
            {.line = location.line, .column = location.column}});
    };
    const auto* capabilities = find_bindings("capabilities");
    const auto* facts = find_bindings("facts");
    for (const auto& binding : demand.capabilities) {
      if (binding.value)
        require_binding(*binding.value, binding.name, field(*capabilities, binding.name)->location, false);
    }
    for (const auto& binding : demand.facts)
      require_binding(binding.value, binding.name, field(*facts, binding.name)->location, true);
    (void)resolve_rule_inputs(decl, demand.plan_inputs);
    const auto expansion = std::ranges::find(expansions_, demand, &RuleExpansion::demand);
    if (expansion == expansions_.end()) {
      if (inspection_)
        fact("unresolved", decl, decl.kind, demand.package.target,
             "no current admitted rule expansion. Build this target to resolve it", decl.location);
      throw demand;
    }
    auto group = primitives(decl, *expansion);
    for (const auto& target : group) {
      if (target.declaration.name == decl.name) continue;
      if (const auto collision = declarations_.find(target.declaration.name); collision != declarations_.end())
        reject_expansion(decl, *expansion, std::format("private action '{}' conflicts with a workspace declaration",
                                                     target.declaration.name),
                         "give the emitted private action a different local name",
                         ManifestNote{target.declaration.header, "the conflicting generated declaration is here"},
                         std::nullopt,
                         ManifestNote{collision->second->header, "the workspace already declares this name here"});
    }
    for (auto& target : group) {
      auto name = target.declaration.name;
      primitives_.emplace(std::move(name), std::move(target));
    }
    const auto& lowered = primitives_.find(decl.name)->second;
    if (inspection_) {
      if (lowered.kind == Primitive::observer) generator(lowered.declaration, std::nullopt, {}, true);
      const auto* planning_inputs = find_bindings("plan_inputs");
      for (const auto& observation : expansion->capability_facts) {
        const auto* bindings = observation.kind == "plan-input" ? planning_inputs :
                               observation.kind == "fact-input" ? facts : capabilities;
        const auto* binding = bindings && observation.kind != "value-export" ? field(*bindings, observation.name) : nullptr;
        fact(observation.kind, decl, observation.name, observation.value, observation.origin,
             binding ? binding->location : decl.location);
      }
    }
    resolving_rules_.erase(decl.name);
    return {lowered.declaration, lowered.kind};
  }

  void stage_input(ActionInput& input, SourceLocation at, std::span<const EmbeddedInput> embedded = {}) {
    auto& artifact = input.contents;
    if (!embedded.empty()) {
      const auto entry = std::ranges::find(embedded, input.path, &EmbeddedInput::path);
      if (entry == embedded.end())
        fail(at, std::format("rule package has no embedded input '{}'", input.path));
      artifact.bytes.assign(entry->contents.begin(), entry->contents.end());
      return;
    }
    const auto path = cwd_ / input.path;
    observe(path);
    const auto status = regular_file(path, at);
    const auto contents = read_file(path, at);
    artifact.executable = executable(status.permissions());
    if (watch_) watch_->values.push_back(fingerprint(std::tie(contents, artifact.executable)));
    artifact.bytes.assign(contents.begin(), contents.end());
  }

  static std::optional<ActionArg::Kind> triple_selector_kind(const Value& value) {
    if (std::holds_alternative<HostTriple>(value.data)) return ActionArg::Kind::host_triple;
    if (std::holds_alternative<TargetTriple>(value.data)) return ActionArg::Kind::target_triple;
    return std::nullopt;
  }

  std::string_view resolve_action_triple(ActionArg::Kind kind, SourceLocation at) const {
    const bool use_host = kind == ActionArg::Kind::host_triple || native_triple_.empty();
    const auto* host = pp::native_target;
    if (use_host && !host) fail(at, "no default native target for this host");
    return use_host ? host->triple : native_triple_;
  }

  void check_target_fields(const TargetDecl& decl, std::initializer_list<std::string_view> allowed,
                           const GeneratedFields* generated = nullptr) const {
    if (!generated) {
      const auto lowered = primitives_.find(decl.name);
      if (lowered != primitives_.end() && &lowered->second.declaration == &decl)
        generated = &lowered->second.generated_fields;
    }
    check_fields(decl, allowed, generated);
  }

  GeneratorPlan generator(const TargetDecl& decl, std::optional<std::string_view> sdk_header = std::nullopt,
                          std::span<const EmbeddedInput> embedded = {}, bool observer = false,
                          const GeneratedFields* generated = nullptr) {
    if (sdk_header)
      check_target_fields(decl, {"tool", "args", "inputs", "outputs", "environment", "native_args", "probe_flags", "probe_inputs"},
                          generated);
    else if (observer)
      check_target_fields(decl, {"export", "schema", "tool", "args", "inputs", "environment", "tool_inputs"}, generated);
    else check_target_fields(decl, {"tool", "args", "inputs", "outputs", "environment", "tool_inputs"}, generated);
    if (inspection_) fact("rule", decl, decl.name, decl.kind, "declared rule", decl.location);
    if (inspection_ && observer)
      if (const auto schema = observation_schema(decl))
        fact("schema", decl, "schema", *schema, "declared in schema", field(decl, "schema")->location);
    GeneratorPlan plan;
    plan.name = decl.name;
    const auto& tool = require_field(decl, "tool");
    const bool artifact_inputs_allowed = !sdk_header;
    const auto* staged_tool = artifact_inputs_allowed ? std::get_if<InputArg>(&tool.data) : nullptr;
    if (const auto* spelling = std::get_if<std::string>(&tool.data)) {
      if (spelling->contains('\0') || !fs::path(*spelling).is_absolute())
        fail(tool.location, "expected an absolute tool path");
      plan.action.tool = *spelling;
      if (inspection_) fact("tool", decl, "tool", display_path(*spelling), "declared in tool", tool.location);
      else observe(*spelling);
    } else if (!staged_tool && (!sdk_header || !std::holds_alternative<CxxTool>(tool.data))) {
      if (sdk_header) fail(tool.location, "expected an absolute tool path or cxx() selector");
      fail(tool.location, "expected an absolute tool path or input(name) selector");
    }

    if (const auto* entries = field(decl, "environment")) {
      for (const auto& [name, value] : as<Record>(*entries, "a record of environment variables")) {
        const auto kind = sdk_header ? std::nullopt : triple_selector_kind(value);
        const std::string_view text = kind ? resolve_action_triple(*kind, value.location)
                                           : as<std::string>(value, "an environment value");
        if (name.empty() || name.contains('=') || name.contains('\0') || text.contains('\0'))
          fail(value.location, "invalid action environment entry");
        plan.action.environment.emplace_back(name, text);
        if (inspection_)
          fact("environment", decl, name, text, kind ? triple_arg_selector(*kind) : "declared in environment",
               value.location);
      }
    }

    std::set<std::string> input_paths;
    if (sdk_header) {
      std::string sdk_path = "sdk/ycxx_rule_api.h";
      input_paths.insert(sdk_path);
      plan.inputs.push_back({"ycxx_rule_api.h", std::move(sdk_path),
                             {{sdk_header->begin(), sdk_header->end()}, false}});
    }
    const auto first_file_input = plan.inputs.size();
    const auto* inputs = field(decl, "inputs");
    const auto* bindings = inputs ? &as<Record>(*inputs, "a record of named inputs") : nullptr;
    if (bindings) {
      for (const auto& [name, value] : *bindings) {
        if (name.empty()) fail(value.location, "input name is empty");
        if (sdk_header && name == "ycxx_rule_api.h") fail(value.location, "rule SDK input name is reserved");
        if (artifact_inputs_allowed && std::holds_alternative<ArtifactRef>(value.data)) continue;
        const auto path = relative_path(as<std::string>(value, "an input path"), value.location);
        ActionInput input{name, path_text(path), {}};
        add_input_path(input_paths, input.path, value.location);
        if (inspection_) {
          fact("input", decl, name, input.path, "declared in inputs", value.location);
        } else if (embedded.empty()) {
          observe(cwd_ / path);
        }
        plan.inputs.push_back(std::move(input));
      }
    }
    std::vector<HelperToolIdentity> helpers;
    if (const auto* tool_inputs = field(decl, "tool_inputs")) helpers = observe_helper_tools(decl, *tool_inputs);
    if (!inspection_) {
      // Capture every declared path first so a missing tool or input leaves a watchable recipe.
      if (!plan.action.tool.empty()) plan.tool_fingerprint = fingerprint_tool(plan.action.tool, tool.location);
      if (!helpers.empty()) {
        // Actions without helpers keep the original tool fingerprint and receipt key.
        constexpr std::string_view kind = "ycxx.tool_inputs.v1";
        plan.tool_fingerprint = tool_digest(fingerprint(std::tie(kind, plan.tool_fingerprint, helpers)));
      }
      if (bindings) {
        auto index = first_file_input;
        for (const auto& [name, value] : *bindings)
          if (std::holds_alternative<std::string>(value.data))
            stage_input(plan.inputs[index++], value.location, embedded);
      }
    }
    if (artifact_inputs_allowed && bindings) {
      for (const auto& [name, value] : *bindings) {
        const auto* ref = std::get_if<ArtifactRef>(&value.data);
        if (!ref) continue;
        if (!basename(name)) fail(value.location, "expected an artifact input name with a single path component");
        const auto path_for = [&](std::string_view filename) {
          auto path = "artifacts/" + name + '/' + std::string(filename);
          add_input_path(input_paths, path, value.location);
          if (inspection_) fact("input", decl, name, path, artifact_origin(*ref), value.location);
          return path;
        };
        const auto target = artifact_target(ref->target, value.location, decl.name);
        if (target.kind == Primitive::host_executable) {
          reject_host_generated_dependency(target.declaration, value.location);
          if (observer && (!staged_tool || staged_tool->name != name))
            fail(value.location, std::format("host executable witness input {:?} must be selected with tool = input({:?})",
                                             name, name));
          if (ref->output != host_executable_output)
            fail(value.location, std::format("host executable '{}' has no output '{}'", target.declaration.name,
                                             ref->output));
          const auto executable = resolve_host_executable(target.declaration);
          if (inspection_)
            dependency(decl, target.declaration.name, "inputs", value.location, host_executable_output, name);
          plan.host_inputs.push_back({name, path_for(host_executable_output), executable});
          continue;
        }
        const auto requested = generator_artifact(target, ref->output, value.location);
        artifact_dependency(decl, requested, "inputs", value.location, name);
        const auto [producer, output] = requested;
        const auto& filename = plan_.generators[producer].action.outputs[output].filename;
        plan.artifact_inputs.push_back({name, path_for(filename), producer, output});
      }
    }
    const auto artifact_input_path = [&](std::string_view name) -> std::optional<std::string_view> {
      if (const auto binding = std::ranges::find(plan.artifact_inputs, name, &ArtifactInputPlan::name);
          binding != plan.artifact_inputs.end()) return binding->path;
      if (const auto binding = std::ranges::find(plan.host_inputs, name, &HostArtifactInputPlan::name);
          binding != plan.host_inputs.end()) return binding->path;
      return std::nullopt;
    };
    if (staged_tool) {
      const auto path = artifact_input_path(staged_tool->name);
      if (!path)
        fail(tool.location, std::format("tool input '{}' must name an artifact-backed input", staged_tool->name));
      plan.action.tool = "inputs/" + std::string(*path);
      if (inspection_)
        fact("tool", decl, "tool", plan.action.tool, std::format("input({:?})", staged_tool->name), tool.location);
    }

    if (!observer) {
      std::set<std::string> output_paths;
      const auto& outputs = require_field(decl, "outputs");
      for (const auto& [name, value] : as<Record>(outputs, "a record of named outputs")) {
        const auto& filename = as<std::string>(value, "an output filename");
        if (name.empty() || !basename(filename)) fail(value.location, "expected a named output with a single filename");
        if (!output_paths.insert(filename).second) fail(value.location, "duplicate output filename");
        plan.action.outputs.push_back({name, filename});
        if (inspection_)
          fact("output", decl, name, display_path(generated_path(cwd_, decl.name, filename, native_triple_)),
               "declared in outputs", value.location);
      }
      if (plan.action.outputs.empty()) fail(outputs.location, "generator has no declared outputs");
    }

    if (const auto* args = field(decl, "args")) {
      using enum ActionArg::Kind;
      for (const auto& value : as<List>(*args, "a list of action arguments")) {
        const auto argv_fact = [&](std::string_view argument, std::string_view origin) {
          fact("argv", decl, std::to_string(plan.action.args.size()), argument, origin, value.location);
        };
        if (const auto* text = std::get_if<std::string>(&value.data)) {
          if (inspection_) argv_fact(*text, "declared in args");
          plan.action.args.push_back({literal, *text});
        } else if (const auto kind = triple_selector_kind(value)) {
          const auto selector = triple_arg_selector(*kind);
          if (sdk_header) fail(value.location, std::format("{} is only available in project action arguments", selector));
          const auto triple = resolve_action_triple(*kind, value.location);
          if (inspection_) argv_fact(triple, selector);
          plan.action.args.push_back({*kind, std::string(triple)});
        } else if (const auto* input_name = std::get_if<InputArg>(&value.data)) {
          const auto binding = std::ranges::find(plan.inputs, input_name->name, &ActionInput::name);
          if (binding != plan.inputs.end()) {
            if (inspection_) argv_fact("inputs/" + binding->path, std::format("input({:?})", binding->name));
          } else {
            const auto path = artifact_input_path(input_name->name);
            if (!path)
              fail(value.location, std::format("unknown input '{}'", input_name->name));
            if (inspection_)
              argv_fact("inputs/" + std::string(*path), std::format("input({:?})", input_name->name));
          }
          plan.action.args.push_back({input, input_name->name});
        } else if (const auto* output_name = std::get_if<OutputArg>(&value.data)) {
          const auto binding = std::ranges::find(plan.action.outputs, output_name->name, &ActionOutput::name);
          if (binding == plan.action.outputs.end())
            fail(value.location, std::format("unknown output '{}'", output_name->name));
          if (inspection_) argv_fact("outputs/" + binding->filename, std::format("output({:?})", binding->name));
          plan.action.args.push_back({output, output_name->name});
        } else {
          fail(value.location, "expected a string, input(name), output(name), target_triple() or host_triple()");
        }
      }
    }
    if (!observer && artifact_inputs_allowed) std::ranges::sort(plan.inputs, {}, &ActionInput::name);
    plan.host_dependent = !plan.host_inputs.empty() || std::ranges::any_of(plan.artifact_inputs, [&](const auto& input) {
      return plan_.generators[input.producer].host_dependent;
    });
    return plan;
  }

  std::size_t resolve_generator(const TargetDecl& decl) {
    if (const auto match = generators_.find(decl.name); match != generators_.end()) return match->second;
    const auto [active, inserted] = active_generators_.emplace(decl.name, planning_edges_);
    if (!inserted) {
      if (active->second != planning_edges_)
        fail(decl.location, std::format("planning input dependency cycle at target '{}'", decl.name));
      if (host_generated_input_) host_generated_cycle(decl.location);
      fail(decl.location, std::format("artifact dependency cycle at '{}'", decl.name));
    }
    auto gen = generator(decl);
    active_generators_.erase(decl.name);
    const auto index = plan_.generators.size();
    plan_.generators.push_back(std::move(gen));
    generators_.emplace(decl.name, index);
    return index;
  }

  ResolvedTarget artifact_target(std::string_view name, SourceLocation at, std::string_view consumer) {
    if (!consumer.empty() && basename(name)) {
      const auto scope = consumer.substr(0, consumer.find('/'));
      const auto local = primitives_.find(std::format("{}/{}", scope, name));
      if (local != primitives_.end()) return {local->second.declaration, local->second.kind};
    }
    return find(name, at);
  }

  ArtifactOutputPlan generator_artifact(ResolvedTarget target, std::string_view name, SourceLocation at) {
    const auto [decl, kind] = target;
    if (kind == Primitive::host_executable) {
      reject_host_generated_dependency(decl, at);
      fail(at, "host executable artifacts require a generator input or a directly selected witness tool");
    }
    if (kind != Primitive::generator) fail(at, "artifact references require a generate target");
    const auto producer = resolve_generator(decl);
    const auto& generator = plan_.generators[producer];
    if (host_generated_input_ && generator.host_dependent) host_generated_dependency_error(at);
    const auto& outputs = generator.action.outputs;
    const auto output = std::ranges::find(outputs, name, &ActionOutput::name);
    if (output == outputs.end()) fail(at, std::format("generator '{}' has no output '{}'", decl.name, name));
    return {producer, static_cast<std::size_t>(output - outputs.begin())};
  }

  ArtifactOutputPlan artifact(const ArtifactRef& ref, SourceLocation at) {
    return generator_artifact(find(ref.target, at), ref.output, at);
  }

  std::string native_artifact(const ArtifactRef& ref, const TargetDecl& consumer, std::string_view usage,
                              SourceLocation at, bool emit_edge,
                              std::optional<std::string_view> binding = std::nullopt) {
    const auto requested = artifact(ref, at);
    if (emit_edge) artifact_dependency(consumer, requested, usage, at, binding);
    const auto [producer, output] = requested;
    auto& gen = plan_.generators[producer];
    gen.native_outputs = true;
    return generated_path(cwd_, gen.name, gen.action.outputs[output].filename, native_triple_);
  }

  ArtifactOutputPlan resolve_host_artifact(const ArtifactRef& ref, const HostExecutablePlan& host,
                                           std::string_view kind, SourceLocation at) {
    const HostGeneratedInput input{host.name, kind};
    const RestoreHostGeneratedInput restore{host_generated_input_, std::exchange(host_generated_input_, &input)};
    return artifact(ref, at);
  }

  std::string host_artifact(const ArtifactRef& ref, const TargetDecl& consumer, HostExecutablePlan& host,
                            std::string_view usage, SourceLocation at, bool emit_edge,
                            std::optional<std::string_view> binding = std::nullopt) {
    const auto requested = resolve_host_artifact(ref, host, usage == "sources" ? "source" : "header", at);
    if (emit_edge) artifact_dependency(consumer, requested, usage, at, binding);
    host.generated_inputs.push_back(requested);
    const auto& generator = plan_.generators[requested.producer];
    return host_generated_path(cwd_, generator.name, generator.action.outputs[requested.output].filename);
  }

  void for_each_include_dir(const TargetDecl& decl, const auto& include) {
    if (const auto* dirs = field(decl, "public_include_dirs")) {
      for (const auto& value : as<List>(*dirs, "a list of include directories")) {
        const auto path = cwd_ / relative_path(as<std::string>(value, "an include directory"), value.location, true);
        observe(path);
        include(path_text(path), "declared in public_include_dirs", value.location);
      }
    }
  }

  [[noreturn]] void invalid_source_path(const TargetDecl& decl, const Value& value, std::size_t index,
                                       std::string_view path, WorkspacePathProblem problem,
                                       lex::SourceStandard standard) const {
    const auto written = value.written_string();
    const auto language = written && lex::source_language(standard) == lex::SourceLanguage::c ? "C" : "C++";
    auto cause = source_path_cause(path, problem, language);
    if (!written) {
      const auto lowered = primitives_.find(decl.name);
      if (lowered != primitives_.end() && lowered->second.generated_sources.expansion) {
        const auto& source = lowered->second.generated_sources;
        std::optional<ManifestNote> generated;
        if (const auto& range = source.entries[index])
          generated = ManifestNote{*range, "the rule emitted the invalid source path here"};
        reject_expansion(*declarations_.at(decl.name), *source.expansion, std::move(cause),
                         "change the rule to emit a path from the workspace root to a C++ source file",
                         std::move(generated));
      }
    }
    const auto at = value.location;
    auto message = std::format("build.ycxx:{}:{}: {}", at.line, at.column, cause);
    throw PlanningError{.message = std::move(message),
                        .source_path = InvalidSourcePath{at, written, std::move(cause),
                                                        std::string(source_path_help(problem, language))}};
  }

  static sema::query::CheckLevel check_level(const Value& value, std::string_view setting) {
    const auto* text = std::get_if<std::string>(&value.data);
    if (text) {
      if (*text == "off") return sema::query::CheckLevel::off;
      if (*text == "warning") return sema::query::CheckLevel::warning;
      if (*text == "error") return sema::query::CheckLevel::error;
    }
    auto cause = text ? std::format("unknown {} level '{}'", setting, *text)
                      : std::format("the {} level must be a string", setting);
    reject_check_configuration(value, value.written_value, "build.check_level", std::move(cause),
                               "choose 'off' to disable checks, 'warning' to report findings, or 'error' to block publication");
  }

  std::vector<sema::query::SourceCheck> source_checks(const TargetDecl& decl) {
    struct CatalogSource {
      std::string path;
      std::string contents;
    };
    struct Rule {
      sema::query::CatalogEntry entry;
      std::size_t catalog;
    };
    std::vector<CatalogSource> snapshots;
    std::map<std::string, Rule, std::less<>> entries;
    const auto* overrides = field(decl, "checks");
    if (const auto* catalogs = field(decl, "check_catalogs"))
      for (const auto& value : as<List>(*catalogs, "a list of JSON check catalogs")) {
        const auto relative = relative_path(as<std::string>(value, "a JSON catalog path"), value.location);
        const auto path = cwd_ / relative;
        observe(path);
        auto contents = read_file(path, value.location);
        if (watch_) watch_->values.push_back(fingerprint128(contents));
        auto catalog = sema::query::parse_catalog(contents);
        if (!catalog) invalid_catalog(path_text(relative), contents, catalog.error());
        const auto snapshot = snapshots.size();
        snapshots.push_back({path_text(relative), std::move(contents)});
        for (auto& entry : *catalog) {
          const auto id = entry.check.id;
          entry.check.message = diagnostics::display_diagnostic_text(entry.check.message);
          if (!entries.emplace(id, Rule{std::move(entry), snapshot}).second)
            fail(value.location, std::format("duplicate check rule '{}' in '{}'", id, path_text(relative)));
        }
      }
    std::vector<sema::query::SourceCheck> selected;
    if (overrides) {
      const auto& rules = as<Record>(*overrides, "a record of check levels by rule ID");
      for (const auto& [id, value] : rules) {
        const auto it = entries.find(id);
        if (it == entries.end()) {
          std::string_view suggestion;
          for (const auto& [candidate, rule] : entries) {
            if (rule.entry.unavailable || !one_name_edit(id, candidate) || field(rules, candidate)) continue;
            if (!suggestion.empty()) {
              suggestion = {};
              break;
            }
            suggestion = candidate;
          }
          std::string help = "use a catalog-qualified rule ID declared in one of this target's check catalogs";
          if (entries.empty()) help = "load a catalog that declares this rule through 'check_catalogs'";
          if (!suggestion.empty()) help = std::format("did you mean '{}'?", suggestion);
          reject_check_configuration(value, value.field_name, "build.unknown_check_rule",
                                     std::format("unknown check rule '{}'", id), std::move(help));
        }
        const auto level = check_level(value, "check");
        if (level == sema::query::CheckLevel::off) continue;
        if (const auto& unavailable = it->second.entry.unavailable) {
          const bool manual = unavailable->reason == sema::query::UnavailableCheckReason::manual_review;
          auto cause = std::format("check rule '{}' {}", id,
                                   manual ? "requires manual review" : "has no supported query");
          auto help = manual ? "review this rule manually and set its level to 'off'"
                             : "set this rule to 'off' or choose a supported check";
          const auto& catalog = snapshots[it->second.catalog];
          reject_check_configuration(value, value.field_name, "build.unavailable_check_rule",
                                     std::move(cause), help,
                                     unavailable_catalog_note(catalog.path, catalog.contents, *unavailable));
        }
        it->second.entry.check.level = level;
        selected.push_back(std::move(it->second.entry.check));
      }
    }
    return selected;
  }

  void append_sources(const TargetDecl& decl, const std::vector<std::string>& includes, proposals::Set proposal_set,
                      ast::Compatibility compatibility, std::vector<SourcePlan>& sources, HostExecutablePlan* host, bool emit_facts,
                      bool emit_generated_facts, bool allow_role_bindings) {
    std::set<std::string> source_paths;
    const auto checks = source_checks(decl);
    const auto source_standard = [](std::string_view path, std::optional<lex::SourceStandard> selected) {
      return selected.value_or(path.ends_with(".c") ? lex::SourceStandard::c23 : lex::SourceStandard::cxx26);
    };
    const auto add = [&](std::string path, SourceLocation at, std::string_view origin, bool generated = false,
                         std::optional<lex::SourceStandard> selected = std::nullopt) {
      if (!source_paths.insert(path).second) fail(at, std::format("duplicate source '{}'", path));
      const auto standard = source_standard(path, selected);
      if (generated ? emit_generated_facts : emit_facts) {
        const auto display = display_path(path);
        fact("source", decl, display, display, origin, at);
      }
      sources.push_back({std::move(path), includes, proposal_set, compatibility, checks, standard});
    };
    const auto add_path = [&](const Value& value, std::size_t index,
                              std::optional<lex::SourceStandard> standard = std::nullopt) {
      const auto& path = as<std::string>(value, "a source path");
      const auto checked = check_relative_path(path, false);
      if (!checked) invalid_source_path(decl, value, index, path, checked.error(), source_standard(path, standard));
      const auto absolute = cwd_ / *checked;
      observe(absolute);
      add(path_text(absolute), value.location, "declared in sources", false, standard);
    };
    const auto add_glob = [&](const Glob& glob, SourceLocation at) {
      const auto matches = expand_glob(glob, [&](std::string_view dir) {
        observe(cwd_ / dir);
        return list_directory(cwd_, dir);
      });
      if (!matches) fail(at, matches.error());
      if (watch_) watch_->values.push_back(fingerprint(*matches));
      const auto origin = emit_facts ? glob_origin(glob) : std::string{};
      for (const auto& match : *matches) {
        const auto path = cwd_ / match;
        observe(path);
        add(path_text(path), at, origin);
      }
    };
    if (const auto* files = field(decl, "sources")) {
      if (const auto* glob = std::get_if<Glob>(&files->data)) {
        add_glob(*glob, files->location);
      } else {
        for (const auto& [index, value] : as<List>(*files, "a list of sources or a glob") | std::views::enumerate) {
          const auto* record = std::get_if<Record>(&value.data);
          const auto* path = record ? field(*record, "path") : nullptr;
          const auto* language = record ? field(*record, "language") : nullptr;
          if (std::holds_alternative<std::string>(value.data)) {
            add_path(value, static_cast<std::size_t>(index));
          } else if (path || language) {
            if (!path || !language || record->size() != 2)
              fail(value.location, "a source record requires exactly 'path' and 'language' fields");
            const auto& name = as<std::string>(*language, "a source language ('c' or 'c++')");
            if (name != "c" && name != "c++")
              fail(language->location, std::format("unknown source language {:?} (expected 'c' or 'c++')", name));
            add_path(*path, static_cast<std::size_t>(index),
                     name == "c" ? lex::SourceStandard::c23 : lex::SourceStandard::cxx26);
          } else if (const auto* glob = std::get_if<Glob>(&value.data)) {
            add_glob(*glob, value.location);
          } else if (std::holds_alternative<ArtifactRef>(value.data) ||
                     (allow_role_bindings && record)) {
            const auto [ref, location, binding] = artifact_operand(value, "sources", host != nullptr);
            const bool emit_edge = binding ? emit_generated_facts : emit_facts;
            auto path = host ? host_artifact(ref, decl, *host, "sources", location, emit_edge, binding)
                             : native_artifact(ref, decl, "sources", location, emit_edge, binding);
            const auto origin = emit_generated_facts ? artifact_origin(ref, binding) : std::string{};
            add(std::move(path), location, origin, true);
          } else {
            fail(value.location, "expected a source path, glob or artifact reference");
          }
        }
      }
    }
  }

  std::size_t resolve_host_executable(const TargetDecl& decl) {
    const auto existing = std::ranges::find(plan_.host_executables, decl.name, &HostExecutablePlan::name);
    if (existing != plan_.host_executables.end())
      return static_cast<std::size_t>(existing - plan_.host_executables.begin());
    check_target_fields(decl, {"sources", "public_include_dirs", "deps", "generated_headers", "link_inputs", "proposals", "compat",
                               "check_catalogs", "checks", "policies"});
    const auto* host = pp::native_target;
    if (!host) fail(decl.location, "no default native target for this host");
    if (inspection_) {
      fact("rule", decl, decl.name, decl.kind, "declared rule", decl.location);
      fact("host-target", decl, "triple", host->triple, "build host", decl.location);
      fact("output", decl, host_executable_output, host_executable_output, "linked host executable", decl.location);
    }
    HostExecutablePlan tool{decl.name, {}};
    CxxTraversal traversal{tool.sources, false, &tool};
    const auto& native = cxx_target(decl, Primitive::host_executable, traversal);
    if (tool.sources.empty()) fail(decl.location, "host executable has no C++ source files");
    append_link_inputs(native, traversal);
    tool.policies = native.policies;
    const auto index = plan_.host_executables.size();
    plan_.host_executables.push_back(std::move(tool));
    return index;
  }

  void append_link_inputs(const CxxTargetPlan& root, const CxxTraversal& traversal) {
    if (std::ranges::none_of(traversal.finished, [](const auto& entry) { return !entry.second.link_inputs.empty(); }))
      return;
    std::vector<std::size_t> consumers(traversal.finished.size());
    for (const auto& [name, target] : traversal.finished)
      for (const auto* dep : target.dependencies) ++consumers[dep->order];
    auto& inputs = traversal.host ? traversal.host->link_inputs : plan_.link_inputs;

    // A shared dependency must follow all its consumers. Among ready targets, keep the
    // order in which the dependency traversal first reached them.
    std::map<std::size_t, const CxxTargetPlan*> ready{{root.order, &root}};
    while (!ready.empty()) {
      const auto* target = ready.begin()->second;
      ready.erase(ready.begin());
      for (const auto& input : target->link_inputs) {
        if (inspection_) {
          const auto [producer, output] = input.artifact;
          const auto& generator = plan_.generators[producer];
          const auto& filename = generator.action.outputs[output].filename;
          const auto path = traversal.host ? host_generated_path(cwd_, generator.name, filename)
                                          : generated_path(cwd_, generator.name, filename, native_triple_);
          auto origin = target == &root ? input.origin :
              std::format("inherited from {} ({})", target->declaration->name, input.origin);
          fact("link-input", *root.declaration, std::to_string(inputs.size()), display_path(path),
               origin, input.location);
        }
        inputs.push_back(input.artifact);
      }
      for (const auto* dep : target->dependencies)
        if (--consumers[dep->order] == 0) ready.emplace(dep->order, dep);
    }
  }

  void append_include_facts(const CxxTargetPlan& target, Primitive kind, bool for_host,
                            bool emit_facts, bool emit_role_facts) {
    if (!inspection_) return;
    const bool separate_roles = kind == Primitive::library && target.role_bound_includes;
    const bool host_library = kind == Primitive::library && for_host;
    for (std::size_t i = 0; i < target.paths.size(); ++i) {
      const auto& origin = target.origins[i];
      const bool emit = (separate_roles || origin.generated) ? emit_role_facts : emit_facts;
      if (!emit) continue;
      auto name = std::to_string(i);
      if (separate_roles || (host_library && origin.generated)) name.insert(0, for_host ? "host " : "target ");
      fact("include", *target.declaration, name, display_path(target.paths[i]), origin.text, origin.location);
    }
  }

  std::vector<ProjectPlan::ModuleFile> module_files(const TargetDecl& decl, const Value& value, bool emit_facts) {
    std::vector<ProjectPlan::ModuleFile> files;
    for (const auto& entry : as<List>(value, "a list of module file mappings")) {
      const auto& fields = as<Record>(entry, "a module file mapping with name and file fields");
      const auto* name = field(fields, "name");
      const auto* file = field(fields, "file");
      if (!name || !file || fields.size() != 2)
        fail(entry.location, "a module file mapping requires name and file fields");
      const auto& module = as<std::string>(*name, "a module name");
      if (!lex::primary_module_spelling(module)) fail(name->location, "expected a primary module name");
      std::string path;
      if (const auto* disk = std::get_if<std::string>(&file->data)) {
        path = path_text(cwd_ / relative_path(*disk, file->location));
      } else {
        const auto [ref, location, binding] = artifact_operand(*file, "module_files", false);
        path = native_artifact(ref, decl, "module_files", location, emit_facts, binding);
      }
      if (emit_facts) fact("module-file", decl, module, display_path(path), "declared module file", file->location);
      files.push_back({module, std::move(path), file->location});
    }
    return files;
  }

  const CxxTargetPlan& cxx_target(const TargetDecl& decl, Primitive kind, CxxTraversal& traversal) {
    if (const auto it = traversal.finished.find(decl.name); it != traversal.finished.end()) return it->second;
    const auto [active, inserted] = traversal.active.emplace(decl.name, traversal.dependencies.size());
    if (!inserted) reject_library_cycle(traversal, active->second);
    if (kind != Primitive::host_executable)
      check_target_fields(decl, {"sources", "deps", "public_include_dirs", "generated_headers", "runtime_assets",
                                 "link_inputs", "public_link_inputs", "proposals", "public_proposals", "compat",
                                 "check_catalogs", "checks", "policies", "module_files"});
    const auto* assets = field(decl, "runtime_assets");
    if (assets && kind != Primitive::executable) fail(assets->location, "runtime_assets requires an executable target");
    const auto* private_inputs = field(decl, "link_inputs");
    if (private_inputs && kind != Primitive::executable && kind != Primitive::host_executable)
      fail(private_inputs->location, "link_inputs requires an executable target");
    const auto* public_inputs = field(decl, "public_link_inputs");
    if (public_inputs && kind != Primitive::library)
      fail(public_inputs->location, "public_link_inputs requires a library target");
    if (const auto* exported = field(decl, "public_proposals"); exported && kind != Primitive::library)
      fail(exported->location, "public_proposals requires a library target");
    // Authored edges and disk facts describe declarations. Generated paths
    // belong to the host or selected-target traversal.
    const bool emit_facts = inspection_ && inspected_cxx_.insert(decl.name).second;
    const bool emit_generated_facts = inspection_ &&
        inspected_cxx_variants_.emplace(decl.name, traversal.generated).second;
    if (emit_facts && kind != Primitive::host_executable)
      fact("rule", decl, decl.name, decl.kind, "declared rule", decl.location);

    CxxTargetPlan target{&decl, traversal.next_order++, {}, {}, {}, {}};
    if (const auto* policies = field(decl, "policies")) target.policies = check_level(*policies, "policy");
    if (!traversal.host)
      if (const auto* files = field(decl, "module_files")) target.module_files = module_files(decl, *files, emit_facts);
    if (const auto* inputs = public_inputs ? public_inputs : private_inputs) {
      const auto field_name = public_inputs ? "public_link_inputs" : "link_inputs";
      for (const auto& value : as<List>(*inputs, "a list of linker archive inputs")) {
        const auto [ref, location, binding] = artifact_operand(value, public_inputs ? field_name : "",
                                                               traversal.host != nullptr);
        const auto requested = traversal.host ? resolve_host_artifact(ref, *traversal.host, "archive", location)
                                              : artifact(ref, location);
        if (binding ? emit_generated_facts : emit_facts)
          artifact_dependency(decl, requested, field_name, location, binding);
        auto origin = inspection_ ? std::format("declared in {} as {}", field_name, artifact_origin(ref, binding))
                                  : std::string{};
        target.link_inputs.push_back({requested, std::move(origin), location});
      }
    }
    const auto include = [&](std::string path, std::string_view origin, SourceLocation location, bool generated = false) {
      if (std::ranges::contains(target.paths, path)) return;
      if (inspection_) target.origins.push_back({std::string(origin), location, generated});
      target.paths.push_back(std::move(path));
    };
    // Proposals ahead of the draft: `proposals` for the target's own sources, and a library's
    // `public_proposals` for its own and its dependents' sources (a public header may use them).
    const auto proposal_list = [&](std::string_view name, bool exported) {
      const auto* list = field(decl, name);
      if (!list) return;
      for (const auto& value : as<List>(*list, "a list of proposal names")) {
        const auto& text = as<std::string>(value, "a proposal name");
        const auto proposal = proposals::proposal_named(text);
        if (!proposal) {
          std::string known;
          for (const auto known_name : proposals::proposal_names())
            known += std::format("{}{}", known.empty() ? "" : ", ", known_name);
          fail(value.location, std::format("unknown proposal '{}' (known: {})", text, known));
        }
        target.proposals.add(*proposal);
        if (exported) target.public_proposals.add(*proposal);
        if (emit_facts) fact("proposal", decl, text, text, std::format("declared in {}", name), value.location);
      }
    };
    proposal_list("proposals", false);
    proposal_list("public_proposals", true);
    const auto* compat = field(decl, "compat");
    if (compat) {
      const auto& mode = as<std::string>(*compat, "a compatibility mode");
      if (mode == "spec") target.compatibility = ast::Compatibility::spec;
      else if (mode == "gcc") target.compatibility = ast::Compatibility::gcc;
      else if (mode == "clang") target.compatibility = ast::Compatibility::clang;
      else fail(compat->location, std::format("unknown compatibility mode '{}' (expected spec, gcc or clang)", mode));
      target.compatibility_declared = true;
    }
    const auto mode_name = [](ast::Compatibility m) {
      return m == ast::Compatibility::gcc ? "gcc" : m == ast::Compatibility::clang ? "clang" : "spec";
    };
    try {
      for_each_include_dir(decl, include);
      constexpr std::string_view header_field = "generated_headers";
      if (const auto* headers = field(decl, header_field)) {
        for (const auto& value : as<List>(*headers, "a list of generated headers")) {
          const auto [ref, location, binding] = artifact_operand(value, kind == Primitive::library ? header_field : "",
                                                                 traversal.host != nullptr);
          const bool emit_edge = binding ? emit_generated_facts : emit_facts;
          target.role_bound_includes |= binding.has_value();
          const auto path = traversal.host
              ? host_artifact(ref, decl, *traversal.host, header_field, location, emit_edge, binding)
              : native_artifact(ref, decl, header_field, location, emit_edge, binding);
          include(path_text(fs::path(path).parent_path()), inspection_ ? artifact_origin(ref, binding) : std::string{},
                  location, true);
        }
      }
      if (const auto* deps = field(decl, "deps")) {
        std::size_t position = 0;
        for (const auto& value : as<List>(*deps, "a list of dependencies")) {
          const auto [dep, dep_kind] = find(as<std::string>(value, "a library target name"), value.location,
                                          std::nullopt, value.written_string());
          if (dep_kind != Primitive::library) fail(value.location, std::format("'{}' is not a cpp.library", dep.name));
          if (emit_facts) {
            fact("dependency", decl, std::to_string(position), dep.name, "declared in deps", value.location);
            dependency(decl, dep.name, "deps", value.location);
          }
          ++position;
          traversal.dependencies.push_back({decl.name, dep.name, value.location, value.written_string()});
          const auto& inherited = cxx_target(dep, dep_kind, traversal);
          target.policies = std::max(target.policies, inherited.policies);
          traversal.dependencies.pop_back();
          target.dependencies.push_back(&inherited);
          // One compatibility mode for a target and its libraries.
          if (target.compatibility_declared || !target.compatibility_from.empty()) {
            if (inherited.compatibility != target.compatibility) {
              const auto at = compat ? compat->location : value.location;
              fail(at, std::format("'{}' uses compatibility mode '{}' and '{}' uses '{}': a target and its libraries "
                                   "need one mode",
                                   decl.name, mode_name(target.compatibility), dep.name, mode_name(inherited.compatibility)));
            }
          } else if (inherited.compatibility_declared || !inherited.compatibility_from.empty()) {
            target.compatibility = inherited.compatibility;
            target.compatibility_from = dep.name;
          } else if (inherited.compatibility != target.compatibility) {
            fail(value.location, "libraries with different compatibility modes");
          }
          for (const auto name : proposals::proposal_names()) {
            const auto proposal = *proposals::proposal_named(name);
            if (!inherited.public_proposals.has(proposal) || target.proposals.has(proposal)) continue;
            target.proposals.add(proposal);
            if (kind == Primitive::library) target.public_proposals.add(proposal);
            if (emit_facts)
              fact("proposal", decl, name, name, std::format("inherited from {} (public_proposals)", dep.name), value.location);
          }
          target.role_bound_includes |= inherited.role_bound_includes;
          for (std::size_t i = 0; i < inherited.paths.size(); ++i) {
            if (inspection_) {
              const auto& from = inherited.origins[i];
              include(inherited.paths[i], std::format("inherited from {} ({})", dep.name, from.text),
                      from.location, from.generated);
            } else {
              include(inherited.paths[i], {}, {});
            }
          }
        }
      }
    } catch (const RuleDemand&) {
      // A partial report still shows the prefix resolved before the rule was needed.
      append_include_facts(target, kind, traversal.host != nullptr, emit_facts, emit_generated_facts);
      throw;
    }

    append_include_facts(target, kind, traversal.host != nullptr, emit_facts, emit_generated_facts);
    if (emit_facts && (compat || !target.compatibility_from.empty()))
      fact("compat", decl, "mode", mode_name(target.compatibility),
           compat ? std::string("declared in compat") : std::format("inherited from {}", target.compatibility_from),
           compat ? compat->location : decl.location);
    if (kind == Primitive::host_executable) traversal.host->first_own_source = traversal.sources.size();
    append_sources(decl, target.paths, target.proposals, target.compatibility, traversal.sources, traversal.host,
                   emit_facts, emit_generated_facts, kind == Primitive::library);
    if (assets) {
      std::set<std::string> filenames;
      for (const auto& value : as<List>(*assets, "a list of runtime assets")) {
        const auto& ref = as<ArtifactRef>(value, "an artifact reference");
        const auto asset = artifact(ref, value.location);
        artifact_dependency(decl, asset, "runtime_assets", value.location);
        const auto& filename = plan_.generators[asset.producer].action.outputs[asset.output].filename;
        if (!filenames.insert(filename).second)
          fail(value.location, std::format("duplicate runtime asset filename '{}'", filename));
        if (inspection_)
          fact("runtime-asset", decl, filename,
               path_text(project_state_path({}, native_triple_) / "assets" / decl.name / filename),
               artifact_origin(ref), value.location);
        plan_.runtime_assets.push_back(asset);
      }
    }
    traversal.active.erase(decl.name);
    return traversal.finished.emplace(decl.name, std::move(target)).first->second;
  }

  const fs::path& cwd_;
  WatchObservations* watch_;
  PlanInspection* inspection_;
  std::span<const RuleExpansion> expansions_;
  std::string_view native_triple_;
  std::map<std::string, const TargetDecl*, std::less<>> declarations_;
  std::map<std::string, RulePackageRef, std::less<>> prefixes_;
  std::map<std::string, LoweredTarget, std::less<>> primitives_;
  std::map<std::string, std::size_t> generators_;
  std::map<std::string, ExecutableObservation, std::less<>> tools_;
  // The edge count at each active frame distinguishes mixed cycles from value or artifact cycles.
  std::map<std::string, std::size_t, std::less<>> resolving_rules_;
  std::map<std::string, std::size_t, std::less<>> active_generators_;
  const HostGeneratedInput* host_generated_input_ = nullptr;
  std::size_t planning_edges_ = 0;
  std::set<std::string> inspected_cxx_;
  std::set<std::pair<std::string, bool>> inspected_cxx_variants_;
  ProjectPlan plan_;
};

struct ManifestDiagnosticSource {
  std::string_view definition;
  std::string_view path;
  diagnostics::LineTable lines{definition};

  diagnostics::DiagnosticSource range(SourceRange written) const {
    const auto first = lines.line_column(static_cast<std::uint32_t>(written.first));
    auto end_byte = written.end;
    if (written.first < end_byte && end_byte < definition.size()) {
      if (definition[end_byte - 1] == '\r' && definition[end_byte] == '\n') {
        // The visible line has no position between the two bytes of a CRLF newline.
        ++end_byte;
      } else {
        // A parser that works in bytes can reject a character after its first byte.
        auto lead = end_byte;
        while (lead > written.first && (static_cast<unsigned char>(definition[lead]) & 0xc0) == 0x80) --lead;
        if (lead != end_byte)
          if (const auto character = lex::unicode::decode_utf8(definition.substr(lead)))
            end_byte = std::max(end_byte, lead + character->length);
      }
    }
    const auto end = lines.line_column(static_cast<std::uint32_t>(end_byte));
    const auto line_begin = lines.start_of(first.line);
    const auto line_end = definition.find_first_of("\r\n", line_begin);
    const auto utf16 = [&](diagnostics::LineColumn at) {
      auto prefix = definition.substr(lines.start_of(at.line), at.column - 1);
      std::uint32_t units = 0;
      while (!prefix.empty()) {
        const auto character = lex::unicode::decode_utf8(prefix);
        units += character && character->c > 0xffff ? 2 : 1;
        prefix.remove_prefix(character ? character->length : 1);
      }
      return units;
    };
    return {std::string(path), first, end, std::string(definition.substr(line_begin, line_end - line_begin)),
            utf16(first), utf16(end)};
  }
};

diagnostics::DiagnosticNote unavailable_catalog_note(std::string_view path, std::string_view contents,
                                                      const sema::query::UnavailableCheck& unavailable) {
  const bool manual = unavailable.reason == sema::query::UnavailableCheckReason::manual_review;
  diagnostics::DiagnosticNote note{manual ? "the catalog marks this rule 'manual-review'"
                                         : "the catalog marks this rule 'unsupported'"};
  if (std::in_range<std::uint32_t>(contents.size())) {
    const ManifestDiagnosticSource source{contents, path};
    note.source = source.range({{}, unavailable.begin, unavailable.end});
  }
  return note;
}

[[noreturn]] void invalid_catalog(std::string_view path, std::string_view contents, const sema::query::CatalogError& error) {
  auto text = error.pointer.empty() ? error.message : std::format("{} at {}", error.message, error.pointer);
  diagnostics::Message message{
      .offset = std::nullopt,
      .text = diagnostics::display_diagnostic_text(text),
      .where = diagnostics::display_diagnostic_text(path),
      .code = "build.check_catalog"};
  if (std::in_range<std::uint32_t>(contents.size())) {
    const ManifestDiagnosticSource source{contents, path};
    const auto at = source.lines.line_column(static_cast<std::uint32_t>(error.begin));
    message.offset = static_cast<std::uint32_t>(error.begin);
    message.source = source.range({{at.line, at.column, error.begin}, error.begin, error.end});
    message.where += std::format(":{}:{}", at.line, at.column);
  }
  throw PlanningError{.message = std::format("{}: {}", message.where, message.text), .diagnostic = std::move(message)};
}

void capture_planning_error(std::optional<diagnostics::Message>* diagnostic, const PlanningError& error,
                            std::string_view snapshot) {
  if (!diagnostic) return;
  if (error.diagnostic) {
    auto message = *error.diagnostic;
    if (error.diagnostic_range && error.diagnostic_range->end <= snapshot.size() &&
        std::in_range<std::uint32_t>(snapshot.size())) {
      const ManifestDiagnosticSource source{snapshot, "build.ycxx"};
      message.offset = static_cast<std::uint32_t>(error.diagnostic_range->first);
      message.source = source.range(*error.diagnostic_range);
      const auto first = message.source->first;
      message.where = std::format("build.ycxx:{}:{}", first.line, first.column);
    }
    *diagnostic = std::move(message);
    return;
  }
  const auto place_in_manifest = [&](diagnostics::Message& message, SourceLocation at,
                                     const std::optional<SourceRange>& written) {
    if (written && std::in_range<std::uint32_t>(snapshot.size())) {
      const ManifestDiagnosticSource source{snapshot, "build.ycxx"};
      message.offset = static_cast<std::uint32_t>(written->first);
      message.source = source.range(*written);
      at.line = message.source->first.line;
      at.column = message.source->first.column;
    }
    message.where = std::format("build.ycxx:{}:{}", at.line, at.column);
  };
  if (const auto& field = error.rule_field_encoding) {
    auto written = field->written;
    if (written && std::in_range<std::uint32_t>(snapshot.size())) {
      auto remaining = snapshot.substr(written->first, written->end - written->first);
      while (!remaining.empty()) {
        const auto character = lex::unicode::decode_utf8(remaining);
        if (!character) {
          written->first = written->end - remaining.size();
          written->end = written->first + 1;
          break;
        }
        remaining.remove_prefix(character->length);
      }
    }
    diagnostics::Message message{
        .offset = std::nullopt,
        .text = std::format("rule field name '{}' contains invalid UTF-8", diagnostics::display_diagnostic_text(field->spelling)),
        .where = {}, .code = "build.invalid_rule_field_encoding",
        .help = "save the manifest as UTF-8 or replace the invalid byte in this field name"};
    place_in_manifest(message, field->location, written);
    *diagnostic = std::move(message);
    return;
  }
  if (const auto& check = error.check_configuration) {
    diagnostics::Message message{
        .offset = std::nullopt, .text = diagnostics::display_diagnostic_text(check->cause), .where = {},
        .code = std::string(check->code), .help = diagnostics::display_diagnostic_text(check->help),
        .documentation_url = "https://ycxx.org/guides/projects/#run-source-checks-and-policies"};
    place_in_manifest(message, check->location, check->written);
    if (check->catalog_note) message.notes.push_back(*check->catalog_note);
    *diagnostic = std::move(message);
    return;
  }
  if (const auto& path = error.source_path) {
    diagnostics::Message message{
        .offset = std::nullopt, .text = diagnostics::display_diagnostic_text(path->cause), .where = {},
        .code = "build.invalid_source_path",
        .help = path->help, .documentation_url = "https://ycxx.org/guides/projects/#source-paths"};
    place_in_manifest(message, path->location, path->written);
    *diagnostic = std::move(message);
    return;
  }
  if (const auto& cycle = error.library_cycle) {
    const auto& closing = cycle->edges.back();
    diagnostics::Message message{
        .offset = std::nullopt,
        .text = diagnostics::display_diagnostic_text(
            library_dependency_text(closing) + ", closing a C++ library dependency cycle"),
        .where = std::format("build.ycxx:{}:{}", closing.location.line, closing.location.column),
        .code = "build.library_cycle",
        .help = "remove a dependency in the cycle or move shared code into a library both targets can use"};
    const bool source_available = std::in_range<std::uint32_t>(snapshot.size());
    const ManifestDiagnosticSource source{source_available ? snapshot : std::string_view{}, "build.ycxx"};
    if (closing.written && source_available) {
      message.offset = static_cast<std::uint32_t>(closing.written->first);
      message.source = source.range(*closing.written);
      message.where = std::format("build.ycxx:{}:{}", message.source->first.line, message.source->first.column);
    }
    for (const auto& edge : cycle->edges | std::views::take(cycle->edges.size() - 1)) {
      auto text = diagnostics::display_diagnostic_text(library_dependency_text(edge));
      if (edge.written && source_available) message.notes.push_back({std::move(text) + " here", source.range(*edge.written)});
      else message.notes.push_back({std::move(text)});
    }
    if (cycle->host)
      message.notes.push_back({diagnostics::display_diagnostic_text(
          std::format("while planning host executable '{}'", *cycle->host))});
    *diagnostic = std::move(message);
    return;
  }
  if (const auto& missing = error.missing_target) {
    diagnostics::Message message{
        .offset = std::nullopt, .text = diagnostics::display_diagnostic_text(missing->text), .where = "ycxx",
        .code = "build.missing_target", .help = diagnostics::display_diagnostic_text(missing->help)};
    if (std::in_range<std::uint32_t>(snapshot.size())) {
      const ManifestDiagnosticSource source{snapshot, "build.ycxx"};
      if (missing->reference) {
        message.offset = static_cast<std::uint32_t>(missing->reference->first);
        message.source = source.range(*missing->reference);
        message.where = std::format("build.ycxx:{}:{}", message.source->first.line, message.source->first.column);
      }
      if (missing->suggestion)
        message.notes.push_back({missing->suggestion->message, source.range(missing->suggestion->range)});
    }
    *diagnostic = std::move(message);
    return;
  }
  if (!error.expansion) return;
  const auto& rejected = *error.expansion;
  diagnostics::Message message{
      .offset = std::nullopt,
      .text = diagnostics::display_diagnostic_text(std::format("output from rule package '{}': {}", rejected.package,
                                                  rejected.cause)),
      .where = std::format("build.ycxx:{}:{}", rejected.invocation.location.line,
                           rejected.invocation.location.column),
      .code = "build.rule_expansion", .help = rejected.help};
  if (std::in_range<std::uint32_t>(rejected.generated.size())) {
    const ManifestDiagnosticSource generated{rejected.generated, "<generated rule output>"};
    if (rejected.evidence)
      message.notes.push_back({rejected.evidence->message, generated.range(rejected.evidence->range)});
    if (rejected.related)
      message.notes.push_back({rejected.related->message, generated.range(rejected.related->range)});
  }
  if (std::in_range<std::uint32_t>(snapshot.size())) {
    const ManifestDiagnosticSource authored{snapshot, "build.ycxx"};
    message.offset = static_cast<std::uint32_t>(rejected.invocation.first);
    message.source = authored.range(rejected.invocation);
    message.where = std::format("{}:{}:{}", message.source->file, message.source->first.line,
                                message.source->first.column);
    if (rejected.authored)
      message.notes.push_back({rejected.authored->message, authored.range(rejected.authored->range)});
  }
  *diagnostic = std::move(message);
}

Manifest read_workspace_manifest(const fs::path& root, WatchObservations* watch, PlanInspection* inspection = nullptr,
                                 std::optional<Fp128>* definition = nullptr, std::string* snapshot = nullptr,
                                 std::optional<ManifestParseEvidence>* syntax = nullptr) {
  const auto path = root / "build.ycxx";
  if (watch) watch->paths.insert(path_text(path));
  (void)regular_file(path, {});
  auto text = read_file(path, {});
  if (watch || definition) {
    const auto stamp = fingerprint128(text);
    if (watch) watch->manifest = stamp;
    if (definition) *definition = stamp;
  }
  auto manifest = parse_manifest(text);
  if (!manifest) {
    if (syntax) syntax->emplace(ManifestParseEvidence{manifest.error(), text});
    fail(manifest.error().range.location, std::move(manifest.error().message));
  }
  if (snapshot) *snapshot = text;
  if (inspection) inspection->definition = std::move(text);
  return std::move(*manifest);
}

void capture_field(std::optional<UnknownManifestField>* diagnostic, PlanningError& error,
                   std::optional<std::string> snapshot, std::string path = "build.ycxx", std::string context = {}) {
  if (!diagnostic || !error.field) return;
  error.field->snapshot = std::move(snapshot);
  error.field->path = std::move(path);
  error.field->context = std::move(context);
  *diagnostic = std::move(error.field);
}

std::expected<ProjectPlan, std::string> read_project(const fs::path& cwd, std::string_view target,
                                                   WatchObservations* watch, PlanInspection* inspection,
                                                   std::span<const RuleExpansion> expansions,
                                                   std::optional<Fp128>* definition, std::string_view native_triple,
                                                   std::optional<UnknownManifestField>* diagnostic = nullptr,
                                                   std::optional<ManifestParseEvidence>* syntax = nullptr,
                                                   std::optional<diagnostics::Message>* planning_error = nullptr) {
  if (definition) definition->reset();
  std::error_code ec;
  const auto root = fs::absolute(cwd, ec).lexically_normal();
  if (ec) return std::unexpected(std::format("cannot resolve workspace directory: {}", ec.message()));
  std::string snapshot;
  try {
    const auto manifest = read_workspace_manifest(root, watch, inspection, definition,
                                                  (diagnostic || planning_error) ? &snapshot : nullptr, syntax);
    return Planner(root, manifest, watch, inspection, expansions, native_triple).run(target);
  } catch (PlanningError& error) {
    capture_planning_error(planning_error, error, snapshot);
    capture_field(diagnostic, error, std::move(snapshot));
    return std::unexpected(std::move(error.message));
  }
}

}  // namespace

std::optional<diagnostics::DiagnosticSource> manifest_diagnostic_source(std::string_view definition, SourceRange range) {
  if (!std::in_range<std::uint32_t>(definition.size())) return std::nullopt;
  return ManifestDiagnosticSource{definition, "build.ycxx"}.range(range);
}

diagnostics::Message manifest_syntax_diagnostic(const ManifestError& error, std::string_view definition,
                                                std::string_view path) {
  const auto visible_path = diagnostics::display_diagnostic_text(path);
  auto text = error.message;
  if (error.assignment_field) text += std::format(" after field {:?}", *error.assignment_field);
  diagnostics::Message message{
      .offset = std::nullopt, .text = diagnostics::display_diagnostic_text(text),
      .where = std::format("{}:{}:{}", visible_path, error.range.location.line, error.range.location.column),
      .code = "build.manifest.syntax", .help = error.help};
  if (!std::in_range<std::uint32_t>(definition.size())) return message;

  const ManifestDiagnosticSource source{definition, path};
  message.offset = static_cast<std::uint32_t>(error.range.first);
  message.source = source.range(error.range);
  const auto first = message.source->first;
  message.where = std::format("{}:{}:{}", visible_path, first.line, first.column);
  if (error.note) message.notes.push_back({error.note->message, source.range(error.note->range)});

  if (error.assignment_field && error.range.end > error.range.first) {
    const std::string edit = "= ";
    auto repaired = std::string(definition);
    repaired.insert(error.range.first, edit);
    if (parse_manifest(repaired))
      message.insertion = diagnostics::DiagnosticInsertion{std::string(path), first, message.source->first_utf16, edit};
  }
  return message;
}

std::string generated_path(const fs::path& cwd, std::string_view generator, std::string_view filename,
                           std::string_view native_triple) {
  return path_text(project_state_path(cwd, native_triple) / "virtual" / generator / filename);
}

std::string host_generated_path(const fs::path& cwd, std::string_view generator, std::string_view filename) {
  return path_text(cwd / ".ycxx" / "host" / "virtual" / generator / filename);
}

ProjectWatchState watch_project(const fs::path& cwd, std::string_view target,
                                std::span<const RuleExpansion> expansions, std::string_view native_triple) {
  ProjectWatchState watch;
  (void)plan_with_rules(cwd, target, expansions, nullptr, &watch, native_triple);
  return watch;
}

std::expected<PlanInspection, std::string> inspect_project(
    const fs::path& cwd, std::string_view target, std::span<const RuleExpansion> expansions,
    std::string_view native_triple, ProjectPlan& resolved, std::optional<UnknownManifestField>& field,
    std::optional<ManifestParseEvidence>& syntax,
    std::optional<diagnostics::Message>& planning_error) {
  PlanInspection inspection{.target = std::string(target), .definition = {}, .facts = {},
                            .dependency_graph = DependencyGraphInspection{
                                .value_edges = std::vector<PlanValueDependencyEdge>{}}};
  auto& graph = *inspection.dependency_graph;
  try {
    auto plan = read_project(cwd, target, nullptr, &inspection, expansions, nullptr, native_triple, &field,
                             &syntax, &planning_error);
    if (!plan) return std::unexpected(std::move(plan.error()));
    resolved = std::move(*plan);
  } catch (const RuleDemand&) {
    // The unresolved fact was recorded where the planner first needed the rule.
    graph.complete = false;
  }
  const auto edge_order = [](const auto& edge) {
    return std::tie(edge.consumer, edge.location.line, edge.location.column, edge.usage,
                    edge.producer, edge.output, edge.binding);
  };
  std::ranges::sort(graph.edges, {}, edge_order);
  const auto value_edge_order = [](const auto& edge) {
    return std::tie(edge.consumer, edge.location.line, edge.location.column, edge.usage,
                    edge.producer, edge.export_name, edge.binding);
  };
  std::ranges::sort(*graph.value_edges, {}, value_edge_order);
  return inspection;
}

std::expected<std::variant<ProjectPlan, RuleDemand>, std::string> plan_with_rules(
    const fs::path& cwd, std::string_view target, std::span<const RuleExpansion> expansions,
    std::optional<Fp128>* definition, ProjectWatchState* watch, std::string_view native_triple,
    std::optional<UnknownManifestField>* diagnostic, std::optional<ManifestParseEvidence>* syntax,
    std::optional<diagnostics::Message>* planning_error) {
  using PlanResult = std::variant<ProjectPlan, RuleDemand>;
  WatchObservations observed;
  auto result = [&]() -> std::expected<PlanResult, std::string> {
    try {
      auto plan = read_project(cwd, target, watch ? &observed : nullptr, nullptr, expansions, definition,
                               native_triple, diagnostic, syntax, planning_error);
      if (!plan) return std::unexpected(std::move(plan.error()));
      return PlanResult(std::move(*plan));
    } catch (RuleDemand& demand) {
      return PlanResult(std::move(demand));
    }
  }();
  if (watch) {
    watch->paths.assign(observed.paths.begin(), observed.paths.end());
    watch->pending.reset();
    if (!result) watch->stamp = fingerprint(std::tie(observed.manifest, observed.values, result.error()));
    else if (const auto* plan = std::get_if<ProjectPlan>(&*result))
      watch->stamp = fingerprint(std::tie(observed.manifest, *plan));
    else {
      const auto& demand = std::get<RuleDemand>(*result);
      watch->stamp = fingerprint(std::tie(observed.manifest, observed.values, demand));
      watch->pending = demand;
    }
  }
  return result;
}

std::expected<RulePackageRef, std::string> capability_package(std::string_view package) {
  try {
    return resolve_capability_package(package, {});
  } catch (PlanningError& error) {
    return std::unexpected(std::move(error.message));
  }
}

std::expected<RulePackagePlan, std::string> plan_rule_package(
    const fs::path& cwd, const RulePackageRef& package, std::string_view sdk_header,
    const RuleToolchain& toolchain, std::vector<std::string>* failed_paths,
    RuleCompilerFingerprints* compiler_fingerprints, std::optional<UnknownManifestField>* diagnostic,
    std::optional<ManifestParseEvidence>* syntax, std::string_view requesting_rule) {
  std::error_code ec;
  const auto root = fs::absolute(cwd, ec).lexically_normal();
  if (ec) return std::unexpected(std::format("cannot resolve workspace directory: {}", ec.message()));
  WatchObservations observed;
  RuleCompilerFingerprints local_fingerprints;
  auto& fingerprints = compiler_fingerprints ? *compiler_fingerprints : local_fingerprints;
  std::optional<std::string> snapshot;
  std::string manifest_path;
  try {
    const auto lower = [&](const fs::path& directory, std::string_view target, std::string_view text,
                           std::span<const EmbeddedInput> inputs) {
      auto manifest = parse_manifest(text);
      if (!manifest) {
        const auto& error = manifest.error();
        if (syntax && !manifest_path.empty()) {
          auto context = std::format("while planning rule package '{}'", package.target);
          if (!requesting_rule.empty()) context += std::format(" required by rule '{}'", requesting_rule);
          syntax->emplace(ManifestParseEvidence{error, std::string(text), manifest_path,
                                                diagnostics::display_diagnostic_text(context)});
        }
        fail(error.range.location, error.message);
      }
      auto result = Planner(directory, *manifest, &observed, nullptr).package(
          target, sdk_header, root, toolchain, inputs, fingerprints);
      result.observed_paths.assign(observed.paths.begin(), observed.paths.end());
      return result;
    };
    if (package.kind == RulePackageRef::Kind::standard) {
      if (package.target != standard_package.target) fail({}, "unknown standard rule package");
      return lower(root, "rules", {standard_manifest, sizeof(standard_manifest) - 1}, standard_inputs);
    }
    if (package.kind == RulePackageRef::Kind::capabilities) {
      if (package.target != capabilities_package.target) fail({}, "unknown capabilities rule package");
      return lower(root, "rules", {capabilities_manifest, sizeof(capabilities_manifest) - 1}, capabilities_inputs);
    }
    const auto target = relative_path(package.target, {});
    const auto directory = root / target.parent_path();
    const auto path = directory / "build.ycxx";
    observed.paths.insert(path_text(path));
    (void)regular_file(path, {});
    auto text = read_file(path, {});
    if (diagnostic || syntax) manifest_path = path_text(path.lexically_relative(root));
    if (!diagnostic) return lower(directory, path_text(target.filename()), text, {});
    snapshot = std::move(text);
    return lower(directory, path_text(target.filename()), *snapshot, {});
  } catch (PlanningError& error) {
    if (failed_paths) failed_paths->assign(observed.paths.begin(), observed.paths.end());
    if (diagnostic && error.field)
      capture_field(diagnostic, error, std::move(snapshot), std::move(manifest_path),
                    std::format("while planning rule package '{}'", package.target));
    return std::unexpected(std::format("rule package '{}': {}", package.target, error.message));
  }
}

std::expected<RuleInputPlan, std::string> plan_rule_inputs(
    const fs::path& cwd, const RuleDemand& demand, std::span<const RuleExpansion> expansions,
    std::string_view native_triple, std::vector<std::string>* paths,
    std::optional<UnknownManifestField>* diagnostic, std::optional<diagnostics::Message>* planning_error) {
  if (paths) paths->clear();
  std::error_code ec;
  const auto root = fs::absolute(cwd, ec).lexically_normal();
  if (ec) return std::unexpected(std::format("cannot resolve workspace directory: {}", ec.message()));
  WatchObservations observed;
  std::expected<RuleInputPlan, std::string> result;
  std::string snapshot;
  try {
    auto* watch = paths ? &observed : nullptr;
    const auto manifest = read_workspace_manifest(root, watch, nullptr, nullptr,
                                                  (diagnostic || planning_error) ? &snapshot : nullptr);
    result = Planner(root, manifest, watch, nullptr, expansions, native_triple).planning_inputs(demand);
  } catch (PlanningError& error) {
    capture_planning_error(planning_error, error, snapshot);
    if (diagnostic && error.field)
      capture_field(diagnostic, error, std::move(snapshot), "build.ycxx",
                    std::format("while planning inputs for rule '{}'", demand.target));
    result = std::unexpected(std::move(error.message));
  } catch (const RuleDemand& producer) {
    result = std::unexpected(std::format("unresolved planning input producer '{}' for target '{}'",
                                        producer.target, demand.target));
  }
  if (paths) paths->assign(observed.paths.begin(), observed.paths.end());
  return result;
}

std::expected<std::variant<RuleWitnessPlan, RuleDemand>, std::string> plan_rule_witness(
    const fs::path& cwd, const RuleExpansion& expansion, std::span<const RuleExpansion> expansions,
    std::string_view native_triple, std::vector<std::string>* paths,
    std::optional<UnknownManifestField>* diagnostic, std::optional<diagnostics::Message>* planning_error) {
  if (paths) paths->clear();
  std::error_code ec;
  const auto root = fs::absolute(cwd, ec).lexically_normal();
  if (ec) return std::unexpected(std::format("cannot resolve workspace directory: {}", ec.message()));
  WatchObservations observed;
  using PlanResult = std::variant<RuleWitnessPlan, RuleDemand>;
  std::expected<PlanResult, std::string> result;
  std::string snapshot;
  try {
    auto* watch = paths ? &observed : nullptr;
    const auto manifest = read_workspace_manifest(root, watch, nullptr, nullptr,
                                                  (diagnostic || planning_error) ? &snapshot : nullptr);
    result = PlanResult(Planner(root, manifest, watch, nullptr, expansions, native_triple).witness(expansion));
  } catch (PlanningError& error) {
    capture_planning_error(planning_error, error, snapshot);
    auto context = std::format("while planning the witness for rule '{}'",
                               diagnostics::display_diagnostic_text(expansion.demand.target));
    if (error.expansion && planning_error && *planning_error)
      (*planning_error)->notes.push_back({context});
    if (diagnostic && error.field)
      capture_field(diagnostic, error, std::move(snapshot), "build.ycxx", std::move(context));
    result = std::unexpected(std::move(error.message));
  } catch (RuleDemand& demand) {
    result = PlanResult(std::move(demand));
  }
  if (paths) paths->assign(observed.paths.begin(), observed.paths.end());
  return result;
}

}  // namespace ycxx::build
