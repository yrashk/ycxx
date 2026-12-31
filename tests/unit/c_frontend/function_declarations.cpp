import std;
import ycxx.ast;
import ycxx.c23.direct_prototype;
import ycxx.c23.function_declarations;
import ycxx.lex;
import ycxx.unit;

using namespace ycxx;
using c23::FileScopeFunctions;
using c23::FunctionDeclaration;
using c23::FunctionDeclarationProblem;
using c23::PrototypeSite;
using unit::check;

namespace {

ast::Loc at(ast::u32 item, ast::u32 token) { return {ast::ItemId(item), token}; }

void expect_problem(FileScopeFunctions& functions, const FunctionDeclaration& declaration,
                    FunctionDeclarationProblem problem, std::optional<PrototypeSite> previous) {
  const auto result = functions.declare(declaration);
  check(!result && result.error().problem == problem && result.error().declaration == declaration.prototype &&
        result.error().previous == previous, "retain the problem and the two relevant prototype sites");
}

bool advances_prototype(const c23::FunctionDeclarationGroup& before,
                        c23::FunctionDeclarationGroup after, ast::Loc at) {
  if (after.visible.at != at) return false;
  after.visible.at = before.visible.at;
  return before == after;
}

void return_qualifiers(ast::Interners& in, ast::Fp128 owner, ast::QualType int_type) {
  using ast::Compatibility;
  using lex::Tk;
  const lex::Tok no_params[] = {{Tk::l_paren}, {Tk::kw_void}, {Tk::r_paren}};
  const auto name = in.names.intern("probe");
  const auto check_pair = [&](Compatibility mode, ast::QualType first, ast::QualType second, bool compatible) {
    const auto left = c23::parse_direct_prototype(in, first, mode, no_params, 3);
    const auto right = c23::parse_direct_prototype(in, second, mode, no_params, 8);
    check(left && right, "parse both function prototypes before checking redeclaration");
    if (!left || !right) return;

    FileScopeFunctions groups(in, owner);
    const PrototypeSite prior{left->function_type, at(1, 2)};
    const PrototypeSite later{right->function_type, at(1, 7)};
    const auto initial = groups.declare({name, prior});
    check(initial && initial->first == prior, "retain the first function prototype and location");
    if (compatible) {
      const auto repeated = groups.declare({name, later});
      check(initial && repeated && advances_prototype(*initial, *repeated, later.at),
            "top-level result qualification does not split the declaration group");
    } else {
      expect_problem(groups, {name, later}, FunctionDeclarationProblem::incompatible_type, prior);
      check(initial && groups.lookup(name) == *initial, "rejected redeclaration keeps the original result type and site");
    }
  };
  // N3096 §6.7.6.3/4,14 and N3220 §6.7.7.4/4,14 unqualify the
  // returned object type. Clang's profile retains top-level result CV.
  for (auto mode : {Compatibility::spec, Compatibility::gcc, Compatibility::clang}) {
    for (auto cv : {ast::Cv::const_, ast::Cv::volatile_}) {
      const auto qualified = ast::with_cv(int_type, cv);
      check_pair(mode, qualified, int_type, mode != Compatibility::clang);
      check_pair(mode, int_type, qualified, mode != Compatibility::clang);
    }
    const auto pointer = ast::pointer_to(in, int_type);
    const auto const_pointee = ast::pointer_to(in, ast::with_cv(int_type, ast::Cv::const_));
    check_pair(mode, pointer, const_pointee, false);
    check_pair(mode, const_pointee, pointer, false);
  }
}

void callback_results(ast::Interners& in, ast::Fp128 owner) {
  const ast::FunctionSpec c_linkage{.linkage = ast::LangLinkage::c};
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto long_type = ast::builtin(in, ast::Builtin::long_);
  const auto callback = ast::pointer_to(in, ast::function_type(in, int_type, {}, c_linkage));
  const auto different = ast::pointer_to(in, ast::function_type(in, long_type, {}, c_linkage));
  const auto alias = in.intern_type(ast::STypedef{callback, in.entities.add<ast::EntityId>(ast::seed("Handler"))});
  const auto named_result = ast::function_type(in, alias, std::array{callback}, c_linkage);
  const auto canonical_result = ast::function_type(in, callback, std::array{callback}, c_linkage);

  FileScopeFunctions functions(in, owner);
  const auto select = in.names.intern("select_handler");
  const PrototypeSite first_site{named_result, at(31, 6)};
  const auto first = functions.declare({select, first_site});
  const auto second = functions.declare({select, {canonical_result, at(32, 5)}, ast::Storage::extern_});
  check(first && second && advances_prototype(*first, *second, at(32, 5)) && first->first == first_site &&
        first->linkage == ast::Linkage::external && !first->definition,
        "a callback typedef result and the equivalent canonical type share one declaration group");
  const auto incompatible = ast::function_type(in, different, std::array{callback}, c_linkage);
  expect_problem(functions, {select, {incompatible, at(33, 5)}},
                 FunctionDeclarationProblem::incompatible_type, first_site);
  check(second && functions.lookup(select) == *second, "a different callback result leaves the first declaration intact");

  const auto within_result = ast::pointer_to(in, ast::function_type(in, callback, {}, c_linkage));
  const auto within_formal = ast::pointer_to(in, ast::function_type(in, int_type, std::array{callback}, c_linkage));
  const auto cxx_callback = ast::pointer_to(in, ast::function_type(in, int_type, {}));
  const auto extra_pointer = ast::pointer_to(in, callback);
  const auto outside = in.names.intern("unsupported_callback_result");
  for (const auto result : {within_result, within_formal, cxx_callback, extra_pointer}) {
    const auto type = ast::function_type(in, result, {}, c_linkage);
    expect_problem(functions, {outside, {type, at(34, 5)}}, FunctionDeclarationProblem::unsupported_type, std::nullopt);
  }
  const auto definition = ast::function_type(in, callback, {}, c_linkage);
  const auto published = functions.declare({outside, {definition, at(35, 5)}, ast::Storage::none, true});
  check(published && published->definition && functions.lookup(outside) == *published &&
        !c23::supported_scalar_prototype(in, definition),
        "a direct definition can return a callback without admitting nested callback signatures");
}

// #3830. N3096 §§6.7.6.3 and 6.7.8. Adapt the independent tests from 4c634df4b.
void record_value_parameters(ast::Interners& in, ast::Fp128 owner) {
  const ast::FunctionSpec c_linkage{.linkage = ast::LangLinkage::c};
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto record = in.intern_type(ast::TClass{in.entities.add<ast::EntityId>(ast::seed("Settings"))});
  const auto other = in.intern_type(ast::TClass{in.entities.add<ast::EntityId>(ast::seed("DifferentSettings"))});
  const auto alias = in.intern_type(ast::STypedef{record, in.entities.add<ast::EntityId>(ast::seed("Options"))});
  const auto written = ast::function_type(in, int_type, std::array{in.qualified(alias, ast::Cv::const_)}, c_linkage);
  const auto canonical = ast::function_type(in, int_type, std::array{record}, c_linkage);
  const auto incompatible = ast::function_type(in, int_type, std::array{other}, c_linkage);

  FileScopeFunctions functions(in, owner);
  const auto consume = in.names.intern("consume_settings");
  const PrototypeSite first_site{written, at(41, 5)};
  const auto original = functions.declare({consume, first_site});
  const auto repeated = functions.declare({consume, {canonical, at(42, 5)}, ast::Storage::extern_});
  check(original && repeated && advances_prototype(*original, *repeated, at(42, 5)) &&
        original->first == first_site && !original->definition,
        "bind equivalent direct by-value parameter declarations through one C group");
  expect_problem(functions, {consume, {incompatible, at(43, 5)}},
                 FunctionDeclarationProblem::incompatible_type, first_site);
  expect_problem(functions, {consume, {canonical, at(44, 5)}, ast::Storage::none, true},
                 FunctionDeclarationProblem::unsupported_type, std::nullopt);
  check(repeated && functions.lookup(consume) == *repeated,
        "rejecting a conflicting declaration or unsupported definition preserves the first group");

  const auto callback = ast::pointer_to(in, canonical);
  const auto nested_parameter = ast::function_type(in, int_type, std::array{callback}, c_linkage);
  const auto nested_result = ast::function_type(in, callback, {}, c_linkage);
  // #4620 and #4642. N3096 §§6.2.7 and 6.7.6.3. Defining a function
  // that receives a callback requires only the pointer type.
  const auto install = in.names.intern("install");
  const auto select = in.names.intern("select");
  const PrototypeSite prior{nested_parameter, at(45, 5)};
  const auto declared = functions.declare({install, prior});
  const auto factory = functions.declare({select, {nested_result, at(46, 5)}});
  check(declared && factory && !declared->definition && !factory->definition,
        "a declaration can receive or return a pointer to a function taking a record");
  const auto mismatch = ast::function_type(in, int_type, std::array{ast::pointer_to(in, incompatible)}, c_linkage);
  expect_problem(functions, {install, {mismatch, at(47, 5)}},
                 FunctionDeclarationProblem::incompatible_type, prior);
  const PrototypeSite definition{nested_parameter, at(48, 5)};
  const auto defined = functions.declare({install, definition, ast::Storage::none, true});
  check(declared && defined && defined->identity == declared->identity && defined->first == prior &&
        defined->definition == definition && functions.lookup(install) == *defined,
        "the definition preserves the original callback signature after a rejected redeclaration");
  const auto pointer = ast::function_type(in, int_type, std::array{ast::pointer_to(in, record)}, c_linkage);
  const auto aggregate_result = ast::function_type(in, record, {}, c_linkage);
  const auto make = in.names.intern("make_settings");
  const auto producer = ast::pointer_to(in, aggregate_result);
  const auto nested_producer = ast::function_type(in, int_type, std::array{producer}, c_linkage);
  // #4842. N3096 §§6.2.7 and 6.7.6.3. A producer is valid in
  // isolation but cannot replace the existing consumer signature.
  expect_problem(functions, {install, {nested_producer, at(49, 5)}},
                 FunctionDeclarationProblem::incompatible_type, prior);
  check(defined && functions.lookup(install) == *defined &&
        functions.declare({in.names.intern("install_producer"), {nested_producer, at(51, 5)}}).has_value(),
        "an incompatible producer preserves the consumer and can be declared independently");
  check(c23::supported_callback_declaration(in, canonical) && c23::supported_callback_declaration(in, aggregate_result) &&
        !c23::supported_scalar_prototype(in, canonical) &&
        c23::supported_scalar_prototype(in, pointer) &&
        functions.declare({make, {aggregate_result, at(50, 5)}}).has_value(),
        "keep the scalar, pointer-parameter and direct record-result policies");
}

}  // namespace

