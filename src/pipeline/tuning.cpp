// Parsing, normalization and import of tuning profiles for the compiler pipeline.
module ycxx.pipeline;

import std;
import ycxx.ast;
import ycxx.hash;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.json;
import ycxx.json.schema;
import :tuning;

namespace ycxx::pipeline {
namespace {

using json::Array;
using json::Json;
using json::Object;
constexpr std::string_view graph_encoding = "ycxx.l2.graph.v1";

std::optional<Fp128> hex_fingerprint(std::string_view value) {
  if (value.size() != 32 || value.find_first_not_of("0123456789abcdef") != value.npos) return std::nullopt;
  Fp128 fp;
  std::from_chars(value.data(), value.data() + 16, fp.hi, 16);
  std::from_chars(value.data() + 16, value.data() + 32, fp.lo, 16);
  return fp;
}

bool fields(const Json& value, std::initializer_list<std::string_view> required,
            std::initializer_list<std::string_view> optional = {}) {
  const auto* object = value.object();
  if (!object || !std::ranges::all_of(required, [&](auto key) { return value[key] != nullptr; }))
    return false;
  return std::ranges::all_of(*object, [&](const auto& entry) {
    return std::ranges::contains(required, entry.first) || std::ranges::contains(optional, entry.first);
  });
}

std::string_view string(const Json* v) { return v && v->string() ? *v->string() : std::string_view{}; }

bool integer(const Json& v, double lo, double hi) {
  const auto* n = v.number();
  return n && *n >= lo && *n <= hi && std::floor(*n) == *n;
}

bool identifier(std::string_view id, std::size_t max_length = 96) {
  return !id.empty() && id.size() <= max_length &&
         id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == id.npos;
}

std::optional<l2::Type> l2_type(const Json& value) {
  const auto name = string(&value);
  template for (constexpr auto e : std::define_static_array(std::meta::enumerators_of(^^l2::Type))) {
    if (l2::name_of([:e:]) == name) return [:e:];
  }
  return {};
}

std::string block_name(std::size_t i) { return std::format("b{}", i); }
std::string value_name(std::size_t i) { return std::format("v{}", i); }
using Names = std::map<std::string, std::string, std::less<>>;

// Replace a definition with its canonical name. Definitions are collected before resolving edges
// because a branch may target a later block, and an edge may pass a terminator's own result.
bool define(Json& value, Names& names, std::string canonical) {
  if (!identifier(string(&value))) return false;
  if (!names.emplace(*value.string(), canonical).second) return false;
  value = Json(std::move(canonical));
  return true;
}

bool use(Json& value, const Names& names) {
  const auto it = names.find(string(&value));
  if (it == names.end()) return false;
  value = Json(it->second);
  return true;
}

Json& member(Json& value, std::string_view key) {
  return std::ranges::find(std::get<Object>(value.v), key, &Object::value_type::first)->second;
}

bool arity(l2::List<l2::Arg, 4> signature, std::size_t size) {
  const auto args = signature.view();
  if (!args.empty() && args.back() == l2::Arg::values) return size >= args.size() - 1;
  return size == args.size();
}

// The JSON has already been checked for shapes, names and reference bounds. Reconstruct
// an L2 body for the same type/control-flow verification that compiler-owned IR uses.
std::expected<void, std::string> verify_capture(const Json& graph) {
  auto index = [](const Json& name) {
    const auto text = string(&name);
    std::uint32_t value = 0;
    std::from_chars(text.data() + 1, text.data() + text.size(), value);
    return value;
  };
  const auto operands = [&](const Json& values) {
    return *values.array() | std::views::transform([&](const Json& item) { return ir::ValueId(index(item)); })
           | std::ranges::to<std::vector>();
  };
  auto types = [](const Json& definitions) {
    return *definitions.array() | std::views::transform([](const Json& item) { return *l2_type(*item["type"]); })
           | std::ranges::to<std::vector>();
  };
  l2::Builder builder;
  const auto emit = [&](const Json& node) {
    const auto op = std::ranges::find(l2::op_table, string(node["op"]), &l2::OpInfo::name);
    const auto results = types(*node["results"]);
    const auto inputs = operands(*node["inputs"]);
    std::vector<std::uint64_t> immediates;
    if (const auto* values = (*node["attrs"])["immediates"]) {
      for (const auto& item : *values->array()) {
        const auto text = string(&item);
        std::uint64_t bits = 0;
        if (text.size() == 16) std::from_chars(text.data(), text.data() + text.size(), bits, 16);
        // Alias fingerprints are only compared in JSON. Their runtime handles are immaterial to verification.
        immediates.push_back(bits);
      }
    }
    ir::Flags flags = 0;
    for (const auto& flag : *node["flags"]->array()) flags |= ir::bit(*ir::named<ir::Flag>(string(&flag)));
    std::vector<l2::Builder::SuccArgs> successors;
    if (const auto* edges = node["successors"])
      for (const auto& edge : *edges->array())
        successors.push_back({ir::BlockId(index(*edge["block"])), operands(*edge["args"])});
    builder.emit(static_cast<l2::Op>(op - l2::op_table.begin()), results, inputs, immediates, flags, successors);
  };
  for (const auto& block : *graph["blocks"]->array()) {
    builder.begin_block(types(*block["args"]));
    for (const auto& node : *block["nodes"]->array()) emit(node);
    emit(*block["terminator"]);
  }
  auto verified = builder.finish(*graph["resultTypes"]->array()
      | std::views::transform([](const Json& item) { return *l2_type(item); }) | std::ranges::to<std::vector>());
  verified.indirect_result = static_cast<std::uint32_t>(*graph["indirectResult"]->number());
  for (const auto& chain : *graph["handlerChains"]->array())
    verified.handler_chains.push_back(*chain.array() | std::views::transform([](const Json& item) {
      return static_cast<std::int32_t>(*item.number());
    }) | std::ranges::to<std::vector>());
  verified.type_table.assign(graph["typeTable"]->array()->size(), ir::EntityId::none);
  return l2::verify(verified);
}

std::expected<std::string, TuningError> normalize_graph(Json graph) {
  const auto error = [](std::string message, std::string pointer, const Json& item) {
    return std::unexpected(TuningError{std::move(message), std::move(pointer), {{item.source.begin, item.source.end}}});
  };
  const auto bad = error("invalid L2 graph", {}, graph);
  if (!fields(graph, {"encoding", "resultTypes", "indirectResult", "handlerChains", "typeTable", "blocks"}) ||
      string(graph["encoding"]) != graph_encoding || !graph["resultTypes"]->array() ||
      !std::ranges::all_of(*graph["resultTypes"]->array(), [](const Json& item) { return l2_type(item).has_value(); }) ||
      !integer(*graph["indirectResult"], 0, std::numeric_limits<std::uint32_t>::max()) || !graph["handlerChains"]->array() ||
      !graph["typeTable"]->array() || !graph["blocks"]->array() || graph["blocks"]->array()->empty())
    return bad;
  for (const auto& chain : *graph["handlerChains"]->array())
    if (!chain.array() || !std::ranges::all_of(*chain.array(), [](const auto& filter) {
          return integer(filter, std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max());
        })) return bad;
  if (!std::ranges::all_of(*graph["typeTable"]->array(), &Json::is_null)) return bad;
  if (const auto index = static_cast<std::uint32_t>(*graph["indirectResult"]->number()); index != 0) {
    const auto* args = (*graph["blocks"]->array())[0]["args"];
    const auto* entry = args ? args->array() : nullptr;
    if (!entry || index >= entry->size() || string((*entry)[index]["type"]) != "ptr")
      return error("the indirect result must name a pointer parameter of the entry block",
                   "/indirectResult", *graph["indirectResult"]);
  }

  Names blocks, values;
  std::vector<std::pair<Json*, std::string>> nodes;
  auto definitions = [&](Json& list) {
    if (!list.array()) return false;
    for (auto& value : std::get<Array>(list.v))
      if (!fields(value, {"id", "type"}) || !l2_type(*value["type"]) ||
          !define(member(value, "id"), values, value_name(values.size()))) return false;
    return true;
  };
  auto node = [&](Json& value, bool terminator, std::string path) {
    const auto op = string(value["op"]);
    const auto op_info = std::ranges::find(l2::op_table, op, &l2::OpInfo::name);
    if (!fields(value, {"op", "inputs", "results", "flags", "attrs"}, {"successors"}) ||
        op_info == l2::op_table.end() || (op_info->spec.cls == ir::NodeClass::control) != terminator ||
        !value["inputs"]->array() || !value["results"]->array() || !value["flags"]->array() ||
        !fields(*value["attrs"], {}, {"immediates"}) ||
        (terminator ? !value["successors"] || !value["successors"]->array() : value["successors"] != nullptr))
      return false;
    const auto& spec = op_info->spec;
    if (!arity(spec.in, value["inputs"]->array()->size()) || !arity(spec.out, value["results"]->array()->size()))
      return false;
    if (terminator) {
      const auto count = value["successors"]->array()->size();
      if (count != spec.succ) return false;
    }
    std::set<std::string_view> names;
    for (const auto& flag : *value["flags"]->array()) {
      const auto name = string(&flag);
      const auto flag_kind = ir::named<ir::Flag>(name);
      if (!flag_kind || !(op_info->spec.flags & ir::bit(*flag_kind)) || !names.insert(name).second) return false;
    }
    std::ranges::sort(std::get<Array>(member(value, "flags").v), {}, [](const Json& flag) { return string(&flag); });
    const auto* imm = (*value["attrs"])["immediates"];
    const auto kinds = op_info->spec.imm.view();
    if (kinds.empty() ? imm != nullptr : !imm || !imm->array() || imm->array()->size() != kinds.size())
      return false;
    if (imm)
      for (std::size_t i = 0; i < kinds.size(); ++i) {
        const auto& immediate = (*imm->array())[i];
        const auto bits = string(&immediate);
        if (kinds[i] == l2::Imm::entity || bits.empty() ||
            bits.find_first_not_of("0123456789abcdef") != bits.npos ||
            (kinds[i] == l2::Imm::alias ? bits.size() != 32 : bits.size() != 16))
          return false;
      }
    nodes.emplace_back(&value, std::move(path));
    return definitions(member(value, "results"));
  };
  for (auto& block : std::get<Array>(member(graph, "blocks").v)) {
    const auto path = std::format("/blocks/{}", blocks.size());
    if (!fields(block, {"id", "args", "nodes", "terminator"}) || !block["nodes"]->array())
      return error("invalid L2 block", path, block);
    if (!define(member(block, "id"), blocks, block_name(blocks.size())))
      return error("duplicate block ID", path + "/id", *block["id"]);
    if (!definitions(member(block, "args"))) return error("duplicate value ID", path + "/args", *block["args"]);
    std::size_t i = 0;
    for (auto& value : std::get<Array>(member(block, "nodes").v)) {
      const auto node_path = std::format("{}/nodes/{}", path, i++);
      if (!node(value, false, node_path)) return error("invalid L2 instruction", node_path, value);
    }
    if (!node(member(block, "terminator"), true, path + "/terminator"))
      return error("invalid L2 terminator", path + "/terminator", *block["terminator"]);
  }
  auto operands = [&](Json& list, const std::string& path) -> std::expected<void, TuningError> {
    std::size_t i = 0;
    for (auto& value : std::get<Array>(list.v)) {
      if (!use(value, values)) return error(std::format("unknown graph value '{}'", string(&value)),
                                           std::format("{}/{}", path, i), value);
      ++i;
    }
    return {};
  };
  for (auto& [value, path] : nodes) {
    if (auto ok = operands(member(*value, "inputs"), path + "/inputs"); !ok) return std::unexpected(ok.error());
    if (!(*value)["successors"]) continue;
    std::size_t i = 0;
    for (auto& edge : std::get<Array>(member(*value, "successors").v)) {
      const auto edge_path = std::format("{}/successors/{}", path, i++);
      if (!fields(edge, {"block", "args"})) return error("invalid successor edge", edge_path, edge);
      auto& block = member(edge, "block");
      if (!use(block, blocks)) return error(std::format("unknown successor block '{}'", string(&block)),
                                            edge_path + "/block", block);
      if (auto ok = operands(member(edge, "args"), edge_path + "/args"); !ok) return std::unexpected(ok.error());
    }
  }

  if (auto verified = verify_capture(graph); !verified) {
    const auto message = std::format("invalid L2 graph: {}", verified.error());
    const std::string_view detail = verified.error();
    if (detail.starts_with("node ")) {
      std::size_t index = 0;
      const auto parsed = std::from_chars(detail.data() + 5, detail.data() + detail.size(), index);
      if (parsed.ec == std::errc{} && index < nodes.size())
        return error(message, nodes[index].second, *nodes[index].first);
    }
    return error(message, {}, graph);
  }
  json::canonicalize(graph);
  return json::dump(graph);
}

}  // namespace

TuningId TuningStore::add(std::vector<TuningRule> rules) {
  if (rules.empty()) return {};
  std::ranges::sort(rules, {}, &TuningRule::id);
  std::lock_guard lock(mutex_);
  const auto [it, fresh] = profiles_.try_emplace(std::move(rules), TuningId{std::uint32_t(by_id_.size() + 1)});
  if (fresh) by_id_.push_back(&it->first);
  return it->second;
}

const std::vector<TuningRule>& TuningStore::at(TuningId id) const {
  std::lock_guard lock(mutex_);
  return *by_id_.at(id.n - 1);
}

std::expected<std::vector<TuningProfileRule>, TuningError> parse_tuning_profile(std::string_view text) {
  auto profile = json::parse_strict(text);
  if (!profile) {
    auto& error = profile.error();
    return std::unexpected(TuningError{std::move(error.message), {}, {{error.range.begin, error.range.end}}});
  }

  static constexpr char schema_text[] = {
#embed "../../docs/design/tuning-profile.schema.json"
  };
  static const auto schema = json::parse_strict(std::string_view(schema_text, sizeof schema_text));
  if (!schema) return std::unexpected(TuningError{"invalid embedded tuning profile schema"});
  if (auto valid = json::validate(*profile, *schema); !valid) {
    auto& error = valid.error();
    if (error.invalid_schema)
      return std::unexpected(TuningError{std::string("invalid embedded tuning profile schema: ") + error.message});
    return std::unexpected(TuningError{std::move(error.message), std::move(error.pointer),
                                       {{error.range.begin, error.range.end}}});
  }

  std::set<std::string> ids;
  std::vector<TuningProfileRule> out;
  for (const auto& value : *(*profile)["rules"]->array()) {
    const auto& id = *value["id"]->string();
    const auto base = std::format("/rules/{}", out.size());
    const auto error = [&](std::string message, std::string_view field, const Json& item) {
      return std::unexpected(TuningError{std::move(message), base + std::string(field),
                                         {{item.source.begin, item.source.end}}});
    };
    if (!ids.insert(id).second)
      return error(std::format("duplicate tuning rule ID '{}'", id), "/id", *value["id"]);
    const auto& requirements = *value["requires"];
    const auto compiler = hex_fingerprint(string(requirements["compilerBuild"]));
    if (!compiler)
      return error("expected a 32-digit lowercase hexadecimal compiler fingerprint", "/requires/compilerBuild",
                   *requirements["compilerBuild"]);
    const auto& match = *value["match"];
    const auto& action = *value["action"];
    const auto contract = std::ranges::find_if(tuning_contracts, [&](const auto& candidate) {
      return candidate.decision == string(value["decision"]) && candidate.strategy_name == string(action["strategy"]) &&
             candidate.phase == string(value["phase"]) && candidate.input == string(value["input"]) &&
             candidate.action == string(action["kind"]) &&
             optimization_mode_name(candidate.baseline) == string(requirements["baseline"]);
    });
    if (contract == tuning_contracts.end())
      return error("no compiler contract for this tuning rule", "/decision", *value["decision"]);
    TuningProfileRule entry{*compiler, TuningRule{id, {}, {}}, {}};
    for (const auto& target : *requirements["targets"]->array()) entry.targets.push_back(*target.string());
    std::ranges::sort(entry.targets);
    entry.rule.contract = static_cast<std::size_t>(contract - tuning_contracts.begin());
    if (const auto* evidence = value["evidence"]) entry.evidence = *evidence->string();
    if (string(match["kind"]) == "exact-graph") {
      const auto& input_graph = *match["graph"];
      auto graph = normalize_graph(input_graph);
      if (!graph) {
        graph.error().pointer = base + "/match/graph" + graph.error().pointer;
        return std::unexpected(std::move(graph.error()));
      }
      entry.rule.fingerprint = fingerprint128(std::string_view(*graph));
      entry.rule.graph = std::move(*graph);
    } else if (string(match["kind"]) == "l2-block-pattern") {
      for (const auto& node : *match["nodes"]->array()) {
        const auto path = std::format("/match/nodes/{}", entry.rule.pattern.size());
        const auto op = std::ranges::find(l2::op_table, string(node["op"]), &l2::OpInfo::name);
        if (op == l2::op_table.end() || op->spec.cls == ir::NodeClass::control)
          return error("expected an L2 instruction opcode", path + "/op", *node["op"]);
        auto& item = entry.rule.pattern.emplace_back();
        item.op = static_cast<l2::Op>(op - l2::op_table.begin());
        if (const auto* result = node["resultType"]) {
          if (op->spec.out.view().empty())
            return error("this instruction produces no results", path + "/resultType", *result);
          item.result_type = l2_type(*result);
          if (!item.result_type) return error("unknown L2 result type", path + "/resultType", *result);
        }
        if (const auto* inputs = node["inputs"]) {
          if (!arity(op->spec.in, inputs->array()->size()))
            return error("operand count does not match the instruction signature", path + "/inputs", *inputs);
          auto& names = item.inputs.emplace();
          for (const auto& input : *inputs->array())
            names.push_back(input.is_null() ? std::nullopt : std::optional(*input.string()));
        }
      }
    } else {
      return error("unsupported matcher for this tuning decision", "/match/kind", *match["kind"]);
    }
    out.push_back(std::move(entry));
  }
  return out;
}

namespace {

using Bindings = std::map<std::string_view, ir::ValueId, std::less<>>;

PatternMatch match_block(const l2::Function& f, std::span<const TuningPatternNode> pattern,
                         std::uint32_t first, std::uint32_t last, Bindings& bindings, std::uint32_t& budget) {
  if (pattern.empty()) return PatternMatch::matched;
  const auto& step = pattern.front();
  for (auto index = first; index < last; ++index) {
    if (!budget) return PatternMatch::budget_exhausted;
    --budget;
    const auto id = ir::NodeId(index);
    const auto& node = f.node(id);
    if (node.op != step.op) continue;
    if (step.result_type && (!node.nres || f.type(f.result(id)) != *step.result_type)) continue;
    const auto inputs = f.operands_of(id);
    if (step.inputs && step.inputs->size() != inputs.size()) continue;
    std::array<std::string_view, 8> added;
    std::size_t count = 0;
    bool compatible = true;
    if (step.inputs) {
      for (std::size_t i = 0; i < inputs.size(); ++i) {
        if (!(*step.inputs)[i]) continue;
        const std::string_view name = *(*step.inputs)[i];
        const auto [it, inserted] = bindings.try_emplace(name, inputs[i]);
        if (inserted) added[count++] = name;
        else if (it->second != inputs[i]) {
          compatible = false;
          break;
        }
      }
    }
    const auto result = compatible
        ? match_block(f, pattern.subspan(1), index + 1, last, bindings, budget)
        : PatternMatch::miss;
    if (result != PatternMatch::miss) return result;
    while (count) bindings.erase(added[--count]);
  }
  return PatternMatch::miss;
}

void print_graph(std::string& out, const Json& graph) {
  auto print_list = [&](const Json& list, auto print) {
    bool first = true;
    for (const auto& item : *list.array()) {
      if (!std::exchange(first, false)) out += ", ";
      print(item);
    }
  };
  auto value = [&](const Json& item) {
    out += std::format("%{}: {}", string(item["id"]), string(item["type"]));
  };
  auto operand = [&](const Json& item) { out += std::format("%{}", string(&item)); };
  out += "    Returns (";
  print_list(*graph["resultTypes"], [&](const Json& item) { out += string(&item); });
  out += ")\n";
  if (const auto indirect = *graph["indirectResult"]->number())
    out += std::format("    Indirect result parameter {}\n", indirect);
  if (!graph["handlerChains"]->array()->empty())
    out += "    Unwind chains " + json::dump(*graph["handlerChains"]) + '\n';
  auto print_node = [&](const Json& node) {
    out += "      ";
    if (!node["results"]->array()->empty()) {
      print_list(*node["results"], value);
      out += " = ";
    }
    out += string(node["op"]);
    if (!node["inputs"]->array()->empty()) {
      out += ' ';
      print_list(*node["inputs"], operand);
    }
    for (const auto& flag : *node["flags"]->array()) out += std::format(" [{}]", string(&flag));
    if (auto immediates = (*node["attrs"])["immediates"]) {
      out += " {";
      print_list(*immediates, [&](const Json& item) { out += std::format("0x{}", string(&item)); });
      out += '}';
    }
    if (auto edges = node["successors"]; edges && !edges->array()->empty()) {
      out += " -> ";
      print_list(*edges, [&](const Json& edge) {
        out += std::format("^{}(", string(edge["block"]));
        print_list(*edge["args"], operand);
        out += ')';
      });
    }
    out += '\n';
  };
  for (const auto& block : *graph["blocks"]->array()) {
    out += std::format("    ^{}(", string(block["id"]));
    print_list(*block["args"], value);
    out += ")\n";
    for (const auto& node : *block["nodes"]->array()) print_node(node);
    print_node(*block["terminator"]);
  }
}

}  // namespace

PatternMatch match_tuning_pattern(const l2::Function& f, std::span<const TuningPatternNode> pattern,
                                  std::uint32_t& budget) {
  Bindings bindings;
  for (const auto& block : f.blocks) {
    const auto result = match_block(f, pattern, block.node0, block.node0 + block.nnodes, bindings, budget);
    if (result != PatternMatch::miss) return result;
  }
  return PatternMatch::miss;
}

std::string describe_tuning_profile(std::span<const TuningProfileRule> rules, bool json_format) {
  Array formatted;
  std::string out;
  for (const auto& entry : rules) {
    const auto& rule = entry.rule;
    const auto& contract = tuning_contracts[rule.contract];
    const auto baseline = optimization_mode_name(contract.baseline);
    const auto build = std::format("{:016x}{:016x}", entry.compiler.hi, entry.compiler.lo);
    const auto kind = rule.exact() ? "exact-graph" : "l2-block-pattern";
    if (!json_format) {
      if (!out.empty()) out += '\n';
      out += std::format("Rule {}\n  Decision  {}\n  Phase     {} ({})\n  Action    {} · {}\n  Targets   ",
                         rule.id, contract.decision, contract.phase, contract.input, contract.action, contract.strategy_name);
      for (const auto& target : entry.targets) {
        if (&target != &entry.targets.front()) out += ", ";
        out += target;
      }
      out += std::format(" ({})\n  Compiler  {}\n", baseline, build);
      if (entry.evidence) out += std::format("  Evidence  {:?}\n", *entry.evidence);
      if (rule.exact()) {
        out += "  Match     exact captured L2 graph\n";
        if (auto graph = json::parse_strict(rule.graph)) print_graph(out, *graph);
      } else {
        out += "  Match     instructions in order within one L2 block\n";
        for (const auto& node : rule.pattern) {
          out += std::format("    {}", l2::info(node.op).name);
          if (node.inputs) {
            out += '(';
            bool first = true;
            for (const auto& binding : *node.inputs) {
              if (!std::exchange(first, false)) out += ", ";
              out += binding ? "$" + *binding : "_";
            }
            out += ')';
          }
          if (node.result_type) out += std::format(" -> {}", l2::name_of(*node.result_type));
          out += '\n';
        }
      }
      continue;
    }

    Object match{{"kind", kind}};
    if (rule.exact()) {
      if (auto graph = json::parse_strict(rule.graph)) match.emplace_back("graph", std::move(*graph));
    } else {
      Array nodes;
      for (const auto& node : rule.pattern) {
        Object item{{"op", std::string(l2::info(node.op).name)}};
        if (node.result_type) item.emplace_back("resultType", std::string(l2::name_of(*node.result_type)));
        if (node.inputs) {
          Array inputs;
          for (const auto& binding : *node.inputs) inputs.push_back(binding ? Json(*binding) : Json(nullptr));
          item.emplace_back("inputs", std::move(inputs));
        }
        nodes.emplace_back(std::move(item));
      }
      match.emplace_back("nodes", std::move(nodes));
    }
    Object row{{"id", rule.id},
               {"requires", Object{{"compilerBuild", build}, {"targets", json::to_json(entry.targets)},
                                   {"baseline", std::string(baseline)}}},
               {"phase", std::string(contract.phase)}, {"input", std::string(contract.input)},
               {"decision", std::string(contract.decision)},
               {"match", std::move(match)},
               {"action", Object{{"kind", std::string(contract.action)}, {"strategy", std::string(contract.strategy_name)}}}};
    if (entry.evidence) row.emplace_back("evidence", *entry.evidence);
    formatted.emplace_back(std::move(row));
  }
  if (json_format) return json::dump(Object{{"format", "ycxx.tuning"}, {"version", 1}, {"rules", std::move(formatted)}}) + '\n';
  return out;
}

std::expected<std::string, std::string> summarize_tuning_trace(std::istream& trace, bool json_format) {
  struct Counts {
    std::uint32_t applied = 0, rejected = 0, ambiguous = 0, shadowed = 0, exhausted = 0;
    std::map<std::string, std::uint32_t> loads;
  };
  struct RuleCounts {
    Counts all;
    std::map<std::string, Counts> by_target;
  };
  std::map<std::string, RuleCounts> rules;
  const auto record = [&](std::string_view id, std::string_view target, auto update) {
    auto& count = rules[std::string(id)];
    update(count.all);
    if (!target.empty()) update(count.by_target[std::string(target)]);
  };
  std::map<std::string, std::uint32_t> profile_statuses;
  std::uint32_t decisions = 0, no_match = 0;
  std::string line;
  std::size_t position = 0;
  while (std::getline(trace, line)) {
    ++position;
    if (line.find_first_not_of(" \t\r") == line.npos) continue;
    const auto event = json::parse_strict(line);
    if (!event) return std::unexpected(std::format("invalid JSON engine trace at line {}", position));
    const auto kind = string((*event)["kind"]);
    if (kind != "CompilerTuning" && kind != "TuningDecision") continue;
    auto value = string((*event)["value"]);
    if (kind == "CompilerTuning") {
      constexpr std::string_view prefix = " profile=";
      const auto field = value.find(prefix);
      if (field != value.npos) {
        auto status = value.substr(field + prefix.size());
        status = status.substr(0, status.find_first_of(" \n"));
        if (identifier(status)) ++profile_statuses[std::string(status)];
      }
    }
    const auto marker = kind == "CompilerTuning" ? "\ntuning_loads=" : "\ntuning_result=";
    const auto at = value.find(marker);
    if (at == value.npos) continue;
    value.remove_prefix(at + std::string_view(marker).size());
    const auto data = json::parse_strict(value.substr(0, value.find('\n')));
    const auto bad = std::unexpected(std::format("invalid tuning trace payload at line {}", position));
    if (!data) return bad;
    const auto target = kind == "CompilerTuning" ? string((*event)["key"]) : string((*data)["target"]);
    if (!target.empty() && !identifier(target, 128)) return bad;
    const auto read_rules = [&](const Json* items, auto note) {
      if (!items || !items->array()) return false;
      for (const auto& item : *items->array()) {
        const auto id = string(&item);
        if (!identifier(id)) return false;
        record(id, target, note);
      }
      return true;
    };
    if (kind == "CompilerTuning") {
      if (!data->array()) return bad;
      for (const auto& item : *data->array()) {
        const auto id = string(item["id"]);
        const auto status = string(item["status"]);
        if (!identifier(id) || !identifier(status)) return bad;
        record(id, target, [&](Counts& count) { ++count.loads[std::string(status)]; });
      }
      continue;
    }
    ++decisions;
    const auto outcome = string((*data)["outcome"]);
    if (outcome == "no_match") ++no_match;
    else if (outcome != "applied" && outcome != "rejected" && outcome != "ambiguous") return bad;
    if (!read_rules((*data)["rules"], [&](Counts& count) {
          if (outcome == "applied") ++count.applied;
          else if (outcome == "rejected") ++count.rejected;
          else if (outcome == "ambiguous") ++count.ambiguous;
        }) || !read_rules((*data)["shadowed"], [](Counts& count) { ++count.shadowed; }) ||
        !read_rules((*data)["budgetExhausted"], [](Counts& count) { ++count.exhausted; }))
      return bad;
  }
  if (trace.bad()) return std::unexpected("could not read engine trace");
  if (json_format) {
    const auto counters = [](const Counts& count) {
      Object loads;
      for (const auto& [status, total] : count.loads) loads.emplace_back(status, total);
      return Object{{"applied", count.applied}, {"rejected", count.rejected},
                    {"ambiguous", count.ambiguous}, {"shadowed", count.shadowed},
                    {"budgetExhausted", count.exhausted}, {"loadStatuses", std::move(loads)}};
    };
    Array totals;
    Object statuses;
    for (const auto& [status, count] : profile_statuses) statuses.emplace_back(status, count);
    for (const auto& [id, count] : rules) {
      auto entry = counters(count.all);
      entry.emplace_back("id", id);
      Object targets;
      for (const auto& [target, current] : count.by_target) targets.emplace_back(target, counters(current));
      entry.emplace_back("byTarget", std::move(targets));
      totals.emplace_back(std::move(entry));
    }
    return json::dump(Object{{"decisions", decisions}, {"noMatch", no_match}, {"profileStatuses", std::move(statuses)},
                             {"rules", std::move(totals)}}) + '\n';
  }
  std::string out = std::format("{} tuning decision(s) observed, {} without a match\n", decisions, no_match);
  for (const auto& [status, count] : profile_statuses)
    out += std::format("  Profile {}  {} request(s)\n", status, count);
  const auto print_counts = [&](const Counts& count) {
    out += std::format("  applied {}  rejected {}  ambiguous {}  shadowed {}  budget exhausted {}",
                       count.applied, count.rejected, count.ambiguous, count.shadowed, count.exhausted);
    for (const auto& [status, total] : count.loads) out += std::format("  {} {}", status, total);
    out += '\n';
  };
  for (const auto& [id, count] : rules) {
    out += "  " + id;
    print_counts(count.all);
    if (count.by_target.size() > 1)
      for (const auto& [target, current] : count.by_target) {
        out += "    " + target;
        print_counts(current);
      }
  }
  return out;
}

std::string capture_tuning_graph(const l2::Function& f, const ast::Interners& interners) {
  auto value = [&](ir::ValueId id) {
    return Json(Object{{"id", value_name(ir::raw(id))}, {"type", std::string(l2::name_of(f.type(id)))}});
  };
  auto operands = [](std::span<const ir::ValueId> ids) {
    Array out;
    for (auto id : ids) out.emplace_back(value_name(ir::raw(id)));
    return out;
  };
  Array result_types, chains, type_table, blocks;
  for (auto result : f.results) result_types.emplace_back(std::string(l2::name_of(result)));
  for (const auto& chain : f.handler_chains) {
    Array filters;
    for (auto filter : chain) filters.emplace_back(filter);
    chains.emplace_back(std::move(filters));
  }
  for (auto entry : f.type_table) {
    if (entry != ir::EntityId::none) return {};
    type_table.emplace_back(nullptr);
  }
  for (auto b : f.block_ids()) {
    Array args, nodes;
    Json terminator;
    for (auto p : f.params_of(b)) args.push_back(value(p));
    for (auto n : f.nodes_of(b)) {
      const auto& node = f.node(n);
      Array flags, results, immediates;
      template for (constexpr auto e : std::define_static_array(std::meta::enumerators_of(^^ir::Flag))) {
        constexpr auto flag = [:e:];
        if (node.flags & ir::bit(flag)) flags.emplace_back(std::string(ir::name_of(flag)));
      }
      std::ranges::sort(flags, {}, [](const Json& flag) { return string(&flag); });
      for (std::uint32_t i = 0; i < node.nres; ++i) results.push_back(value(f.result(n, i)));
      const auto kinds = l2::spec_of(node.op).imm.view();
      const auto words = f.imms_of(n);
      for (std::size_t i = 0; i < words.size(); ++i) {
        if (kinds[i] == l2::Imm::entity) return {};
        if (kinds[i] == l2::Imm::alias) {
          const auto type = l2::alias_type(words[i]);
          const auto alias = type ? interners.types.fp(*type) : Fp128{};
          immediates.emplace_back(std::format("{:016x}{:016x}", alias.hi, alias.lo));
        } else {
          immediates.emplace_back(std::format("{:016x}", words[i]));
        }
      }
      Object attrs;
      if (!immediates.empty()) attrs.emplace_back("immediates", Json(std::move(immediates)));
      Object entry{{"op", std::string(l2::info(node.op).name)}, {"inputs", operands(f.operands_of(n))},
                   {"results", std::move(results)}, {"flags", std::move(flags)}, {"attrs", std::move(attrs)}};
      if (l2::is_terminator(node.op)) {
        Array successors;
        for (const auto& edge : f.succs_of(n))
          successors.emplace_back(Object{{"block", block_name(ir::raw(edge.target))}, {"args", operands(f.args_of(edge))}});
        entry.emplace_back("successors", Json(std::move(successors)));
        terminator = Json(std::move(entry));
      } else {
        nodes.emplace_back(std::move(entry));
      }
    }
    blocks.emplace_back(Object{{"id", block_name(ir::raw(b))}, {"args", std::move(args)}, {"nodes", std::move(nodes)},
                               {"terminator", std::move(terminator)}});
  }
  Json graph(Object{{"encoding", std::string(graph_encoding)}, {"resultTypes", std::move(result_types)},
                    {"indirectResult", f.indirect_result}, {"handlerChains", std::move(chains)},
                    {"typeTable", std::move(type_table)}, {"blocks", std::move(blocks)}});
  json::canonicalize(graph);
  return json::dump(graph);
}

}  // namespace ycxx::pipeline
