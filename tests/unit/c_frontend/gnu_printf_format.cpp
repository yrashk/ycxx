import std;
import ycxx.ast;
import ycxx.c23.translation_unit;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;
import ycxx.unit;

using namespace ycxx;
using unit::check;
using c23::GnuFormatFamily;
using c23::GnuFormatError;

namespace {

// #3813 and #3819. Retain the independently authored bcde2c0d2 fixtures.
struct Fixture {
  std::string_view file;
  std::size_t format_count;
  using Problem = std::variant<c23::TranslationUnitProblem, GnuFormatError::Reason>;
  std::optional<Problem> problem = std::nullopt;
  std::string_view diagnostic_anchor{};
  struct ScanfFact {
    std::string_view selector;
    ast::u32 string_index, first_to_check;
  };
  std::optional<ScanfFact> scanf{};
};

constexpr std::array fixtures{
    Fixture{"adjusted-array-macro.accept.c", 1},
    Fixture{"direct-variadic.accept.c", 2},
    Fixture{"qualified-pointer.accept.c", 2},
    Fixture{"volatile-character.accept.c", 2},
    Fixture{"sysv-va-list.c", 1},
    Fixture{"bad-pointee.reject.c", 0, GnuFormatError::Reason::string_type, "3, 4"},
    Fixture{"bad-first-variadic-position.reject.c", 0, GnuFormatError::Reason::variadic_index, "5)))"},
    Fixture{"missing-ordinal.reject.c", 0, c23::TranslationUnitProblem::invalid_gnu_format_arguments, ")));"},
};

constexpr std::array scanf_fixtures{
    Fixture{"scanf-variadic.accept.c", 1, {}, {}, Fixture::ScanfFact{"scanf", 1, 2}},
    Fixture{"scanf-underscored.accept.c", 1, {}, {}, Fixture::ScanfFact{"__scanf__", 1, 2}},
    Fixture{"vfscanf-shape.c", 1, {}, {}, Fixture::ScanfFact{"__scanf__", 2, 0}},
    Fixture{"vscanf-shape.c", 1, {}, {}, Fixture::ScanfFact{"scanf", 1, 0}},
    Fixture{"vsscanf-shape.c", 1, {}, {}, Fixture::ScanfFact{"__scanf__", 2, 0}},
    Fixture{"redirect-with-scanf.c", 1, {}, {}, Fixture::ScanfFact{"__scanf__", 2, 0}},
    Fixture{"scanf-pointee.reject.c", 0, GnuFormatError::Reason::string_type, "1, 2"},
    Fixture{"scanf-format-index.reject.c", 0, GnuFormatError::Reason::string_index, "2, 2"},
    Fixture{"scanf-first-checked.reject.c", 0, GnuFormatError::Reason::variadic_index, "3)))"},
};

void check_array_contract(const pp::Region& region, std::string_view text,
                          const c23::FileScopeDeclarations& declarations) {
  const auto& functions = declarations.functions;
  if (functions.size() != 2 || functions[0].gnu_formats.size() != 1 || functions[0].written_parameters.size() != 3) {
    check(false, "retain the macro annotation on the declaration with the written array parameter");
    return;
  }
  const auto& annotated = functions[0];
  const auto& plain = functions[1];
  const auto& format = annotated.gnu_formats.front();
  const auto invocation = text.find("DOCUMENTED_PRINT(3, 4)");
  check(format.string_index == 3 && format.first_to_check == 4 &&
        region.spelling(region.tokens[format.selector_token]) == "__printf__" &&
        region.site(format.attribute_token).offset == invocation &&
        region.locs[format.attribute_token].offset == text.find("format(__printf__") &&
        region.locs[format.selector_token].offset == text.find("__printf__") &&
        region.locs[format.string_index_token].offset == text.find('3', invocation) &&
        region.locs[format.first_to_check_token].offset == text.find('4', invocation),
        "retain the typed ordinals and each original macro token site");
  check(annotated.written_parameters[2].array && annotated.declaration.type == plain.declaration.type &&
        annotated.declaration.entity == plain.declaration.entity && plain.gnu_formats.empty(),
        "the annotated array form and compatible pointer redeclaration share the C function type and entity");
}

void check_va_list_contract(const ast::Interners& in, const c23::FileScopeDeclarations& declarations) {
  const auto& functions = declarations.functions;
  if (functions.size() != 2 || functions[0].gnu_formats.size() != 1 || functions[0].written_parameters.size() != 4) {
    check(false, "retain a format contract on the written Linux va_list declaration");
    return;
  }
  const auto& annotated = functions[0];
  const auto& format = annotated.gnu_formats.front();
  const auto type = in.types.get<ast::TFunction>(annotated.declaration.type);
  check(format.string_index == 3 && format.first_to_check == 0 && !type.variadic &&
        annotated.written_parameters.back().written_va_list &&
        annotated.declaration.type == functions[1].declaration.type && functions[1].gnu_formats.empty(),
        "zero retains the nonvariadic source contract and the ordinary adjusted va_list signature");
}

void check_fixtures(ast::Compatibility mode, const pp::Config& config, pp::Session& session,
                    std::span<const Fixture> cases, const std::filesystem::path& directory, GnuFormatFamily family) {
  for (const auto& fixture : cases) {
    const auto file = (directory / std::string(fixture.file)).native_encoded_string();
    std::ifstream input(file);
    const std::string text{std::istreambuf_iterator<char>(input), {}};
    check(!text.empty(), fixture.file);
    if (text.empty()) continue;
    auto source = pp::preprocess(session, text, file);
    check(source.diags.empty(), fixture.file);
    const auto owner = ast::seed(file);
    ast::Interners in;
    sema::World world(in, *config.target);
    constexpr ast::ItemId item{1};
    std::pmr::monotonic_buffer_resource arena;
    const auto result = c23::analyze_translation_unit(in, *config.target, mode, owner, item, source.region, &arena,
        {}, false, {}, {}, {}, world.builtin_va_list());
    if (fixture.problem) {
      check(!result, fixture.file);
      if (result) continue;
      const auto& failure = result.error().failure;
      const auto* ordinary = std::get_if<c23::TranslationUnitProblem>(&failure);
      const auto* format = std::get_if<GnuFormatError>(&failure);
      const bool matches = ordinary ? Fixture::Problem{*ordinary} == *fixture.problem :
                           format && format->family == family && Fixture::Problem{format->reason} == *fixture.problem;
      check(matches && result.error().at.item == item &&
            source.region.site(result.error().at.offset).offset == text.find(fixture.diagnostic_anchor), fixture.file);
      continue;
    }
    check(result.has_value(), fixture.file);
    if (!result) continue;

    std::size_t format_count = 0;
    for (const auto& function : result->functions) {
      for (const auto& format : function.gnu_formats) {
        ++format_count;
        if (fixture.file == "redirect-with-scanf.c") {
          const auto& label = function.written_asm_label;
          check(label && label == function.group.asm_label && in.names.spelling(label->spelling) == "spruce_stdio_read" &&
                source.region.site(label->at.offset).offset == text.find("__asm__"), fixture.file);
        }
        check(format.family == family, fixture.file);
        if (!fixture.scanf) continue;
        const auto& expected = *fixture.scanf;
        const auto& region = source.region;
        const auto selector = region.spelling(region.tokens[format.selector_token]);
        check(selector == expected.selector && format.string_index == expected.string_index &&
              format.first_to_check == expected.first_to_check &&
              region.site(format.selector_token).offset == text.find(expected.selector, text.find("attribute")) &&
              !function.written_parameters.empty() &&
              (expected.first_to_check == 0) == function.written_parameters.back().written_va_list.has_value(),
              "retain the written scanf selector and validated indices separately from the C prototype");
      }
    }
    check(format_count == fixture.format_count, fixture.file);
    if (fixture.file == "adjusted-array-macro.accept.c") check_array_contract(source.region, text, *result);
    if (fixture.file == "sysv-va-list.c") check_va_list_contract(in, *result);
    if (fixture.file == "scanf-variadic.accept.c") {
      const auto& functions = result->functions;
      check(functions.size() == 2 && functions[0].declaration.type == functions[1].declaration.type &&
            functions[0].declaration.entity == functions[1].declaration.entity && functions[1].gnu_formats.empty(),
            "the annotated scanf prototype and its plain redeclaration share a type and entity");
    }
  }
}

}  // namespace

