import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.trace;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
namespace trace = ycxx::trace;
using ycxx::unit::check;

namespace {

constexpr pl::TuId tu{0};
constexpr std::string_view header_path = "/c23-gnu-printf-format/contract.h";
const std::string plain = "extern int report(const char *primary, const char *secondary, ...);\n";

void source(pl::Session& session, const ast::Target& target, ast::Compatibility mode, const std::string& header,
            bool body_only = false) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const std::string body = "int retained_body(void) { return 42; }\n";
  session.set_source(tu, "/c23-gnu-printf-format/consumer.c",
      body_only ? body : "#include \"contract.h\"\n" + plain + body, "consumer.o", {}, config);
  session.db().set<pp::FileContent>(pp::path_id(header_path), header);
}

std::optional<ast::Fp128> signature(pl::Session& session) {
  const auto& unit = session.get<pl::TuUnit>(tu);
  auto& in = session.interners();
  for (const auto& entity : unit.entities)
    if (entity.name == "report") return in.types.fp(in.canonical(entity.type));
  return std::nullopt;
}

std::string trace_value(pl::Session& session) {
  trace::Live capture;
  const auto& front = session.get<pl::TuFront>(tu, &capture);
  check(!front.has_errors(), "the annotated and plain GNU printf prototypes are compatible");
  const auto events = capture.take();
  const auto end = std::ranges::find_if(events, [](const trace::Event& event) {
    return event.kind == "TuFront" && !event.running;
  });
  if (end == events.end()) return {};
  const auto json = trace::json_line(*end);
  for (const auto line : std::views::split(end->value, '\n')) {
    const std::string_view detail(line);
    if (detail.contains("GNU format"))
      check(json.contains(detail), "the settled JSON trace includes the complete format fact");
  }
  return end->value;
}

