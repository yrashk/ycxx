import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_prototype;
import ycxx.lex;
import ycxx.unit;

using namespace ycxx::ast;
using ycxx::c23::BuiltinSpecifierError;
using ycxx::c23::BuiltinSpecifierProblem;
using ycxx::c23::PrototypeError;
using ycxx::c23::PrototypeProblem;
using ycxx::c23::parse_direct_prototype;
using ycxx::lex::Tk;
using ycxx::lex::Tok;
using ycxx::unit::check;

int main() {
  Interners in;
  const auto int_type = builtin(in, Builtin::int_);
  auto parse = [&](std::initializer_list<Tok> tokens) {
    return parse_direct_prototype(in, int_type, Compatibility::spec, tokens, 10);
  };
  auto function = [&](QualType function_type) { return in.types.get<TFunction>(function_type); };

  auto empty = parse({{Tk::l_paren}, {Tk::r_paren}, {Tk::semi}});
  auto empty_void = parse({{Tk::l_paren}, {Tk::kw_void}, {Tk::r_paren}, {Tk::l_brace}});
  check(empty && empty_void && empty->parameters.empty() && empty_void->parameters.empty(), "both spellings are empty");
  check(empty && empty_void && empty->function_type == empty_void->function_type, "both spellings have one type");
  check(empty && empty->next_token == 12 && empty_void && empty_void->next_token == 13, "stop after closing delimiter");
  check(empty && function(empty->function_type).linkage == LangLinkage::c, "use C function linkage");
  check(empty && empty->function_type != function_type(in, int_type, {}), "C and C++ signatures retain linkage identity");

  auto typed = parse({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_int}, {Tk::identifier, 0, 3},
                      {Tk::comma}, {Tk::kw_const}, {Tk::kw_char}, {Tk::star},
                      {Tk::kw_volatile}, {Tk::kw_const}, {Tk::r_paren}});
  check(typed && typed->parameters.size() == 2 && typed->next_token == 21, "parse named and unnamed parameters");
  if (typed && typed->parameters.size() == 2) {
    const auto pointer = pointer_to(in, builtin(in, Builtin::char_, Cv::const_));
    const auto& first = typed->parameters[0];
    const auto& second = typed->parameters[1];
    check(first.begin == 11 && first.end == 14 && first.name == 13, "retain first parameter source locations");
    check(second.begin == 15 && second.end == 20 && !second.name, "retain unnamed parameter range");
    check(first.object_type == with_cv(int_type, Cv::const_) &&
          second.object_type == with_cv(pointer, Cv::const_volatile), "retain parameter object qualifications");
    const auto params = in.seqs.elements(function(typed->function_type).params);
    check(params.size() == 2 && params[0] == int_type && params[1] == pointer,
          "normalize top-level qualifiers, preserve pointee const in the function type");
  }

  // #3551, N3096 §§6.7.2.3 and 6.7.6.3. Adapt ea13be6c5 to the row-aware parser.
  const auto record = in.intern_type(TClass{in.entities.add<EntityId>(seed("parameter-tag"))});
  const auto lookup_struct = [&](u32 token) -> std::optional<ycxx::c23::PrototypeStructBinding> {
    if (token == 13 || token == 20) return ycxx::c23::PrototypeStructBinding{record, 7};
    return std::nullopt;
  };
  const Tok named_tokens[] = {{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_struct}, {Tk::identifier, 0, 1},
      {Tk::kw_volatile}, {Tk::star}, {Tk::kw_const}, {Tk::identifier, 0, 2}, {Tk::comma},
      {Tk::kw_struct}, {Tk::identifier, 0, 1}, {Tk::kw_const}, {Tk::kw_volatile}, {Tk::star}, {Tk::r_paren}};
  const auto named_tag = parse_direct_prototype(in, int_type, Compatibility::spec, named_tokens, 10,
                                                std::nullopt, std::nullopt, ycxx::c23::LookupPrototypeStruct{lookup_struct});
  check(named_tag && named_tag->parameters.size() == 2 && named_tag->next_token == 25,
        "consume both named and unnamed parameters that point to the same visible struct tag");
  if (named_tag && named_tag->parameters.size() == 2) {
    const auto pointer = pointer_to(in, with_cv(record, Cv::const_volatile));
    const auto& first = named_tag->parameters[0];
    const auto& second = named_tag->parameters[1];
    const auto signature = in.seqs.elements(function(named_tag->function_type).params);
    check(first.begin == 11 && first.end == 18 && first.name == 17 && first.struct_tag &&
          first.struct_tag->use_token == 13 && first.struct_tag->declaration_token == 7 &&
          second.begin == 19 && second.end == 24 && !second.name && second.struct_tag &&
          second.struct_tag->use_token == 20 && second.struct_tag->declaration_token == 7,
          "retain the written parameter ranges and each resolved tag's declaration token");
    check(first.object_type == with_cv(pointer, Cv::const_) && second.object_type == pointer &&
          signature.size() == 2 && signature[0] == pointer && signature[1] == pointer,
          "adjust both parameters with qualified pointees and keep the pointer qualifier on the written object");
  }

  auto variadic_only = parse({{Tk::l_paren}, {Tk::ellipsis}, {Tk::r_paren}});
  auto typed_variadic = parse({{Tk::l_paren}, {Tk::kw_double}, {Tk::comma}, {Tk::ellipsis}, {Tk::r_paren}});
  check(variadic_only && variadic_only->parameters.empty() && function(variadic_only->function_type).variadic,
        "ellipsis alone has no fixed parameter");
  check(typed_variadic && typed_variadic->parameters.size() == 1 && function(typed_variadic->function_type).variadic,
        "ellipsis after a fixed parameter");
  auto void_pointer = parse({{Tk::l_paren}, {Tk::kw_void}, {Tk::star}, {Tk::r_paren}});
  check(void_pointer && void_pointer->parameters.size() == 1 &&
        void_pointer->parameters[0].object_type == pointer_to(in, builtin(in, Builtin::void_)),
        "pointer to void is an ordinary parameter");

  // #3554, N3096 §§6.7.3, 6.7.6.3. Adapt the qualifier controls from d53ed53ad.
  const auto restricted = parse({{Tk::l_paren}, {Tk::kw_void}, {Tk::star}, {Tk::kw_restrict}, {Tk::kw_const},
      {Tk::kw___restrict__}, {Tk::identifier, 0, 3}, {Tk::r_paren}});
  check(restricted && void_pointer && restricted->parameters.size() == 1 &&
        restricted->parameters.front().restrict_tokens == std::vector<u32>{13, 15} &&
        restricted->parameters.front().name == 16 &&
        restricted->parameters.front().object_type == with_cv(void_pointer->parameters.front().object_type, Cv::const_) &&
        restricted->function_type == void_pointer->function_type,
        "preserve the standard and GNU qualifier tokens on a void pointer without narrowing C function compatibility");
  const Tok tagged_tokens[] = {{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_struct}, {Tk::identifier, 0, 1},
      {Tk::star}, {Tk::kw___restrict}, {Tk::kw_volatile}, {Tk::kw_restrict}, {Tk::identifier, 0, 2}, {Tk::r_paren}};
  const auto tagged = parse_direct_prototype(in, int_type, Compatibility::spec, tagged_tokens, 10,
                                             std::nullopt, std::nullopt, ycxx::c23::LookupPrototypeStruct{lookup_struct});
  check(tagged && tagged->parameters.size() == 1, "parse restricted qualified tag pointer");
  if (tagged && tagged->parameters.size() == 1) {
    const auto& param = tagged->parameters.front();
    const auto params = in.seqs.elements(function(tagged->function_type).params);
    const auto pointer = pointer_to(in, with_cv(record, Cv::const_));
    check(param.begin == 11 && param.end == 19 && param.name == 18 && param.struct_tag &&
          param.struct_tag->use_token == 13 && param.struct_tag->declaration_token == 7 &&
          param.restrict_tokens == std::vector<u32>{15, 17} && param.object_type == with_cv(pointer, Cv::volatile_) &&
          params.size() == 1 && params[0] == pointer,
          "tag and restrict tokens coexist with the full range and distinct written and adjusted qualifiers");
  }

  // The same pointer type can be written explicitly or obtained by
  // adjustment. Only the latter has an outer parameter array.
  {
    using ycxx::c23::ParameterArray;
    using ycxx::c23::ParameterDeclaration;
    using ycxx::c23::ParameterRowForm;
    using ycxx::c23::ResolveParameterRows;
    const auto& target = x86_64_linux;
    const auto row = array_of(in, target, int_type, int_value(in, target, target.size_type, 3));
    const auto pointer = pointer_to(in, row);
    // A typedef already supplies the checked bound. No row resolver
    // or parameter array adjustment is involved in (const Row *const p).
    const auto alias = in.intern_type(STypedef{row, in.entities.add<EntityId>(seed("Row"))});
    const auto lookup = [&](u32 token) -> std::optional<QualType> {
      if (token == 12) return alias;
      return std::nullopt;
    };
    const Tok named[] = {{Tk::l_paren}, {Tk::kw_const}, {Tk::identifier, 0, 3}, {Tk::star},
                         {Tk::kw_const}, {Tk::identifier, 0, 4}, {Tk::r_paren}};
    const auto via_alias = parse_direct_prototype(in, int_type, Compatibility::spec, named, 10,
                                                  ycxx::c23::LookupPrototypeTypedef{lookup});
    check(via_alias && via_alias->parameters.size() == 1 && via_alias->next_token == 17,
          "parse a pointer to an already complete row");
    if (via_alias && via_alias->parameters.size() == 1) {
      const auto& parameter = via_alias->parameters[0];
      const auto view = pointer_to(in, in.qualified(row, Cv::const_));
      const auto params = in.seqs.elements(function(via_alias->function_type).params);
      check(parameter.begin == 11 && parameter.end == 16 && parameter.name == 15 && !parameter.array &&
            in.canonical(parameter.object_type) == with_cv(view, Cv::const_) &&
            params.size() == 1 && params.front() == view, "normalize pointer const while retaining the leaf const");
    }

    const Tok tokens[] = {{Tk::l_paren}, {Tk::kw_int}, {Tk::l_paren}, {Tk::star}, {Tk::kw_const},
                          {Tk::identifier, 0, 3}, {Tk::r_paren}, {Tk::l_square}, {Tk::int_lit}, {Tk::r_square},
                          {Tk::comma}, {Tk::kw_int}, {Tk::l_square}, {Tk::r_square}, {Tk::l_square},
                          {Tk::int_lit}, {Tk::r_square}, {Tk::r_paren}};
    unsigned calls = 0;
    const auto resolve = [&](QualType element, std::span<const ParameterArray> dimensions,
                             std::span<const ParameterDeclaration> earlier, ParameterRowForm form)
        -> std::expected<QualType, PrototypeError> {
      check(element == int_type && earlier.size() == calls, "resolve each row in its own parameter scope");
      if (calls++ == 0) {
        check(form == ParameterRowForm::complete && dimensions.size() == 1 && dimensions[0].open == 17 &&
              dimensions[0].bound_token == 18 && dimensions[0].close == 19, "keep the complete pointee bound");
      } else {
        check(form == ParameterRowForm::adjusted && dimensions.size() == 2 && dimensions[0].open == 22 &&
              dimensions[0].close == 23 && dimensions[1].open == 24 && dimensions[1].close == 26,
              "pass the omitted outer bound only for adjustment");
      }
      return row;
    };
    const auto parsed = parse_direct_prototype(in, int_type, Compatibility::spec, tokens, 10, {},
                                               ResolveParameterRows{resolve});
    check(parsed && parsed->parameters.size() == 2 && parsed->next_token == 28 && calls == 2,
          "resolve explicit and adjusted row parameters");
    if (parsed && parsed->parameters.size() == 2) {
      const auto& explicit_row = parsed->parameters[0];
      const auto& adjusted = parsed->parameters[1];
      check(explicit_row.begin == 11 && explicit_row.end == 20 && explicit_row.name == 15 &&
            !explicit_row.array && explicit_row.object_type == with_cv(pointer, Cv::const_) &&
            adjusted.array && adjusted.array->open == 22 && adjusted.object_type == pointer,
            "only the explicit pointer object is const");
      const auto params = in.seqs.elements(function(parsed->function_type).params);
      check(params.size() == 2 && params[0] == pointer && params[1] == pointer,
            "both forms have the same canonical parameter type");
    }
    // #3554. The grouped pointer is outermost after row construction.
    for (bool unnamed : {false, true}) {
      auto qualified = std::to_array(tokens);
      qualified[4] = Tok{Tk::kw_restrict};
      if (unnamed) qualified[5] = Tok{Tk::kw___restrict__};
      calls = 0;
      const auto result = parse_direct_prototype(in, int_type, Compatibility::spec, qualified, 10, {},
                                                 ResolveParameterRows{resolve});
      const auto sites = unnamed ? std::vector<u32>{14, 15} : std::vector<u32>{14};
      check(result && parsed && result->function_type == parsed->function_type && result->parameters.size() == 2 &&
            result->parameters[0].restrict_tokens == sites && result->parameters[1].restrict_tokens.empty() &&
            result->parameters[0].begin == 11 && result->parameters[0].end == 20 &&
            (unnamed ? !result->parameters[0].name : result->parameters[0].name == 15) &&
            result->parameters[0].object_type == pointer && calls == 2,
            "a grouped row pointer keeps its own qualifier tokens and adjusts like an array parameter");
    }
  }

  // N3096 §6.7.6.3. Keep the written brackets and any earlier parameter
  // reference even though the adjusted type participates in compatibility.
  const auto count_array = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::comma},
      {Tk::kw_const}, {Tk::kw_int}, {Tk::identifier, 0, 4}, {Tk::l_square}, {Tk::identifier, 0, 3},
      {Tk::r_square}, {Tk::r_paren}, {Tk::semi}});
  const auto count_pointer = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::comma},
      {Tk::kw_const}, {Tk::kw_int}, {Tk::star}, {Tk::identifier, 0, 4}, {Tk::r_paren}, {Tk::semi}});
  check(count_array && count_pointer && count_array->function_type == count_pointer->function_type,
        "a named prototype bound adjusts to the same canonical qualified-element pointer type");
  if (count_array && count_array->parameters.size() == 2) {
    const auto& values = count_array->parameters[1];
    check(values.begin == 14 && values.end == 20 && values.name == 16 && values.array &&
          values.array->open == 17 && values.array->bound_token == 18 && values.array->bound_parameter == 12,
          "retain the parameter declaration, brackets and earlier named bound's declaration token");
  }

  // N3096 §6.7.6.3/6,14. Repeated const inside the brackets
  // qualifies only the adjusted pointer object, independently of the element.
  const auto qualified_count = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::comma},
      {Tk::kw_const}, {Tk::kw_int}, {Tk::identifier, 0, 4}, {Tk::l_square}, {Tk::kw_const}, {Tk::kw_const},
      {Tk::identifier, 0, 3}, {Tk::r_square}, {Tk::r_paren}, {Tk::semi}});
  check(qualified_count && count_pointer && qualified_count->function_type == count_pointer->function_type &&
        qualified_count->parameters.size() == 2 && qualified_count->next_token == 23,
        "bracket qualification does not change the signature or consume the next declaration");
  if (qualified_count && qualified_count->parameters.size() == 2) {
    const auto& values = qualified_count->parameters[1];
    const auto pointer = pointer_to(in, with_cv(int_type, Cv::const_));
    check(values.object_type == with_cv(pointer, Cv::const_) && values.name == 16 &&
          values.begin == 14 && values.end == 22 && values.array && values.array->open == 17 &&
          values.array->bound_token == 20 && values.array->bound_parameter == 12,
          "retain the written bound and its referenced declaration across both qualifiers");
  }

  const auto omitted = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::r_square}, {Tk::r_paren}, {Tk::semi}});
  const auto star = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 1}, {Tk::l_square},
      {Tk::star}, {Tk::r_square}, {Tk::r_paren}, {Tk::semi}});
  check(omitted && star && omitted->function_type == star->function_type &&
        omitted->parameters.front().object_type == pointer_to(in, int_type) && !omitted->parameters.front().name &&
        star->parameters.front().name == 12 && star->parameters.front().array &&
        !star->parameters.front().array->bound_parameter,
        "omitted and star bounds adjust without a size declaration, preserving written names");
  const auto qualified_star = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::kw_const}, {Tk::star},
      {Tk::r_square}, {Tk::r_paren}, {Tk::semi}});
  check(qualified_star && star && qualified_star->function_type == star->function_type &&
        qualified_star->parameters.size() == 1 && !qualified_star->parameters.front().name &&
        qualified_star->parameters.front().array && qualified_star->parameters.front().array->open == 12 &&
        qualified_star->parameters.front().array->bound_token == 14 &&
        qualified_star->parameters.front().object_type == with_cv(pointer_to(in, int_type), Cv::const_),
        "an unnamed prototype with a qualified star bound still adjusts to int *");
  const auto omitted_definition = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 1},
      {Tk::l_square}, {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}});
  check(omitted_definition && omitted && omitted_definition->function_type == omitted->function_type,
        "an omitted bound adjusts the same way in a definition and a prototype");

  const auto qualified_omitted = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 1},
      {Tk::l_square}, {Tk::kw_const}, {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}});
  const auto qualified_literal = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 1},
      {Tk::l_square}, {Tk::kw_const}, {Tk::kw_const}, {Tk::int_lit}, {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}});
  const auto qualified_expression = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 1},
      {Tk::l_square}, {Tk::kw_const}, {Tk::l_paren}, {Tk::int_lit}, {Tk::plus}, {Tk::int_lit}, {Tk::r_paren},
      {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}});
  const auto check_bound = [&](const auto& result, u32 bound) {
    check(result && omitted && result->function_type == omitted->function_type && result->parameters.size() == 1,
          "qualified definitions retain the pointer signature");
    if (!result || result->parameters.size() != 1) return;
    const auto& parameter = result->parameters.front();
    check(parameter.array && parameter.array->open == 13 && parameter.array->bound_token == bound &&
          !parameter.array->bound_parameter && !parameter.array->static_token &&
          parameter.object_type == with_cv(pointer_to(in, int_type), Cv::const_),
          "locate the closing bracket or first bound token immediately after the bracket qualifiers");
  };
  check_bound(qualified_omitted, 15);
  check_bound(qualified_literal, 16);
  check_bound(qualified_expression, 15);
  check(qualified_expression && qualified_expression->parameters.size() == 1 &&
        qualified_expression->parameters.front().name == 12 && qualified_expression->parameters.front().end == 21 &&
        qualified_expression->next_token == 22, "a grouped bound ends at its bracket, beyond the inner parenthesis");

  // N3096 §6.7.6.3/6. The minimum and bracket qualifier have
  // distinct sites, neither of which belongs to the function type.
  const auto plain = parse({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_int}, {Tk::star}, {Tk::r_paren}});
  for (const bool first : {false, true}) {
    const auto minimum = parse({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_int}, {Tk::identifier, 0, 1},
        {Tk::l_square}, {first ? Tk::kw_static : Tk::kw_const}, {first ? Tk::kw_const : Tk::kw_static},
        {Tk::int_lit}, {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}});
    check(minimum && plain && minimum->parameters.size() == 1 && minimum->next_token == 20 &&
          minimum->function_type == plain->function_type, "both orders preserve pointer compatibility");
    if (!minimum || minimum->parameters.size() != 1) continue;
    const auto& param = minimum->parameters.front();
    const auto pointer = pointer_to(in, with_cv(int_type, Cv::const_));
    check(param.begin == 11 && param.name == 13 && param.end == 19 &&
          param.object_type == with_cv(pointer, Cv::const_) && param.array &&
          param.array->open == 14 && param.array->static_token == (first ? 15u : 16u) &&
          param.array->bound_token == 17 && param.array->close == 18 && !param.array->bound_parameter,
          "locate static separately from the minimum while preserving both const qualifications");
  }

  const auto pointer_array = parse({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_char}, {Tk::star},
      {Tk::kw_const}, {Tk::identifier, 0, 4}, {Tk::l_square}, {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}});
  check(pointer_array && pointer_array->parameters.size() == 1, "parse an omitted-bound pointer-element definition");
  if (pointer_array && pointer_array->parameters.size() == 1) {
    const auto& parameter = pointer_array->parameters.front();
    const auto qualified_element = with_cv(pointer_to(in, builtin(in, Builtin::char_, Cv::const_)), Cv::const_);
    check(parameter.object_type == pointer_to(in, qualified_element) && parameter.name == 15 &&
          parameter.array && parameter.array->open == 16 && parameter.end == 18 &&
          !parameter.array->bound_parameter, "keep both levels of element cv and the written name and brackets");
  }

  const auto nested = parse({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_char}, {Tk::star},
      {Tk::kw_const}, {Tk::star}, {Tk::kw_const}, {Tk::identifier, 0, 4}, {Tk::r_paren}});
  check(nested && pointer_array && pointer_array->parameters.size() == 1 &&
        nested->function_type == pointer_array->function_type &&
        nested->parameters.size() == 1 && nested->parameters.front().name == 17 &&
        nested->parameters.front().object_type == with_cv(pointer_array->parameters.front().object_type, Cv::const_),
        "array adjustment and a written pointer preserve inner const and erase only outer parameter const");

  // Adjustment contributes one level to the same limit as a written star.
  auto deepest = int_type;
  for (unsigned i = 0; i < 128; ++i) deepest = pointer_to(in, deepest);
  for (const bool adjusted : {false, true}) {
    for (const bool overflow : {false, true}) {
      std::vector<Tok> tokens{{Tk::l_paren}, {Tk::kw_int}};
      tokens.insert(tokens.end(), 128u - unsigned(adjusted) + unsigned(overflow), Tok{Tk::star});
      tokens.push_back(Tok{Tk::identifier, 0, 4});
      if (adjusted) {
        tokens.push_back(Tok{Tk::l_square});
        tokens.push_back(Tok{Tk::r_square});
      }
      tokens.push_back(Tok{Tk::r_paren});
      const auto result = parse_direct_prototype(in, int_type, Compatibility::spec, tokens, 10);
      if (overflow) {
        const auto* error = result ? nullptr : std::get_if<PrototypeError>(&result.error());
        check(error && error->problem == PrototypeProblem::unsupported_parameter_declarator &&
              error->token == (adjusted ? 141u : 140u), "reject the 129th pointer level at its star or bracket");
      } else {
        check(result && result->parameters.size() == 1 && result->parameters.front().object_type == deepest,
              "accept 128 levels of pointer indirection including adjustment");
      }
    }
  }

  const auto pointer_bound = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::comma},
      {Tk::kw_char}, {Tk::star}, {Tk::identifier, 0, 4}, {Tk::l_square}, {Tk::identifier, 0, 3},
      {Tk::r_square}, {Tk::r_paren}, {Tk::semi}});
  check(pointer_bound && pointer_bound->parameters.size() == 2 && pointer_bound->parameters[1].array &&
        pointer_bound->parameters[1].array->bound_parameter == 12,
        "a pointer element uses the existing earlier-parameter provenance in a prototype");

  for (auto cv : {Cv::const_, Cv::volatile_}) {
    for (auto mode : {Compatibility::spec, Compatibility::gcc, Compatibility::clang}) {
      const Tok tokens[] = {{Tk::l_paren}, {Tk::r_paren}};
      auto result = parse_direct_prototype(in, with_cv(int_type, cv), mode, tokens, 0);
      const auto expected_cv = mode == Compatibility::clang ? cv : Cv::none;
      check(result && cv_of(function(result->function_type).ret) == expected_cv,
            "return qualification contributes to the function type only in clang mode");
    }
  }
  const Tok no_params[] = {{Tk::l_paren}, {Tk::r_paren}};
  const auto pointer_to_const = pointer_to(in, with_cv(int_type, Cv::const_));
  auto pointer_return = parse_direct_prototype(in, with_cv(pointer_to_const, Cv::volatile_),
                                               Compatibility::spec, no_params, 0);
  check(pointer_return && function(pointer_return->function_type).ret == pointer_to_const,
        "unqualify the return type without unqualifying its pointee");

  auto expect_failure = [&](std::initializer_list<Tok> tokens, PrototypeProblem problem, u32 token,
                            std::optional<u32> prior = std::nullopt) {
    auto result = parse(tokens);
    const auto* error = result ? nullptr : std::get_if<PrototypeError>(&result.error());
    check(error && error->problem == problem && error->token == token && error->prior_token == prior,
          "reject with the specific source token and problem");
  };
  expect_failure({{Tk::l_paren}, {Tk::identifier, 0, 1}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_type, 11);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::kw_restrict}, {Tk::identifier, 0, 1}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_restrict, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::star}, {Tk::kw_restrict}, {Tk::star}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_restrict, 13);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::identifier, 0, 1}, {Tk::r_paren}},
                 PrototypeProblem::invalid_void_parameter, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_const}, {Tk::kw_void}, {Tk::r_paren}},
                 PrototypeProblem::invalid_void_parameter, 11);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::comma}, {Tk::ellipsis}, {Tk::r_paren}},
                 PrototypeProblem::invalid_void_parameter, 11);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::comma}, {Tk::r_paren}},
                 PrototypeProblem::expected_parameter_type, 13);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::l_square}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::invalid_array_element_type, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::l_square},
                  {Tk::identifier, 0, 3}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::unknown_array_bound_parameter, 14);
  expect_failure({{Tk::l_paren}, {Tk::kw_double}, {Tk::identifier, 0, 3}, {Tk::comma},
                  {Tk::kw_int}, {Tk::l_square}, {Tk::identifier, 0, 3}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_array_bound_parameter_type, 16, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::r_paren}},
                 PrototypeProblem::expected_array_close_bracket, 13);
  for (const auto token : {Tk::kw_restrict, Tk::kw_volatile})
    expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::kw_const}, {token},
                    {Tk::int_lit}, {Tk::r_square}, {Tk::r_paren}},
                   PrototypeProblem::unsupported_parameter_declarator, 14);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::kw_const}, {Tk::r_square},
                  {Tk::l_square}, {Tk::int_lit}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 15);
  // A parameter-dependent minimum is outside the fixed-bound subset.
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::comma}, {Tk::kw_int},
                  {Tk::l_square}, {Tk::kw_static}, {Tk::identifier, 0, 3}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_array_bound, 17);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::kw_static}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::expected_static_array_bound, 14);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::kw_const}, {Tk::kw_static},
                  {Tk::star}, {Tk::r_square}, {Tk::r_paren}}, PrototypeProblem::expected_static_array_bound, 15);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::kw_static}, {Tk::kw_static},
                  {Tk::int_lit}, {Tk::r_square}, {Tk::r_paren}}, PrototypeProblem::unsupported_parameter_declarator, 14);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_square}, {Tk::star}, {Tk::r_square},
                  {Tk::l_square}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 15);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::l_square}, {Tk::star},
                  {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}}, PrototypeProblem::star_array_parameter_definition, 14);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 3}, {Tk::comma}, {Tk::kw_char}, {Tk::star},
                  {Tk::identifier, 0, 4}, {Tk::l_square}, {Tk::identifier, 0, 3},
                  {Tk::r_square}, {Tk::r_paren}, {Tk::l_brace}}, PrototypeProblem::unsupported_array_parameter_definition, 17);
  const auto triple = parse({{Tk::l_paren}, {Tk::kw_char}, {Tk::star}, {Tk::star}, {Tk::identifier, 0, 4},
                             {Tk::l_square}, {Tk::r_square}, {Tk::r_paren}});
  const auto chars = pointer_to(in, builtin(in, Builtin::char_));
  check(triple && triple->parameters.size() == 1 && triple->parameters.front().array &&
        triple->parameters.front().array->open == 15 &&
        triple->parameters.front().object_type == pointer_to(in, pointer_to(in, chars)),
        "a pointer-to-pointer element adjusts to a triple pointer");
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::l_paren}, {Tk::star}, {Tk::r_paren},
                  {Tk::l_square}, {Tk::int_lit}, {Tk::r_square}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::identifier, 0, 1}, {Tk::l_paren},
                  {Tk::kw_int}, {Tk::r_paren}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 13);
  expect_failure({{Tk::l_paren}, {Tk::kw_void}, {Tk::l_paren}, {Tk::identifier, 0, 1},
                  {Tk::r_paren}, {Tk::l_paren}, {Tk::kw_int}, {Tk::r_paren}, {Tk::r_paren}},
                 PrototypeProblem::unsupported_parameter_declarator, 12);
  expect_failure({{Tk::l_paren}, {Tk::kw_int}, {Tk::identifier, 0, 4}, {Tk::comma},
                  {Tk::kw_int}, {Tk::identifier, 0, 4}, {Tk::r_paren}},
                 PrototypeProblem::repeated_parameter_name, 15, 12);
  expect_failure({{Tk::l_paren}, {Tk::ellipsis}, {Tk::comma}, {Tk::kw_int}, {Tk::r_paren}},
                 PrototypeProblem::expected_close_paren, 12);

  auto bad_builtin = parse({{Tk::l_paren}, {Tk::kw_int}, {Tk::kw_float}, {Tk::r_paren}});
  const auto* error = bad_builtin ? nullptr : std::get_if<BuiltinSpecifierError>(&bad_builtin.error());
  check(error && error->problem == BuiltinSpecifierProblem::incompatible && error->token == 12,
        "preserve the builtin specifier failure through the prototype parser");
  return ycxx::unit::result("c23.direct_prototype");
}