int main() {
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pp::DiskHost host;
      pp::Session session(host, config);
      check_fixtures(mode, config, session, fixtures, YCXX_C23_PRINTF_FORMAT_FIXTURES, GnuFormatFamily::printf);
      check_fixtures(mode, config, session, scanf_fixtures, YCXX_C23_SCANF_FORMAT_FIXTURES, GnuFormatFamily::scanf);
      // #3867. A real va_list alias in the last slot supplies a format-only
      // contract on both SysV and AAPCS64. Moving it earlier is deferred.
      for (const auto family : {GnuFormatFamily::printf, GnuFormatFamily::scanf}) {
        const auto wider = std::format("extern int report(const char *) __attribute__((format({}, 1, 0)));",
            family == GnuFormatFamily::printf ? "printf" : "scanf");
        const auto restriction = pp::preprocess(session, wider, "/c23-format/zero-without-va-list.c");
        ast::Interners in;
        std::pmr::monotonic_buffer_resource arena;
        const auto owner = ast::seed("/c23-format/zero-without-va-list.c");
        constexpr ast::ItemId item{1};
        const auto result = c23::analyze_translation_unit(in, *config.target, mode, owner, item, restriction.region, &arena);
        const auto* problem = result ? nullptr : std::get_if<GnuFormatError>(&result.error().failure);
        check(restriction.diags.empty() && problem && problem->family == family &&
              problem->reason == GnuFormatError::Reason::unsupported_va_list &&
              restriction.region.site(result.error().at.offset).offset == wider.rfind('0'),
              "diagnose the unimplemented GNU zero form without a written Linux va_list parameter");
        sema::World world(in, *target);
        for (const bool trailing : {false, true}) {
          const auto text = std::format("typedef __builtin_va_list Cursor; "
              "int check(const char *, {}) __attribute__((format({}, 1, 0)));",
              trailing ? "int, Cursor" : "Cursor, int", family == GnuFormatFamily::printf ? "printf" : "scanf");
          const auto tokens = pp::preprocess(session, text, "/c23-format/cursor.c");
          const auto parsed = c23::analyze_translation_unit(in, *target, mode, ast::seed("/c23-format/cursor.c"),
              item, tokens.region, &arena, {}, false, {}, {}, {}, world.builtin_va_list());
          if (trailing) {
            check(tokens.diags.empty() && parsed && parsed->functions.size() == 1 &&
                  parsed->functions.front().gnu_formats.size() == 1 &&
                  parsed->functions.front().gnu_formats.front().first_to_check == 0 &&
                  parsed->functions.front().written_parameters.back().written_va_list, text);
          } else {
            const auto* error = parsed ? nullptr : std::get_if<GnuFormatError>(&parsed.error().failure);
            check(tokens.diags.empty() && error && error->reason == GnuFormatError::Reason::unsupported_va_list &&
                  tokens.region.site(parsed.error().at.offset).offset == text.rfind('0'), text);
          }
        }
      }
    }
  }
  return unit::result("c23.gnu_printf_format");
}