// #3813 and #3819. Adapt the independent trace controls from bcde2c0d2.
void test_format(const ast::Target& target, std::string_view selector) {
  const auto first = std::format(
      "#define CONTRACT __attribute__((__nothrow__, format({}, 1U, 3), __nonnull__(2)))\n"
      "extern int report(const char *primary, const char *secondary, ...) CONTRACT;\n", selector);
  const auto first_fact = std::format("GNU format {} (1, 3)", selector);
  const auto changed_fact = std::format("GNU format {} (2, 3)", selector);
  const auto changed = std::string(first).replace(first.find("1U"), 2, "2U");
  const auto macro_use = first.find("CONTRACT;") - first.find('\n');
  const auto site = [&](std::string_view token) {
    return std::format("{}:2:{} (spelled at {}:1:{})", header_path, macro_use, header_path, first.find(token) + 1);
  };
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pl::Session warm;
    source(warm, target, mode, plain);
    const auto baseline_type = signature(warm);
    const auto baseline_object = warm.get<pl::Tu>({tu}).object;
    // AArch64 can include an unnamed local alongside the function. Compare
    // against the same body without prototypes, including all target locals.
    pl::Session control;
    source(control, target, mode, "", true);
    const auto& body = control.get<pl::Tu>({tu}).object;
    check(baseline_type && baseline_object && body &&
          std::ranges::count_if(body->symbols, [](const auto& symbol) {
            return symbol.name_view() == "retained_body" && symbol.defined() &&
                   symbol.bind == ycxx::obj::binding::global;
          }) == 1 && std::ranges::equal(baseline_object->symbols, body->symbols, [](const auto& a, const auto& b) {
            return a.name_view() == b.name_view() && a.bind == b.bind && a.defined() == b.defined();
          }) && !trace_value(warm).contains("GNU format"),
          "the plain declarations add no symbols to the ordinary native body");

    warm.db().set<pp::FileContent>(pp::path_id(header_path), first);
    const auto original = trace_value(warm);
    const auto nothrow = original.find("GNU attribute __nothrow__");
    const auto attribute = original.find(first_fact);
    const auto nonnull = original.find("GNU attribute __nonnull__");
    check(nothrow < attribute && attribute < nonnull && nonnull != std::string::npos &&
          original.contains(first_fact + " at " + site(std::format("format({}", selector))) &&
          original.contains("selector at " + site(selector)) &&
          original.contains("format argument 1U at " + site("1U")) &&
          original.contains("first argument to check 3 at " + site("3)")),
          "trace the typed contract with written operands and all four macro spelling sites in source order");
    check(baseline_type && signature(warm) == baseline_type && baseline_object &&
          warm.get<pl::Tu>({tu}).object == baseline_object,
          "annotating the declaration preserves the canonical signature and native object");

    warm.db().set<pp::FileContent>(pp::path_id(header_path), changed);
    pl::Session cold;
    source(cold, target, mode, changed);
    const auto edited = trace_value(warm);
    check(edited.contains(changed_fact) && edited.contains("format argument 2U at " + site("1U")) &&
          edited == trace_value(cold) && baseline_type && signature(warm) == baseline_type && signature(cold) == baseline_type &&
          baseline_object && warm.get<pl::Tu>({tu}).object == baseline_object && cold.get<pl::Tu>({tu}).object == baseline_object,
          "editing a valid ordinal refreshes the same cold and resident trace and preserves the function type and object");

    const auto other = selector == "__printf__" ? "__scanf__" : "__printf__";
    const auto other_header = std::string(first).replace(first.find(selector), selector.size(), other);
    warm.db().set<pp::FileContent>(pp::path_id(header_path), other_header);
    pl::Session other_cold;
    source(other_cold, target, mode, other_header);
    const auto other_trace = trace_value(warm);
    check(other_trace.contains(std::format("GNU format {} (1, 3)", other)) && other_trace == trace_value(other_cold) &&
          baseline_type && signature(warm) == baseline_type && signature(other_cold) == baseline_type &&
          baseline_object && warm.get<pl::Tu>({tu}).object == baseline_object &&
          other_cold.get<pl::Tu>({tu}).object == baseline_object,
          "changing the format family updates the resident trace without changing the canonical type or object");

    const auto invalid = std::string(first).replace(first.find("1U"), 2, "9U");
    warm.db().set<pp::FileContent>(pp::path_id(header_path), invalid);
    const auto& rejected = warm.get<pl::TuFront>(tu);
    check(rejected.has_errors() && rejected.messages.size() == 1 &&
          rejected.messages.front().where.ends_with(std::format("contract.h:2:{}", macro_use)) &&
          !warm.get<pl::Tu>({tu}).object, "an invalid macro ordinal invalidates output at the invocation");

    warm.db().set<pp::FileContent>(pp::path_id(header_path), first);
    check(trace_value(warm) == original && baseline_type && signature(warm) == baseline_type && baseline_object &&
          warm.get<pl::Tu>({tu}).object == baseline_object,
          "restoring the header recovers the original typed trace and object");
  }
}

// #3867. Format ordinal zero refers to no call argument. A trailing
// va_list parameter has distinct SysV and AAPCS64 representations.
void test_va_format(const ast::Target& target) {
  const std::string prototype = "typedef __builtin_va_list Cursor;\n"
      "int use_args(const char *pattern, Cursor args)";
  const auto annotated = [&](std::string_view selector) {
    return prototype + std::format(" __attribute__((format({}, 1, 0)));\n", selector);
  };
  for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pl::Session warm;
    source(warm, target, mode, prototype + ";\n");
    const auto original = warm.get<pl::Tu>({tu}).object;
    for (auto selector : {"printf", "scanf", "printf"}) {
      const auto text = annotated(selector);
      warm.db().set<pp::FileContent>(pp::path_id(header_path), text);
      pl::Session cold;
      source(cold, target, mode, text);
      const auto detail = trace_value(warm);
      check(original && warm.get<pl::Tu>({tu}).object == original && cold.get<pl::Tu>({tu}).object == original &&
            detail.contains(std::format("GNU format {} (1, 0)", selector)) &&
            detail.contains(std::format("first argument to check 0 at {}:2:{}", header_path,
                                        text.rfind('0') - text.find('\n'))) && detail == trace_value(cold),
            "format-only edits update the zero site and selector while preserving native output");
    }
  }
}

}  // namespace

int main() {
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux}) {
    test_format(*target, "__printf__");
    test_format(*target, "__scanf__");
    test_va_format(*target);
  }
  return ycxx::unit::result("pipeline.c23_gnu_printf_format");
}