int main() {
  ast::Interners in;
  const auto owner = ast::seed("unit-a.c");
  const auto other_owner = ast::seed("unit-b.c");
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto uint_type = ast::builtin(in, ast::Builtin::unsigned_int);
  const auto plain = ast::function_type(in, int_type, {}, {.linkage = ast::LangLinkage::c});
  const auto different = ast::function_type(in, int_type, std::array{int_type}, {.linkage = ast::LangLinkage::c});
  FileScopeFunctions functions(in, owner);
  return_qualifiers(in, owner, int_type);
  callback_results(in, owner);
  record_value_parameters(in, owner);

  // The direct parser maps both `(void)` and `()` to an empty parameter list (N3096 §6.7.6.3/9,13).
  const auto name = in.names.intern("answer");
  const PrototypeSite explicit_void{plain, at(1, 1)};
  const PrototypeSite empty_list{plain, at(3, 1)};
  const auto original = functions.declare({name, explicit_void});
  const auto repeated = functions.declare({name, empty_list, ast::Storage::extern_});
  check(original && repeated && advances_prototype(*original, *repeated, at(3, 1)) &&
        original->linkage == ast::Linkage::external,
        "equivalent empty prototypes and extern share the original group");

  expect_problem(functions, {name, {different, at(4, 1)}}, FunctionDeclarationProblem::incompatible_type, explicit_void);
  check(repeated && functions.lookup(name) == *repeated, "an incompatible declaration leaves the group untouched");

  const PrototypeSite definition{plain, at(5, 1)};
  const auto defined = functions.declare({name, definition, ast::Storage::none, true});
  check(original && defined && defined->identity == original->identity && defined->first == explicit_void &&
        defined->definition == definition, "a definition records its site without changing group identity");
  const auto after_definition = functions.declare({name, {plain, at(6, 1)}});
  check(after_definition && defined && advances_prototype(*defined, *after_definition, at(6, 1)),
        "a later prototype preserves the definition");
  expect_problem(functions, {name, {plain, at(7, 1)}, ast::Storage::none, true},
                 FunctionDeclarationProblem::duplicate_definition, definition);
  check(after_definition && functions.lookup(name) == *after_definition, "a rejected second definition preserves the first");

  FileScopeFunctions edited(in, owner);
  const auto edited_group = edited.declare({name, {different, at(9, 10)}});
  check(original && edited_group && original->identity == edited_group->identity &&
        edited_group->first.type != original->first.type,
        "editing the signature and declaration site leaves the ordinary group identity stable");

  const auto header_name = in.names.intern("header_helper");
  const PrototypeSite header{plain, at(11, 3)};
  FileScopeFunctions second_tu(in, other_owner);
  const auto header_a = functions.declare({header_name, header, ast::Storage::static_});
  const auto header_b = second_tu.declare({header_name, header, ast::Storage::static_});
  check(header_a && header_b && header_a->first == header_b->first && header_a->identity != header_b->identity,
        "the same static header site belongs to different groups in different TUs");
  const auto header_extern = functions.declare({header_name, {plain, at(12, 1)}, ast::Storage::extern_});
  const auto header_plain = functions.declare({header_name, {plain, at(13, 1)}});
  check(header_a && header_a->linkage == ast::Linkage::internal && header_extern && header_plain &&
        advances_prototype(*header_a, *header_extern, at(12, 1)) &&
        advances_prototype(*header_extern, *header_plain, at(13, 1)),
        "later extern and plain declarations inherit internal linkage");
  expect_problem(functions, {name, {plain, at(14, 2)}, ast::Storage::static_},
                 FunctionDeclarationProblem::conflicting_linkage, explicit_void);

  const auto alias = in.entities.add<ast::EntityId>(ast::seed("result_type"));
  const auto alias_ret = in.intern_type(ast::STypedef{int_type, alias});
  const auto spelled = ast::function_type(in, alias_ret, {}, {.linkage = ast::LangLinkage::c});
  const auto alias_name = in.names.intern("aliased");
  const PrototypeSite spelled_site{spelled, at(15, 1)};
  const auto spelled_group = functions.declare({alias_name, spelled_site});
  const auto canonical_group = functions.declare({alias_name, {plain, at(16, 1)}});
  check(spelled != plain && spelled_group && canonical_group &&
        advances_prototype(*spelled_group, *canonical_group, at(16, 1)) &&
        canonical_group->first == spelled_site, "canonical comparison keeps the original written prototype handle");

  const auto different_sign = ast::function_type(in, int_type, std::array{uint_type}, {.linkage = ast::LangLinkage::c});
  const auto scalar = in.names.intern("scalar");
  const PrototypeSite signed_parameter{different, at(17, 1)};
  check(functions.declare({scalar, signed_parameter}).has_value(), "admit a standard int parameter");
  expect_problem(functions, {scalar, {different_sign, at(18, 1)}},
                 FunctionDeclarationProblem::incompatible_type, signed_parameter);

  const auto pointer = ast::pointer_to(in, int_type);
  const auto ptr_param = ast::function_type(in, int_type, std::array{pointer}, {.linkage = ast::LangLinkage::c});
  const auto cv_param = ast::function_type(in, int_type, std::array{ast::with_cv(pointer, ast::Cv::const_)},
                                           {.linkage = ast::LangLinkage::c});
  const auto const_pointer = ast::pointer_to(in, ast::with_cv(int_type, ast::Cv::const_));
  const auto const_param = ast::function_type(in, int_type, std::array{const_pointer}, {.linkage = ast::LangLinkage::c});
  const auto pointer_name = in.names.intern("pointer_param");
  const PrototypeSite pointer_site{ptr_param, at(19, 1)};
  const auto pointer_group = functions.declare({pointer_name, pointer_site});
  const auto pointer_repeat = functions.declare({pointer_name, {cv_param, at(20, 1)}});
  check(pointer_group && pointer_repeat && advances_prototype(*pointer_group, *pointer_repeat, at(20, 1)),
        "adjusted top-level parameter cv does not distinguish simple pointer prototypes");
  expect_problem(functions, {pointer_name, {const_param, at(21, 1)}},
                 FunctionDeclarationProblem::incompatible_type, pointer_site);

  const auto array = ast::array_of(in, ast::x86_64_linux, int_type, ast::ConstId::none);
  const auto array_pointer = ast::pointer_to(in, array);
  const auto composite = ast::function_type(in, int_type, std::array{array_pointer}, {.linkage = ast::LangLinkage::c});
  const auto unsupported = in.names.intern("outside_subset");
  expect_problem(functions, {unsupported, {composite, at(22, 1)}}, FunctionDeclarationProblem::unsupported_type, std::nullopt);
  const auto cxx = ast::function_type(in, int_type, {});
  expect_problem(functions, {unsupported, {cxx, at(23, 1)}}, FunctionDeclarationProblem::unsupported_type, std::nullopt);
  expect_problem(functions, {unsupported, {plain, at(24, 1)}, ast::Storage::thread_local_},
                 FunctionDeclarationProblem::unsupported_storage, std::nullopt);
  check(!functions.lookup(unsupported), "unsupported forms create no group");
  return unit::result("c23.function_declarations");
}
