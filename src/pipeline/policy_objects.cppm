// Checked policy contracts in ordinary ELF and Mach-O objects.
module ycxx.pipeline:policy_objects;

import std;
import ycxx.ast;
import ycxx.diagnostics;
import ycxx.obj;
import :back;
import :front;
import :policies;

namespace ycxx::pipeline {

namespace {

constexpr std::string_view prefix = "__ycxx_policy.";
constexpr std::string_view coverage = "1.checked.";
constexpr std::string_view legacy_effect = "2.effect.";
constexpr std::size_t digest_size = 32;

struct RecordKind {
  std::string_view prefix;
  PolicyContractKind contract;
  bool provides;
};

constexpr RecordKind record_kinds[]{
    {"1.need.", PolicyContractKind::observation, false},
    {"1.have.", PolicyContractKind::observation, true},
    {"3.effect.need.", PolicyContractKind::effect, false},
    {"3.effect.have.", PolicyContractKind::effect, true},
    {"3.effect.trust.", PolicyContractKind::trusted_effect, false},
};

std::string_view description(PolicyContractKind kind) {
  if (kind == PolicyContractKind::observation) return "verified observation";
  if (kind == PolicyContractKind::effect) return "verified effect bound";
  return "trusted effect bound";
}

std::string display_contract_symbol(std::string_view symbol, obj::target target) {
  const auto quote = [](std::string_view name) {
    auto quoted = std::format("{:?}", name);
    if (!name.contains('\'')) {
      quoted.front() = '\'';
      quoted.back() = '\'';
    }
    return quoted;
  };
  const auto format = obj::is_elf(target) ? diagnostics::CxxSymbolFormat::elf : diagnostics::CxxSymbolFormat::macho;
  if (const auto decoded = diagnostics::demangle_cxx_symbol(symbol, format)) return quote(*decoded);
  return quote(symbol);
}

bool text_symbol(const obj::object& object, const obj::symbol& symbol) {
  if (!symbol.section || *symbol.section >= object.sections.size()) return false;
  const auto& section = object.sections[*symbol.section];
  return section.segment == "__TEXT" && section.name == "__text" && symbol.offset < section.size();
}

Message object_policy_error(std::string_view object, std::string_view code, std::string text,
                            std::vector<DiagnosticNote> notes = {}, std::string help = {},
                            std::string_view documentation = {}) {
  return {.offset = std::nullopt, .text = std::format("{}: {}", object, text), .where = "ycxx",
          .notes = std::move(notes), .code = std::string(code), .help = std::move(help),
          .documentation_url = std::string(documentation)};
}

constexpr std::string_view rebuild_checked_object = "recompile this object from source with -fcheck-policies";
constexpr std::string_view checked_effect_link_guide = "https://ycxx.org/guides/editors/#resolve-checked-link-effect-conflicts";

}  // namespace

std::optional<std::string> embed_policy_contracts(obj::object& object, const TuValue& compiled,
                                                  std::span<const PolicyContract> contracts) {
  if (std::ranges::any_of(object.symbols, [](const auto& s) { return s.name_view().starts_with(prefix); }))
    return "a symbol uses the reserved policy contract prefix";
  if (object.sections.empty()) object.add_section(obj::standard_section::text);

  std::map<ast::EntityId, const aarch64::Symbol*> names;
  std::map<std::string_view, std::pair<std::uint32_t, std::uint64_t>> functions;
  if (!contracts.empty()) {
    for (const auto& symbol : compiled.symbols) names.emplace(symbol.entity, &symbol);
    for (const auto& symbol : object.symbols)
      if (text_symbol(object, symbol))
        functions.emplace(symbol.name_view(), std::pair{*symbol.section, symbol.offset});
  }

  // Gather the records first. Appending symbols can invalidate views into existing names.
  std::vector<obj::symbol> metadata;
  for (const auto& contract : contracts) {
    // An omitted immediate definition has no native code to anchor its contracts.
    if (compiled.omitted_immediate_functions.contains(contract.function)) continue;
    const auto origin = names.find(contract.function);
    const auto target = names.find(contract.target);
    const auto kind = description(contract.kind);
    // The backend may eliminate the only use of a callee before it names symbols.
    if (target == names.end() && !contract.provides) continue;
    if (origin == names.end() || target == names.end()) return std::format("cannot name a {} contract", kind);
    const auto anchor = functions.find(origin->second->name);
    if (anchor == functions.end()) return std::format("cannot locate the code for a {} contract", kind);
    if (target->second->bind == obj::binding::local) {
      if (functions.contains(target->second->name)) continue;
      return std::format("a local function with a {} must be defined in its object", kind);
    }
    if (contract.unstable_effect_tag)
      return std::format("cannot export a {} for {}: effect tag '{}' has no stable cross-object identity",
                         kind, display_contract_symbol(target->second->name, object.arch), *contract.unstable_effect_tag);
    const auto record = std::ranges::find_if(record_kinds, [&](const RecordKind& record) {
      return record.contract == contract.kind && record.provides == contract.provides;
    });
    if (record == std::ranges::end(record_kinds)) return "unknown policy contract kind";
    metadata.push_back({std::format("{}{}{:016x}{:016x}.{}", prefix, record->prefix,
                                    contract.signature.hi, contract.signature.lo, target->second->name),
                        obj::binding::local, anchor->second.first, anchor->second.second});
  }
  metadata.push_back({std::format("{}{}{}", prefix, coverage, metadata.size()), obj::binding::local, 0, 0});
  object.symbols.append_range(std::move(metadata));
  return std::nullopt;
}

std::vector<Message> check_object_policies(std::span<const obj::object> objects, std::size_t ordinary_objects) {
  using Location = std::pair<std::uint32_t, std::uint64_t>;
  struct Record {
    std::size_t object;
    std::string_view name;
    std::string_view digest;
    Location at;
    PolicyContractKind kind;
    bool provides;
  };
  std::vector<Record> requirements;
  std::map<std::tuple<PolicyContractKind, std::size_t, std::string_view>, Record> guarantees;
  std::map<std::string_view, Record> trusted_effects;
  std::map<std::string_view, Record> verified_effects;
  std::map<std::string_view, std::vector<std::pair<std::size_t, const obj::symbol*>>> definitions;
  std::vector<Message> errors;
  for (std::size_t i = 0; i < objects.size(); ++i) {
    const auto& object = objects[i];
    const bool ordinary = i < ordinary_objects;
    std::optional<std::size_t> expected_records;
    std::size_t records = 0;
    bool has_legacy_effect = false;
    std::set<Location> functions;
    for (const auto& symbol : object.symbols) {
      if (symbol.name_view().starts_with(prefix) || !text_symbol(object, symbol)) continue;
      if (ordinary) functions.emplace(*symbol.section, symbol.offset);
      if (symbol.bind != obj::binding::local) definitions[symbol.name_view()].emplace_back(i, &symbol);
    }
    // Implicit runtime members participate in definition resolution without policy coverage.
    if (!ordinary) continue;
    for (const auto& symbol : object.symbols) {
      auto name = symbol.name_view();
      if (!name.starts_with(prefix)) continue;
      name.remove_prefix(prefix.size());
      auto malformed = [&](std::string why) {
        errors.push_back(object_policy_error(object.name, "policy.link.invalid_metadata",
            "invalid policy contract metadata", {{std::move(why)}}, std::string(rebuild_checked_object)));
      };
      if (symbol.bind != obj::binding::local || !symbol.defined() || symbol.weak ||
          *symbol.section >= object.sections.size()) {
        malformed("a policy record must be a local, non-weak definition in a valid section");
        continue;
      }
      if (name.starts_with(coverage)) {
        name.remove_prefix(coverage.size());
        std::size_t count = 0;
        const auto parsed = std::from_chars(name.data(), name.data() + name.size(), count);
        if (expected_records) malformed("the object contains more than one coverage record");
        else if (symbol.offset != 0 || parsed.ec != std::errc{} || parsed.ptr != name.data() + name.size())
          malformed("the coverage record must start at offset zero and encode a valid record count");
        else expected_records = count;
        continue;
      }
      // Earlier effect digests carry no evidence that their type identities are exportable.
      if (name.starts_with(legacy_effect)) {
        has_legacy_effect = true;
        ++records;
        continue;
      }
      const auto kind = std::ranges::find_if(record_kinds, [&](const RecordKind& kind) {
        return name.starts_with(kind.prefix);
      });
      if (kind == std::ranges::end(record_kinds)) {
        malformed("the object contains an unrecognized policy record kind");
        continue;
      }
      if (!functions.contains({*symbol.section, symbol.offset})) {
        malformed("a policy record does not point to the start of a function definition");
        continue;
      }
      name.remove_prefix(kind->prefix.size());
      const auto digest = name.substr(0, digest_size);
      if (name.size() <= digest_size + 1 || name[digest_size] != '.' ||
          digest.find_first_not_of("0123456789abcdef") != std::string_view::npos) {
        malformed("a contract record must contain a valid signature and a nonempty symbol name");
        continue;
      }
      const Record record{i, name.substr(digest_size + 1), digest, {*symbol.section, symbol.offset}, kind->contract,
                          kind->provides};
      ++records;
      if (record.kind == PolicyContractKind::trusted_effect) {
        const auto [prior, fresh] = trusted_effects.try_emplace(record.name, record);
        if (!fresh && prior->second.digest != record.digest)
          errors.push_back(object_policy_error(object.name, "policy.link.trusted_bound_conflict",
              std::format("conflicting trusted effect contracts for {}", display_contract_symbol(record.name, object.arch)),
              {{std::format("'{}' was compiled with a different function type or trusted effect bound",
                            objects[prior->second.object].name)},
               {"the function declaration, effects and per-call limits must agree across callers"}},
              "use the same function declaration and trusted effect contract in both callers, then rebuild with -fcheck-policies",
              checked_effect_link_guide));
        continue;
      }
      if (record.kind == PolicyContractKind::effect) verified_effects.try_emplace(record.name, record);
      if (record.provides) {
        if (!guarantees.try_emplace(std::tuple{record.kind, i, record.name}, record).second)
          malformed(std::format("the object records more than one {} guarantee for {}",
                                description(record.kind), display_contract_symbol(record.name, object.arch)));
      } else requirements.push_back(record);
    }
    if (has_legacy_effect)
      errors.push_back(object_policy_error(object.name, "policy.link.legacy_effect",
          "legacy checked effect metadata requires rebuilding",
          {{"these records do not establish a stable cross-object identity for the effect tags"}},
          "recompile this object from source with this version of ycxx and -fcheck-policies"));
    if (!expected_records)
      errors.push_back(object_policy_error(object.name, "policy.link.missing_coverage",
          "missing checked policy coverage",
          {{"every explicit object in a checked link must carry a coverage record, even if it has no contracts"}},
          std::string(rebuild_checked_object)));
    else if (*expected_records != records)
      errors.push_back(object_policy_error(object.name, "policy.link.incomplete_metadata",
          "incomplete checked policy metadata",
          {{std::format("expected {} contract record{}, found {}", *expected_records,
                        *expected_records == 1 ? "" : "s", records)}},
          std::string(rebuild_checked_object)));
  }
  for (const auto& [name, trusted] : trusted_effects) {
    if (const auto verified = verified_effects.find(name); verified != verified_effects.end()) {
      const auto& other = objects[verified->second.object].name;
      const auto verified_role = verified->second.provides
          ? std::format("'{}' records a verified effect guarantee for this function", other)
          : std::format("'{}' requires a definition checked against its effect bound", other);
      errors.push_back(object_policy_error(objects[trusted.object].name, "policy.link.trusted_verified_conflict",
          std::format("trusted effect bound for {} conflicts with a verified bound",
                      display_contract_symbol(name, objects[trusted.object].arch)),
          {{verified_role}, {"the trusted contract tells the caller to assume the bound without checking the definition"}},
          "use the same function declaration and verified effect contract in both inputs, then rebuild with -fcheck-policies",
          checked_effect_link_guide));
    }
  }
  for (const auto& call : requirements) {
    const auto kind = description(call.kind);
    const auto it = definitions.find(call.name);
    if (it == definitions.end() || it->second.size() != 1 || it->second.front().second->weak) {
      std::vector<DiagnosticNote> notes;
      if (it == definitions.end())
        notes.push_back({"no supplied object provides an externally visible function definition for this symbol"});
      else {
        for (const auto& [i, symbol] : it->second | std::views::take(4))
          notes.push_back({std::format("'{}' defines the symbol as {}",
                                      objects[i].name, symbol->weak ? "weak" : "strong")});
        if (it->second.size() > notes.size())
          notes.push_back({std::format("{} further definitions were found", it->second.size() - notes.size())});
      }
      errors.push_back(object_policy_error(objects[call.object].name, "policy.link.definition",
          std::format("{} {} requires one strong definition", kind,
                      display_contract_symbol(call.name, objects[call.object].arch)),
          std::move(notes), "link exactly one object that provides a strong definition with a matching checked contract"));
      continue;
    }
    const auto [owner, definition] = it->second.front();
    const auto proof = guarantees.find({call.kind, owner, call.name});
    const auto& provider = objects[owner].name;
    const auto headline = [&] {
      return std::format("{} {} has no matching guarantee in {}", kind,
                         display_contract_symbol(call.name, objects[call.object].arch), provider);
    };
    if (proof == guarantees.end())
      errors.push_back(object_policy_error(objects[call.object].name, "policy.link.missing_guarantee", headline(),
          {{std::format("'{}' defines the symbol without a guarantee of the required kind", provider)}},
          "verify the definition against the required contract and rebuild its object with -fcheck-policies"));
    else if (proof->second.at != Location{*definition->section, definition->offset})
      errors.push_back(object_policy_error(objects[call.object].name, "policy.link.detached_guarantee", headline(),
          {{std::format("the guarantee in '{}' points at a different function location", provider)}},
          std::format("recompile '{}' from source with -fcheck-policies", provider)));
    else if (proof->second.digest != call.digest)
      errors.push_back(object_policy_error(objects[call.object].name, "policy.link.contract_mismatch", headline(),
          {{std::format("the checked signature or contract in '{}' differs from the caller's requirement", provider)}},
          "use the same declaration and policy contract in both inputs and rebuild them"));
  }
  return errors;
}

}  // namespace ycxx::pipeline
