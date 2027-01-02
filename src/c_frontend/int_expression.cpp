module ycxx.c23.int_expression;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_prototype;
import ycxx.c23.function_declarations;
import ycxx.lex;
import ycxx.sema.arithmetic;
import ycxx.pp;
import ycxx.sema;
import ycxx.sema.binary_operator;
import ycxx.sema.closed_predicate;
import ycxx.sema.integer_literal;
import ycxx.stack;

namespace ycxx::c23 {
std::expected<ast::u64, ArrayBoundProblem> fixed_array_count(
    const ast::Interners& in, const ast::Target& target, ast::Compatibility mode,
    ast::ConstId bound, ast::u64 element_bytes) {
  // N3096 §6.7.6.2. A negative signed value and unsigned negation
  // can have identical low bits but different validity as extents.
  const auto& value = in.values.get<ast::VInt>(bound);
  const auto size = value.bits;
  const auto type = value.type;
  if (ast::wide::is_zero(size) || (ast::is_signed(target, *ast::builtin_of(in, type)) && ast::is_negative(size)))
    return std::unexpected(ArrayBoundProblem::nonpositive);
  if (size.hi || !ast::array_size_fits(element_bytes, size.lo, ast::max_array_bytes(target, mode)))
    return std::unexpected(ArrayBoundProblem::too_large);
  return size.lo;
}

static ast::u32 expression_end(std::span<const lex::Tok> tokens, ast::u32 pos, lex::Tk closing,
                               bool comma_separates) {
  using enum lex::Tk;
  // Only an outer comma separates declarators or elements. A conditional's
  // middle operand may itself contain a comma (N3096 §6.5.15).
  ast::u32 depth = 0, questions = 0, braces = 0;
  for (; pos < tokens.size(); ++pos) {
    const auto token = tokens[pos].kind;
    if (token == semi || token == eof) break;
    // A compound literal owns its commas and closing brace, even
    // in the last clause of an enclosing list (N3096 §6.5.2.5).
    if (token == l_brace && (braces || (pos && tokens[pos - 1].kind == r_paren))) ++braces;
    if (braces) {
      if (token == r_brace) --braces;
      continue;
    }
    if (token == r_brace) break;
    if (!depth && (token == closing || (comma_separates && token == comma && !questions))) break;
    if (!depth && token == question) ++questions;
    if (!depth && questions && token == colon) --questions;
    if (token == l_paren || token == l_square) ++depth;
    if (depth && (token == r_paren || token == r_square)) --depth;
  }
  return pos;
}

ast::u32 initializer_end(std::span<const lex::Tok> tokens, ast::u32 pos, lex::Tk closing) {
  return expression_end(tokens, pos, closing, true);
}

std::expected<ScalarInitializerRange, ast::u32> scalar_initializer_range(
    std::span<const lex::Tok> tokens, ast::u32 pos) {
  using enum lex::Tk;
  const auto kind = [&](ast::u32 at) { return at < tokens.size() ? tokens[at].kind : eof; };
  // N3096 §6.7.10, N3220 §6.7.11. Optional braces and a trailing comma
  // affect the declarator boundary, not the expression or its conversion.
  const bool braced = kind(pos) == l_brace;
  const auto begin = pos + braced;
  const auto end = initializer_end(tokens, begin, r_brace);
  auto next = end;
  if (braced) {
    if (begin == end && kind(end) != r_brace) return std::unexpected(begin);
    if (kind(next) == comma) ++next;
    if (kind(next) != r_brace) return std::unexpected(next);
    ++next;
  }
  return ScalarInitializerRange{begin, end, next};
}

std::optional<ast::u32> ordinary_string_end(const pp::Region& region, ast::u32 at) {
  if (at >= region.tokens.size()) return std::nullopt;
  const auto& token = region.tokens[at];
  if (token.kind != lex::Tk::string_lit || (token.flags & lex::tok_flag::continued)) return std::nullopt;
  const auto& literal = region.literal(token);
  if (literal.bad || literal.raw || literal.encoding != lex::Encoding::ordinary ||
      literal.ud_suffix != lex::no_name) return std::nullopt;
  do { ++at; } while (at < region.tokens.size() && region.tokens[at].kind == lex::Tk::string_lit &&
                       (region.tokens[at].flags & lex::tok_flag::continued));
  return at;
}

std::optional<ast::QualType> enum_pointee(const ast::Interners& in, ast::QualType type) {
  if (!ast::is_pointer(in, type)) return std::nullopt;
  const auto pointee = in.canonical(ast::pointee_of(in, type));
  if (!in.types.is<ast::TEnum>(pointee)) return std::nullopt;
  return pointee;
}

bool record_pointer(const ast::Interners& in, ast::QualType type) {
  return ast::is_pointer(in, type) && in.types.is<ast::TClass>(in.canonical(ast::pointee_of(in, type)));
}

// N3096 §§6.5.2.2, 6.8.6.4. Keep the declared integer rank through
// parameter binding, the call and the return, independent of record ABI.
bool admitted_callback_integer(const ast::Interners& in, ast::QualType type) {
  const auto builtin = ast::builtin_of(in, type);
  return ast::cv_of(type) == ast::Cv::none &&
         (builtin == ast::Builtin::int_ || builtin == ast::Builtin::long_long);
}

// N3096 §§6.5.2.2, 6.7.6.3/11, 6.9.1. Calls and definitions need the visible layout.
// The shared by-value mask holds 32 slots for a direct scalar result.
bool admitted_record_parameter(ast::Interners& in, const ast::TFunction& function, ast::QualType type,
                               const StructureCopyLimits* record) {
  // The common IR entry counts the result object before the declared
  // parameters, even when the target returns the structure in registers.
  const bool result_object = in.types.is<ast::TClass>(function.ret);
  const auto capacity = result_object ? 31u : 32u;
  return record && record->integer_parameter_shape && !function.variadic &&
         in.seqs.size(function.params) <= capacity &&
         (result_object || admitted_callback_integer(in, function.ret)) &&
         sema::Sema::cv_within(ast::cv_of(in.canonical(type)), ast::Cv::const_);
}

// A parameter has an incoming object. A local under construction
// hides outer declarations but cannot yet supply a record operand.
static bool bound_record_object(const ast::Interners& in, const ast::LocalRec& local) {
  return in.types.is<ast::TClass>(in.canonical(local.type)) &&
         ((local.flags & sema::local_flag::parameter) ||
          (local.decl != ast::NodeId::none &&
           (ast::kind_of(local.decl) == ast::Nodes::index_of<ast::LocalVar>() ||
            ast::kind_of(local.decl) == ast::Nodes::index_of<ast::StaticVar>())));
}

// N3096 §§6.2.4, 6.3.2.1/2. A parameter has an incoming value.
// An automatic object's slot exists even during its initializer.
// Require a completed declaration whose initialization cannot be skipped.
bool readable_automatic(const ast::LocalRec& local) {
  if (!sema::Sema::cv_within(ast::cv_of(local.type), ast::Cv::const_)) return false;
  if (local.flags & sema::local_flag::parameter) return true;
  return local.decl != ast::NodeId::none && ast::kind_of(local.decl) == ast::Nodes::index_of<ast::LocalVar>() &&
         !(local.flags & (ast::local_flag::indeterminate | ast::local_flag::bypass_indeterminate));
}

bool record_double_pointer(const ast::Interners& in, ast::QualType type) {
  return ast::is_pointer(in, type) && record_pointer(in, ast::pointee_of(in, type));
}

// N3096 §§6.3.2.3, 6.5.2.2. An allocator returns an ordinary
// void pointer. Keep pointee qualification distinct from pointer cv.
static bool void_pointer_result(const ast::Interners& in, ast::QualType type,
                                ast::Cv allowed_pointee = ast::Cv::none) {
  type = in.canonical(type);
  if (!ast::is_pointer(in, type) || ast::cv_of(type) != ast::Cv::none) return false;
  const auto pointee = in.canonical(ast::pointee_of(in, type));
  return ast::is_void(in, pointee) && sema::Sema::cv_within(ast::cv_of(pointee), allowed_pointee);
}

// N3096 §§6.5.2.2, 6.8.6.4. The call and return conversions use the
// declared type. Forwarding an opaque pointer needs no pointee layout.
bool admits_record_forwarding(const ast::Interners& in, ast::QualType result) {
  result = in.canonical(result);
  // The return conversion is independent of the record pointer
  // parameter, including a ptrdiff_t result from two pointer members.
  return ast::cv_of(result) == ast::Cv::none &&
         (ast::is_void(in, result) || admitted_integer_value(in, result) ||
          void_pointer_result(in, result, ast::Cv::const_) ||
          (ast::is_pointer(in, result) && admitted_integer_object(in, ast::pointee_of(in, result))));
}

bool admitted_call_pointer(const ast::Interners& in, ast::QualType type) {
  if (!ast::is_pointer(in, type)) return false;
  do {
    if (!sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_)) return false;
    type = ast::pointee_of(in, type);
  } while (ast::is_pointer(in, type));
  // The adjusted parameter may point to a complete row. Its
  // qualification is the qualification of its innermost element.
  const bool fixed_row = ast::is_array(in, type);
  while (ast::is_array(in, type)) {
    const auto row = in.types.get<ast::TArray>(in.canonical(type));
    if (row.bound == ast::ConstId::none) return false;
    type = row.elem;
  }
  return admitted_integer_object(in, type) ||
         (!fixed_row && ast::is_void(in, type) && sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_));
}

bool admitted_local_pointer(const ast::Interners& in, ast::QualType type) {
  if (admitted_call_pointer(in, type)) return true;
  if (!ast::is_pointer(in, type) || !sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_)) return false;
  const auto element = in.canonical(ast::pointee_of(in, type));
  return sema::Sema::cv_within(ast::cv_of(element), ast::Cv::const_) &&
         ast::builtin_of(in, ast::without_cv(element)) == ast::Builtin::double_;
}

bool admitted_integer_value(const ast::Interners& in, ast::QualType type) {
  const auto b = ast::builtin_of(in, type);
  return ast::cv_of(type) == ast::Cv::none && b &&
         (*b == ast::Builtin::bool_ || *b == ast::Builtin::char_ ||
          ast::is_standard_signed(*b) || ast::is_standard_unsigned(*b));
}

bool admitted_integer_object(const ast::Interners& in, ast::QualType type) {
  return sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_) &&
         admitted_integer_value(in, ast::without_cv(type));
}

bool admitted_scalar_object(const ast::Interners& in, ast::QualType type) {
  return admitted_integer_object(in, type) || admitted_call_pointer(in, type);
}

bool admitted_array_element(const ast::Interners& in, ast::QualType type) {
  // N3096 §§6.3.2.1, 6.7.6.2, 6.7.8. Apply the same decay budget
  // to a typedef as to its corresponding written array declarator.
  return admitted_scalar_object(in, type) && pointer_depth(in, type) < max_pointer_depth;
}

// N3096 §§6.3.2.1, 6.5.16. Check the object designated by the
// expression, independently of how the lvalue was formed.
bool modifiable_scalar(const ast::Interners& in, const IntExpression& object) {
  return object.category == ast::ValueCategory::lvalue &&
         ((!sema::Types::is_const(object.type) && admitted_integer_value(in, ast::without_cv(object.type))) ||
          (ast::cv_of(object.type) == ast::Cv::none && admitted_local_pointer(in, object.type)));
}

namespace {

using ast::u32;
using lex::Tk;
using sema::BinaryPrecedence;

bool supported_ordinary_character_spelling(std::string_view spelling) {
  if (spelling.size() < 3 || spelling.front() != '\'' || spelling.back() != '\'') return false;
  const auto body = spelling.substr(1, spelling.size() - 2);
  if (body.size() == 1) return body.front() >= ' ' && body.front() <= '~';
  if (body.front() != '\\') return false;
  const char escape = body[1];
  // The shared lexer has already decoded and checked the spelling of this single unit.
  // Admit traditional escapes here, including undelimited octal and hexadecimal escapes.
  if (escape >= '0' && escape <= '7') return true;
  if (escape == 'x') return body.size() > 2 && body[2] != '{';
  return body.size() == 2 && std::string_view("'\"?\\abfnrtv").contains(escape);
}

using Expression = std::expected<IntExpression, IntExpressionError>;

// Read a glvalue at its own type before converting. A written cast also
// retains its type-name span when the source and destination types agree.
ast::NodeId scalar_conversion(ast::Builder& builder, IntExpression from, ast::QualType to,
                              ast::ConversionKind conversion, u32 prefix = 0) {
  auto value = from.node;
  const auto width = builder.width(value);
  if (from.category != ast::ValueCategory::prvalue) {
    // The read drops top-level qualifiers (both drafts §6.3.2.1/2).
    from.type = ast::without_cv(from.type);
    value = builder.add(ast::builtin_conversion(value, ast::ConversionKind::lvalue_to_rvalue, from.type,
                                                ast::ValueCategory::prvalue, from.bit_width), width);
  }
  if (!prefix && from.type == to && (conversion == ast::ConversionKind::integral ||
                                      conversion == ast::ConversionKind::floating)) return value;
  auto node = ast::builtin_conversion(value, conversion, to);
  node.operand.at = prefix;
  return builder.add(node, prefix + width);
}

// N3096 §6.6/3. Check eligibility after type checking and selection
// of generic associations. Commit the closed tree once, even for wide
// expressions. Only the shared evaluator can prove an arm is skipped.
// An explicit stack also keeps the walk off the recursive parse path.
std::optional<u32> evaluated_comma(ast::Interners& in, const ast::Target& target, ast::Compatibility mode,
                                   ast::NodeId root, u32 begin) {
  std::vector<ast::Child> work{{root, begin}};
  std::optional<u32> first;
  while (!work.empty()) {
    const auto [id, at] = work.back();
    work.pop_back();
    if (first && at >= *first) continue;
    const ast::Red node(in.ast, id, at);
    const auto visit = [&](ast::Child child) { work.push_back({child.id, at + child.at}); };
    const auto truth = [&](ast::Child test) {
      return sema::evaluate_closed_predicate(in, target, mode, test.id, {{}, at + test.at});
    };
    if (node.is<ast::Conditional>()) {
      const auto branch = node.get<ast::Conditional>();
      visit(branch.condition);
      const auto taken = truth(branch.condition);
      if (!taken || *taken) visit(branch.then_);
      if (!taken || !*taken) visit(branch.else_);
    } else if (node.is<ast::OrderedBinary>()) {
      const auto op = node.get<ast::OrderedBinary>();
      visit(op.lhs);
      if (op.op == ast::OrderedOp::comma) {
        const auto comma = at + op.rhs.at - 1;
        if (!first || comma < *first) first = comma;
      } else if (op.op == ast::OrderedOp::logical_and || op.op == ast::OrderedOp::logical_or) {
        const auto left = truth(op.lhs);
        if (!left || *left == (op.op == ast::OrderedOp::logical_and)) visit(op.rhs);
      } else {
        visit(op.rhs);
      }
    } else {
      node.for_each_child([&](const ast::Red& child) { work.push_back({child.id(), child.offset()}); });
    }
  }
  return first;
}

std::optional<u32> compound_literal_brace(const pp::Region& region, u32 begin, u32 end) {
  if (end - begin < 3 || region.tokens[begin].kind != Tk::l_paren) return std::nullopt;
  const auto first = region.tokens[begin + 1].kind;
  if (!lex::is_keyword(first) && first != Tk::identifier) return std::nullopt;
  for (u32 pos = begin + 2; pos < end; ++pos) {
    const auto kind = region.tokens[pos].kind;
    if (kind == Tk::r_paren)
      return pos + 1 < end && region.tokens[pos + 1].kind == Tk::l_brace ? std::optional{pos + 1} : std::nullopt;
    if (!lex::is_keyword(kind) && kind != Tk::identifier && kind != Tk::star &&
        kind != Tk::l_square && kind != Tk::r_square && kind != Tk::int_lit)
      break;
  }
  return std::nullopt;
}

struct CallSite {
  const IntExpression* indirect = nullptr;
  bool designator_effect = false;
  bool record_value = false;
  std::optional<ast::QualType> enum_formal = std::nullopt;
};

class Parser {
public:
  Parser(ast::Interners& in, ast::Builder& builder, const ast::Target& target, const pp::Region& region,
         u32 begin, u32 end, std::optional<ResolveIntLocal> resolve, const IntCallContext* calls)
      : in_(in), builder_(builder), target_(target), region_(region), pos_(begin), end_(end), resolve_(resolve), calls_(calls) {}

  u32 next() const { return pos_; }

  Expression run(ExpressionUse use, bool stop_at_comma = false) {
    const auto complete = [&] { return pos_ == end_ || (stop_at_comma && kind() == Tk::comma); };
    u32 depth = 0;
    // N3096 §§6.8.3, 6.8.5.3. Discarding a result does not restrict
    // its operators. Only a root void call or cast needs context here.
    if (use == ExpressionUse::discarded_operation) discarded_root_ = pos_;
    int_destination_ = (use == ExpressionUse::returned_value || use == ExpressionUse::integer_value) &&
                       calls_ && calls_->destination &&
                       ast::without_cv(*calls_->destination) == ast::builtin(in_, ast::Builtin::int_);
    constant_ = use == ExpressionUse::integer_constant || use == ExpressionUse::constant_prefix;
    // N3096 §§6.8.4.1, 6.8.5. An entire controlling expression can
    // be a pointer. A subexpression still needs its own operator.
    if (use == ExpressionUse::scalar_condition) {
      condition_projection_ = calls_ != nullptr;
      if (calls_ && calls_->enum_call) enum_guard_start_ = pos_;
      if (const auto name = direct_name(NameUse::truth); name && name->after == end_)
        comparison_site_ = record_operand_site_ = name->token;
    }
    if (use == ExpressionUse::integer_call) {
      const auto name = call_designator();
      if (!name)
        return Expression(std::unexpect, pos_, IntExpressionProblem::unsupported_nested_call,
                          DirectIntCallProblem::unsupported_designator);
      root_ = pos_;
      ++frames_;
      auto result = call(depth, *name);
      --frames_;
      if (result && !complete())
        return Expression(std::unexpect, pos_, IntExpressionProblem::unsupported_token,
                          DirectIntCallProblem::unexpected_token_after_call);
      return result;
    }
    const auto begin = pos_;
    // N3096 §6.8.6.4/3. Read the source object before its lifetime ends.
    // The common Return lowering initializes the caller's result object.
    if (use == ExpressionUse::returned_value && calls_ && calls_->destination &&
        in_.types.is<ast::TClass>(in_.canonical(*calls_->destination)))
      return structure_value(in_.canonical(*calls_->destination), depth, CopyUse::result);
    // N3096 §6.7.10/14. A single compatible expression initializes
    // the new object directly, including any const subobjects.
    if (use == ExpressionUse::integer_value && calls_ && calls_->destination &&
        in_.types.is<ast::TClass>(in_.canonical(*calls_->destination))) {
      using enum IntExpressionProblem;
      const auto type = in_.canonical(*calls_->destination);
      // N3096 §6.7.10. A union subobject can take a whole union
      // value. Copy the representation without choosing a member.
      const auto* limits = calls_->lookup_member ? calls_->lookup_member->complete_record(type, true) : nullptr;
      if (!limits) return failure(incompatible_structure_initializer);
      if (limits->flexible && kind() != Tk::star && kind() != Tk::identifier)
        return failure(unsupported_flexible_structure_copy);
      if (sema::Types::is_volatile(type) || limits->volatile_member)
        return Expression(std::unexpect, pos_, unsupported_volatile_structure_initializer, std::nullopt,
                          std::nullopt, limits->volatile_member);
      return structure_value(ast::without_cv(type), depth, CopyUse::initialization);
    }
    // N3096 §§6.5.2.2, 6.7.10, 6.8.6.4. Initializing and returning
    // an enum both convert as for assignment. Only the outer call
    // inherits that destination, never a nested argument.
    if ((use == ExpressionUse::integer_value || use == ExpressionUse::returned_value) &&
        calls_ && calls_->enum_call && calls_->destination && in_.types.is<ast::TEnum>(*calls_->destination))
      enum_result_site_.emplace(pos_, ast::without_cv(*calls_->destination));
    // N3096 §§6.3.2.1, 6.8.6.4. A named function decays identically
    // in initializers and returns. Nulls use ordinary pointer conversion.
    if ((use == ExpressionUse::integer_value || use == ExpressionUse::returned_value) && calls_ && calls_->destination &&
        callback_pointer(*calls_->destination)) {
      // Keep the explicit address operator for &f. As in a store,
      // it suppresses decay and may never name a null enumerator.
      if ((kind() == Tk::identifier && pos_ + 1 == end_) ||
          (kind() == Tk::amp && end_ - pos_ == 2 && region_.tokens[pos_ + 1].kind == Tk::identifier))
        return callback_designator(*calls_->destination);
      // N3096 §§6.5.2.2, 6.7.10/12. Only the outer call in an
      // automatic initializer may supply a stored function pointer.
      // File and static evaluation have no local resolver.
      if (use == ExpressionUse::integer_value && resolve_) callback_initializer_site_ = pos_;
    }
    // N3096 §§6.5.2.2, 6.5.4, 6.7.10/12. A call supplying a
    // record pointer initializer uses the same conversion as a first
    // store. Probe without consuming an ordinary grouped operand.
    const bool cast_return = use == ExpressionUse::returned_value && kind() == Tk::l_paren;
    if ((use == ExpressionUse::integer_value || cast_return) && calls_ && calls_->destination &&
        record_pointer(in_, *calls_->destination)) {
      auto callee = pos_;
      if ((kind() != Tk::l_paren || record_cast_type(callee)) && callee < end_ &&
          region_.tokens[callee].kind == Tk::identifier &&
          (callee + 1 == end_ ? !cast_return && callee != pos_ : region_.tokens[callee + 1].kind == Tk::l_paren))
        return converted_record_store(ast::without_cv(*calls_->destination), depth, false);
      if (cast_return) return failure(IntExpressionProblem::record_store_value);
    }
    // N3096 §§6.7.10/12, 6.5.16.1. Read a link as for a member
    // store. Literal nulls follow the ordinary expression path below.
    if (use == ExpressionUse::integer_value && calls_ && calls_->destination &&
        record_pointer(in_, *calls_->destination) && (link_start() || kind() == Tk::star)) {
      auto value = link_value(depth, FieldUse::link_value);
      if (!value) return value;
      if (!complete()) return invalid_continuation();
      return pointer_store_value(*value, *calls_->destination, begin);
    }
    // N3096 §6.6. A constant-expression ends at the conditional level.
    // Leave even a stray '=' for the caller's delimiter diagnostic.
    auto expr = use == ExpressionUse::constant_prefix ? expression(depth)
              : stop_at_comma ? assignment(depth) : comma_expression(depth);
    if (!expr) return expr;
    if (use == ExpressionUse::discarded_operation) {
      if (complete()) return expr;
      // Preserve the step diagnostic for a root update only. An update
      // inside the RHS of a store does not turn the store into a step.
      auto node = expr->node;
      while (ast::kind_of(node) == ast::Nodes::index_of<ast::Paren>())
        node = builder_.get<ast::Paren>(node).operand.id;
      if (ast::kind_of(node) == ast::Nodes::index_of<ast::Unary>()) {
        using enum ast::UnaryOp;
        const auto op = builder_.get<ast::Unary>(node).op;
        if (op == pre_inc || op == pre_dec || op == post_inc || op == post_dec)
          return std::unexpected(IntExpressionError{pos_, IntExpressionProblem::unsupported_token, std::nullopt, begin});
      }
      return failure(IntExpressionProblem::unsupported_token);
    }
    if (has_constant_comma_) {
      const auto mode = calls_ ? calls_->compatibility : ast::Compatibility::spec;
      if (const auto at = evaluated_comma(in_, target_, mode, builder_.commit(expr->node), begin))
        return failure_at(*at, IntExpressionProblem::unsupported_infix_operator);
    }
    // The conditional parser consumes its own colons, including nested
    // selections. The caller checks the delimiter after a constant prefix.
    if (use != ExpressionUse::constant_prefix && !complete()) return invalid_continuation();
    const auto destination = calls_ ? calls_->destination : std::nullopt;
    if (callback_initializer_site_ && callback_pointer(expr->type))
      return callback_value(*expr, *destination, begin, std::nullopt);
    if (destination && ast::is_pointer(in_, *destination))
      return pointer_store_value(*expr, *destination, begin);
    if (destination && boolean_destination(*destination))
      return IntExpression{integer_store_value(in_, builder_, *expr, *destination), ast::without_cv(*destination)};
    if (use == ExpressionUse::scalar_condition) {
      // N3096 §§6.2.5, 6.3.1.2, 6.8.4.1, 6.8.5. The scalar types
      // include nullptr_t. A switch still requires an integer.
      const auto type = ast::builtin(in_, ast::Builtin::bool_);
      return IntExpression{scalar_truth_value(builder_, *expr, type), type};
    }
    if (is_nullptr(*expr))
      return failure_at(*expr->constant_token, IntExpressionProblem::unsupported_literal_type);
    if (ast::is_pointer(in_, expr->type))
      return failure_at(root_, IntExpressionProblem::unsupported_identifier_operand);
    if (destination)
      return IntExpression{integer_store_value(in_, builder_, *expr, *destination), ast::without_cv(*destination)};
    return expr;
  }

private:
  Tk kind() const { return pos_ == end_ ? Tk::eof : region_.tokens[pos_].kind; }
  // N3096 §§6.3.2.2, 6.5.15, 6.5.17. Permission applies to the whole
  // operand only. Never propagate it into an argument or a binary RHS.
  enum class VoidEnd { comma, group, middle, operand, sizeof_operand };
  struct VoidContext {
    u32 start;
    VoidEnd end;
  };

  Expression with_void(VoidEnd end, auto parse) {
    const auto saved = std::exchange(void_context_, VoidContext{pos_, end});
    auto value = parse();
    void_context_ = saved;
    return value;
  }

  bool accepts_void(u32 start) const {
    return discarded_root_ == start || (void_context_ && void_context_->start == start);
  }

  bool void_operand(u32 start) const {
    if (discarded_root_ == start) return kind() == Tk::eof || kind() == Tk::comma;
    if (!void_context_ || void_context_->start != start) return false;
    if (kind() == Tk::comma) return true;
    switch (void_context_->end) {
      // N3096 §6.5.3.4. Let sizeof diagnose the incomplete operand
      // after parsing its type, regardless of the following operator.
      case VoidEnd::sizeof_operand: return kind() != Tk::l_square && !step(kind());
      case VoidEnd::comma: return false;
      case VoidEnd::group: return kind() == Tk::r_paren;
      case VoidEnd::middle: return kind() == Tk::colon;
      // The enclosing cast or conditional checks its own continuation.
      case VoidEnd::operand: return kind() == Tk::r_paren || kind() == Tk::colon || kind() == Tk::eof;
    }
    return false;
  }

  static Expression failure_at(u32 at, IntExpressionProblem problem) {
    return Expression(std::unexpect, at, problem);
  }

  Expression failure(IntExpressionProblem problem) const {
    return failure_at(pos_, problem);
  }

  Expression invalid_continuation(IntExpressionProblem fallback = IntExpressionProblem::unsupported_token) const {
    using enum IntExpressionProblem;
    if (sema::common_binary_operator(kind()) || sema::assignment_operator(kind()) || kind() == Tk::comma)
      return failure(unsupported_infix_operator);
    return failure(fallback);
  }

  IntExpression integer_literal(ast::Builtin builtin, ast::u64 value, u32 width) {
    const auto literal = sema::integer_literal_node(in_, target_, builtin, value);
    return {builder_.add(literal, width), literal.info.type};
  }

  // N3096 §6.4.4.2. Phase 7 has already checked the spelling and
  // reported range diagnostics. Keep the rounded value, including
  // infinity and zero, for both stores and comparisons.
  Expression double_literal() {
    const auto& lit = region_.literal(region_.tokens[pos_]);
    const auto format = target_[ast::Builtin::double_].format;
    if (lit.float_suffix != lex::FloatSuffix::none || lit.bad || format != ast::FloatFormat::binary64)
      return failure(IntExpressionProblem::unsupported_literal_type);
    const auto type = ast::builtin(in_, ast::Builtin::double_);
    const auto value = ast::float_value(in_, target_, type, sema::floating_literal_bits(lit, format));
    ++pos_;
    const ast::Literal node{{type, ast::ValueCategory::prvalue, 0}, value};
    return IntExpression{builder_.add(node, 1), type};
  }

  IntExpression integer_value(ast::Builtin builtin, ast::u64 value) {
    ++pos_;
    return integer_literal(builtin, value, 1);
  }

  Expression character_constant() {
    using enum IntExpressionProblem;
    const auto& literal = region_.literal(region_.tokens[pos_]);
    if (literal.encoding != lex::Encoding::ordinary) return failure(unsupported_character_prefix);
    if (literal.ud_suffix != lex::no_name) return failure(unsupported_character_spelling);
    if (literal.multichar) return failure(unsupported_multicharacter_constant);
    if (literal.value > 0xff ||
        std::ranges::any_of(literal.spelling, [](unsigned char byte) { return byte >= 0x80; }))
      return failure(unsupported_character_code_unit);
    if (literal.bad) return failure(invalid_character_constant);
    if (!supported_ordinary_character_spelling(literal.spelling)) return failure(unsupported_character_spelling);

    // An integer character constant has type int (N3096 §6.4.4.4/11,
    // N3220 §6.4.4.5/11). The shared lexer supplies the ordinary UTF-8 code unit.
    // Numeric escapes denote a byte. Interpret it as plain char before
    // promotion to int, independent of the host compiler's char mode.
    const auto value = target_.char_signed && literal.value >= 0x80
                           ? literal.value | ~ast::u64{0xff} : literal.value;
    return integer_value(ast::Builtin::int_, value);
  }

  // Bound the source tree traversed by recursive consumers even when parsing
  // a flat chain iteratively (#4071). Count a path, so balanced expressions can
  // be wide. Both drafts §5.2.4.1 require at least 63 parenthesized levels.
  static constexpr u32 max_depth = 128;

  // N3096 §§6.3.2.3, 6.5.9, 6.5.16.1. Only the immediate pointees
  // can differ in qualification or pair with void. In particular int **
  // converts to int *const *, but not to const int *const * or void **.
  bool same_unqualified(ast::QualType a, ast::QualType b) const {
    sema::Types types(in_, target_);
    return types.object_unqualified(a) == types.object_unqualified(b);
  }

  bool preserves_cv(ast::QualType from, ast::QualType to) const {
    sema::Types types(in_, target_);
    return sema::Sema::cv_within(types.object_cv(from), types.object_cv(to));
  }

  bool matching_pointees(ast::QualType a, ast::QualType b) const {
    // N3096 §6.3.2.3/1. A void pointer interconverts with object
    // pointers only. A function pointer is not an object pointer.
    return same_unqualified(a, b) || (ast::is_void(in_, a) && !ast::is_function(in_, b)) ||
           (ast::is_void(in_, b) && !ast::is_function(in_, a));
  }

  // Preserve pointer designators until the enclosing operator either
  // stores to the object or requests its unqualified value (§6.3.2.1/2).
  IntExpression pointer_value(IntExpression object) {
    if (object.category != ast::ValueCategory::lvalue || !ast::is_pointer(in_, object.type)) return object;
    const auto type = ast::without_cv(object.type);
    const auto read = ast::builtin_conversion(object.node, ast::ConversionKind::lvalue_to_rvalue, type);
    return {builder_.add(read, builder_.width(object.node)), type};
  }

  ast::NodeId convert_pointer(IntExpression from, ast::QualType to, u32 prefix = 0) {
    if (!prefix && from.type == to) return from.node;
    const auto kind = same_unqualified(ast::pointee_of(in_, from.type), ast::pointee_of(in_, to))
                          ? ast::ConversionKind::qualification : ast::ConversionKind::pointer;
    return scalar_conversion(builder_, from, to, kind, prefix);
  }

  // N3096 §§6.3.1.2, 6.5.16.1. Among integer destinations, only
  // bool accepts an object pointer or nullptr by assignment conversion.
  bool boolean_destination(ast::QualType type) const {
    return ast::builtin_of(in_, type) == ast::Builtin::bool_;
  }

  bool is_nullptr(const IntExpression& value) const {
    return value.constant_token && region_.tokens[*value.constant_token].kind == Tk::kw_nullptr;
  }

  bool integer_constant_zero(IntExpression value) {
    const auto mode = calls_ ? calls_->compatibility : ast::Compatibility::spec;
    const auto result = checked_integer_operand(in_, target_, mode, builder_, value, {});
    return result && ast::wide::is_zero(ast::int_bits(in_, *result));
  }

  // Both drafts §6.3.2.3/3–4. Retain the original typed operand and
  // source span below the conversion to the exact destination pointer.
  std::optional<IntExpression> null_pointer(IntExpression value, ast::QualType to, u32 prefix = 0) {
    if (value.constant_token) {
      const auto& token = region_.tokens[*value.constant_token];
      if (token.kind == Tk::int_lit && region_.literal(token).value != 0) return std::nullopt;
    } else if (!integer_constant_zero(value)) {
      return std::nullopt;
    }
    auto conversion = ast::builtin_conversion(value.node, ast::ConversionKind::null_pointer, to);
    conversion.operand.at = prefix;
    return IntExpression{builder_.add(conversion, prefix + builder_.width(value.node)), to};
  }

  bool dereferenced_slot(const IntExpression& value) const {
    return ast::kind_of(value.node) == ast::Nodes::index_of<ast::Unary>() &&
           builder_.get<ast::Unary>(value.node).op == ast::UnaryOp::deref &&
           !sema::Types::is_volatile(value.type);
  }

  Expression pointer_store_value(IntExpression value, ast::QualType destination, u32 at, bool member = false) {
    using enum IntExpressionProblem;
    const auto type = ast::without_cv(destination);
    if (const auto converted = null_pointer(value, type)) return *converted;
    if (value.constant_token && !member) return failure_at(*value.constant_token, nonzero_pointer_assignment);
    // N3096 §§6.5.16.1, 6.7.10/12. The destination determines the
    // conversion even when grouping bypasses the simple link reader.
    if (record_pointer(in_, type)) {
      // Link values either read a designator once or use an address
      // directly. Both go through the same pointee compatibility check.
      const auto kind = ast::kind_of(value.node);
      const bool unary = kind == ast::Nodes::index_of<ast::Unary>();
      const bool read = value.category == ast::ValueCategory::lvalue &&
                        (kind == ast::Nodes::index_of<ast::LocalRef>() || kind == ast::Nodes::index_of<ast::DeclRef>() ||
                         kind == ast::Nodes::index_of<ast::Member>() || dereferenced_slot(value));
      const bool address = unary && builder_.get<ast::Unary>(value.node).op == ast::UnaryOp::address_of;
      // N3096 §6.3.2.1/3. A decayed array already supplies a pointer
      // value. Check its element type and qualifiers below as for &a[0].
      if (!record_pointer(in_, value.type) || (!read && !address && !value.array_type && !value.direct_call()))
        return failure_at(at, unsupported_pointer_assignment);
    } else if (member && !ast::is_pointer(in_, value.type)) {
      return failure_at(at, unsupported_member_assignment_value);
    }
    if (!ast::is_pointer(in_, value.type)) return failure_at(at, unsupported_pointer_assignment);
    const auto from = ast::pointee_of(in_, value.type);
    const auto to = ast::pointee_of(in_, type);
    if (!preserves_cv(from, to)) return failure_at(at, unsupported_pointer_assignment);
    // N3096 §§6.2.7, 6.3.2.3, 6.5.16.1. Check the immediate referents.
    // Keep nominal equality in convert_pointer so that distinct record
    // types receive a typed pointer conversion, preserving the address.
    // N3096 §§6.2.7, 6.5.16.1. The immediate referent can be
    // compatible without being identical. Do not recurse through a
    // second star or erase the distinction between two enum tags.
    const bool enum_pair = calls_ && calls_->lookup_enum_integer &&
        (in_.types.is<ast::TEnum>(ast::without_cv(from)) || in_.types.is<ast::TEnum>(ast::without_cv(to))) &&
        enum_composite(in_, calls_->compatibility, *calls_->lookup_enum_integer,
                       ast::without_cv(from), ast::without_cv(to)).has_value();
    if (!matching_pointees(from, to) && !enum_pair) {
      if (!calls_ || !calls_->lookup_member || !record_pointer(in_, value.type) || !record_pointer(in_, type))
        return failure_at(at, unsupported_pointer_assignment);
      const auto match = calls_->lookup_member->compare(ast::without_cv(from), ast::without_cv(to));
      if (match == RecordMatch::unsupported) return failure_at(at, unsupported_record_compatibility);
      if (match != RecordMatch::compatible) return failure_at(at, unsupported_pointer_assignment);
    }
    return IntExpression{convert_pointer(pointer_value(value), type), type};
  }

  // N3096 §§6.5.1, 6.5.2.2. Parentheses preserve a designator.
  // Recognize only a balanced group around a single name. In particular
  // (f(x)) is an ordinary grouped expression, not a grouped designator.
  struct DirectName { u32 token, after; bool over_depth = false; bool dereferenced = false; };

  std::optional<DirectName> call_designator() const {
    // N3096 §§6.5.2.2, 6.5.3.2. Parentheses make the indirection
    // part of the callee. In *cb(x) it applies to the result instead.
    const auto& tokens = region_.tokens;
    if (end_ - pos_ >= 5 && kind() == Tk::l_paren && tokens[pos_ + 1].kind == Tk::star &&
        tokens[pos_ + 2].kind == Tk::identifier && tokens[pos_ + 3].kind == Tk::r_paren &&
        tokens[pos_ + 4].kind == Tk::l_paren)
      return DirectName{pos_ + 2, pos_ + 4, false, true};
    return direct_name();
  }

  enum class NameUse { ordinary, equality, truth, address, generic_function };
  std::optional<DirectName> direct_name(NameUse use = NameUse::ordinary) const {
    u32 cursor = pos_;
    while (cursor < end_ && region_.tokens[cursor].kind == Tk::l_paren) {
      if (cursor - pos_ == max_depth) return std::nullopt;
      ++cursor;
    }
    // For equality the operand site of &((x)) is the ampersand.
    // Unary analysis checks the addressable object and its lifetime.
    const auto site = cursor;
    const bool generic = use == NameUse::generic_function;
    const bool address = (use == NameUse::equality || generic) && cursor < end_ &&
                         region_.tokens[cursor].kind == Tk::amp;
    if (address) {
      ++cursor;
      while (cursor < end_ && region_.tokens[cursor].kind == Tk::l_paren) {
        if (cursor - pos_ > max_depth) return std::nullopt;
        ++cursor;
      }
    }
    if (cursor == end_ || region_.tokens[cursor].kind != Tk::identifier) return std::nullopt;
    const auto identifier = cursor;
    auto groups = cursor - pos_ - unsigned(address);
    ++cursor;
    // N3096 §§6.5.2.1, 6.5.3.2, 6.5.9. For &name[index] look
    // through one subscript before checking operand precedence. Leave
    // index analysis and evaluation to the ordinary postfix path.
    const auto skip_subscript = [&] {
      const auto close = expression_end(std::span(region_.tokens).first(end_), cursor + 1, Tk::r_square, false);
      if (close == end_ || region_.tokens[close].kind != Tk::r_square) return false;
      cursor = close + 1;
      return true;
    };
    if (!generic && address && cursor == site + 2 && cursor < end_ && region_.tokens[cursor].kind == Tk::l_square &&
        !skip_subscript()) return std::nullopt;
    // Equality, truth tests and address formation can follow a bounded arrow chain.
    // Equality permits a typed null, (Alias)0. A cast's
    // opening parenthesis belongs to the type, not to a group.
    if (!generic && !address && use != NameUse::ordinary && end_ - cursor >= 2 &&
        (region_.tokens[cursor].kind == Tk::arrow ||
         (use != NameUse::truth && region_.tokens[cursor].kind == Tk::period)) &&
        region_.tokens[cursor + 1].kind == Tk::identifier) {
      cursor += 2;
      u32 fields = 1;
      // For table.rows[i].next the comparison applies to the final
      // field. Leave the index and the field lookup to postfix().
      if (use == NameUse::equality && cursor < end_ && region_.tokens[cursor].kind == Tk::l_square) {
        if (!skip_subscript() || end_ - cursor < 2 || region_.tokens[cursor].kind != Tk::period ||
            region_.tokens[cursor + 1].kind != Tk::identifier) return std::nullopt;
        ++fields;
        cursor += 2;
      }
      // Count member selections, never tokens in a skipped index.
      // A long shallow index must still pass the operand precedence check.
      while (end_ - cursor >= 2 &&
             (region_.tokens[cursor].kind == Tk::arrow ||
              (use == NameUse::address && region_.tokens[cursor].kind == Tk::period)) &&
             region_.tokens[cursor + 1].kind == Tk::identifier) {
        // Let field_member diagnose the first excessive step.
        if (++fields > max_depth) return DirectName{site, cursor, true};
        cursor += 2;
      }
    } else if (!address && use == NameUse::equality && groups && end_ - cursor >= 2 &&
               region_.tokens[cursor].kind == Tk::r_paren && region_.tokens[cursor + 1].kind == Tk::int_lit) {
      --groups;
      cursor += 2;
    }
    for (u32 i = 0; i < groups; ++i) {
      if (cursor == end_ || region_.tokens[cursor].kind != Tk::r_paren) return std::nullopt;
      ++cursor;
    }
    return DirectName{generic ? identifier : site, cursor};
  }

  // N3096 §§6.2.1, 6.3.2.1. A local or parameter hides an outer function.
  // Keep its qualified object until the call or store reads the slot.
  std::optional<IntExpression> callback_slot(ast::NameId name, bool store = false) {
    if (!calls_ || !calls_->find_slot) return std::nullopt;
    const auto slot = (*calls_->find_slot)(name);
    if (!slot) {
      // N3096 §§6.2.1, 6.3.2.1, 6.5.2.2. Lookup respects block
      // hiding. Keep the linked object as an lvalue
      // so the ordinary indirect call reads its current target once.
      if (!calls_->lookup_object) return std::nullopt;
      const auto object = (*calls_->lookup_object)(name);
      if (!object || !callback_pointer(object->info.type) || sema::Types::is_volatile(object->info.type))
        return std::nullopt;
      return IntExpression{builder_.add(*object, 1), object->info.type, object->info.category};
    }
    if (*slot >= calls_->locals.size()) return std::nullopt;
    const auto& local = calls_->locals[*slot];
    // Scope starts before initialization. A pending slot hides an outer
    // function but cannot supply a pointer value for its own initializer.
    if (!callback_pointer(local.type)) return std::nullopt;
    if (!(local.flags & sema::local_flag::parameter)) {
      if (local.decl == ast::NodeId::none || (local.flags & ast::local_flag::bypass_indeterminate))
        return std::nullopt;
      // N3096 §§6.3.2.1, 6.7.10. Designation for a store does not
      // read a value. A subsequent call needs a dominating assignment.
      if ((local.flags & ast::local_flag::indeterminate) && !store &&
          (!calls_->assigned_slot || !(*calls_->assigned_slot)(*slot))) return std::nullopt;
    }
    return int_local_designator(builder_, local.type, *slot);
  }

  std::expected<const ast::DeclSema*, DirectIntCallProblem> visible_function(ast::NameId name) const {
    using enum DirectIntCallProblem;
    if (!calls_ || !calls_->lookup || (calls_->hidden && (*calls_->hidden)(name)))
      return std::unexpected(unsupported_designator);
    const auto* decl = (*calls_->lookup)(name);
    if (!decl || decl->entity == ast::EntityId::none) return std::unexpected(unresolved_function);
    if (decl->kind != ast::DeclKind::function ||
        (decl->linkage != ast::Linkage::internal && decl->linkage != ast::Linkage::external) ||
        !ast::is_function(in_, decl->type))
      return std::unexpected(unsupported_prototype);
    return decl;
  }

  ast::NodeId group_designator(ast::NodeId node, ast::ExprInfo info, u32 begin, u32 token) {
    for (u32 i = begin; i < token; ++i)
      node = builder_.add(ast::Paren{info, {node, 1}, ast::GroupingForm::parenthesized}, builder_.width(node) + 2);
    return node;
  }

  // N3096 §§6.3.2.1/4, 6.9/3,5. Calls and stores retain the same named
  // function beneath decay. Unevaluated uses require no definition.
  ast::NodeId function_pointer_value(ast::NameId name, const ast::DeclSema& decl, u32 begin, u32 token,
                                     bool explicit_address = false) {
    if (!unevaluated_ && calls_->note_use) (*calls_->note_use)(name, token, decl.linkage);
    const auto type = in_.canonical(decl.type);
    const ast::ExprInfo function{type, ast::ValueCategory::lvalue, 0};
    const auto ref = group_designator(builder_.add(ast::DeclRef{function, decl.entity}, 1), function, begin, token);
    // N3096 §6.5.3.2. &f suppresses decay. Keep the address operator
    // and its source width, using the same declaration and use tracking.
    if (explicit_address) {
      const ast::ExprInfo info{ast::pointer_to(in_, type), ast::ValueCategory::prvalue, 0};
      return builder_.add(ast::Unary{info, ast::UnaryOp::address_of, {ref, 1}}, builder_.width(ref) + 1);
    }
    return builder_.add(ast::builtin_conversion(ref, ast::ConversionKind::function_to_pointer,
                                                ast::pointer_to(in_, type)), builder_.width(ref));
  }

  // N3096 §6.5.2.2/8, N3220 §6.5.3.3/8. The function designator
  // and arguments need not be evaluated in source order. Call effect
  // tracking is shared by direct and indirect calls.
  bool context_pointer(ast::QualType type) const {
    return ast::is_pointer(in_, type) && ast::is_void(in_, ast::pointee_of(in_, type)) &&
           admitted_call_pointer(in_, type);
  }

  // N3096 §§6.5.2.2–3. Recognize a whole designator, leaving
  // member lookup, loads and conversions to the ordinary call path.
  // Only a direct link argument can traverse embedded records.
  bool whole_field_argument(bool nested) const {
    if (end_ - pos_ < 4 || kind() != Tk::identifier) return false;
    const auto& tokens = region_.tokens;
    const auto op = tokens[pos_ + 1].kind;
    if (op != Tk::arrow && !(nested && op == Tk::period)) return false;
    for (auto field = pos_ + 2; end_ - field >= 2; field += 2) {
      if (tokens[field].kind != Tk::identifier) return false;
      const auto after = tokens[field + 1].kind;
      if (after == Tk::comma || after == Tk::r_paren) return true;
      if (!nested || after != Tk::period) return false;
    }
    return false;
  }

  // Return the first token after a supported argument. Parsing and
  // parameter conversion still go through the ordinary call path.
  std::optional<u32> callback_argument(ast::QualType param) const {
    const auto& tokens = region_.tokens;
    const auto integer = ast::builtin(in_, ast::Builtin::int_);
    const auto ordinary = [&](u32 at, bool array, bool wide = false) {
      if (!array && tokens[at].kind == Tk::int_lit) return true;
      if (tokens[at].kind != Tk::identifier || !calls_->find_slot) return false;
      const auto name = in_.names.intern(region_.name(tokens[at]));
      const auto slot = (*calls_->find_slot)(name);
      if (!slot || *slot >= calls_->locals.size()) return false;
      const auto& local = calls_->locals[*slot];
      // N3096 §§6.5.2.2, 6.7.10. Lack of a declaration initializer
      // says nothing about a later scalar assignment. Keep the slot
      // metadata and let ordinary operand analysis check the read.
      // This applies to a whole scalar argument. Keep the stricter
      // checks for subscript operands and increment expressions.
      const bool whole = !array && at == pos_ && at + 1 < end_ &&
                         (tokens[at + 1].kind == Tk::comma || tokens[at + 1].kind == Tk::r_paren);
      if (local.entity != ast::EntityId::none || (local.flags & ast::local_flag::bypass_indeterminate) ||
          (!whole && (local.flags & ast::local_flag::indeterminate))) return false;
      auto type = local.type;
      if (array) {
        if (!ast::is_array(in_, type)) return false;
        type = sema::Types(in_, target_).rec(type).inner;
      }
      return !sema::Types::is_volatile(type) &&
             (wide ? admitted_callback_integer(in_, ast::without_cv(type)) : ast::without_cv(type) == integer);
    };
    if (record_pointer(in_, param)) {
      if (kind() == Tk::identifier || kind() == Tk::int_lit) return pos_ + 1;
      if (kind() != Tk::amp || end_ - pos_ < 2 || tokens[pos_ + 1].kind != Tk::identifier)
        return std::nullopt;
      // N3096 §§6.5.2.1–2, 6.5.3.2. Limit the index to effect-free
      // operands. The ordinary subscript checks completeness and builds
      // the address once, without reading the selected element.
      const auto bracket = pos_ + 2;
      if (end_ - bracket < 3 || tokens[bracket].kind != Tk::l_square || !ordinary(bracket + 1, false))
        return bracket;
      auto close = bracket + 2;
      const auto op = tokens[close].kind;
      if ((op == Tk::plus || op == Tk::minus) && end_ - close >= 3 && tokens[close + 1].kind == Tk::int_lit)
        close += 2;
      return tokens[close].kind == Tk::r_square ? close + 1 : bracket;
    }
    if (!admitted_callback_integer(in_, param)) return std::nullopt;
    // N3096 §§6.5.2.4, 6.5.3.1, 6.5.3.3. The ordinary expression
    // parser checks modifiability and records each evaluated update.
    if (end_ - pos_ >= 2) {
      const auto next = tokens[pos_ + 1].kind;
      if (kind() == Tk::minus && next == Tk::int_lit) return pos_ + 2;
      if (step(kind()) && next == Tk::identifier && ordinary(pos_ + 1, false)) return pos_ + 2;
      if (kind() == Tk::identifier && step(next) && ordinary(pos_, false)) return pos_ + 2;
    }
    if (ordinary(pos_, false, param != integer)) return pos_ + 1;
    if (end_ - pos_ >= 4 && tokens[pos_ + 1].kind == Tk::l_square && tokens[pos_ + 3].kind == Tk::r_square &&
        ordinary(pos_, true) && ordinary(pos_ + 2, false)) return pos_ + 4;
    return std::nullopt;
  }

  // N3096 §§6.3.2.1/4, 6.5.3.2. Read a callback pointer once.
  // The grouped function designator decays without a second load.
  // Both callers have checked the closing parenthesis at pos_.
  IntExpression grouped_indirection(IntExpression pointer, u32 begin) {
    auto function = dereference(pointer, begin + 1, 1);
    ++pos_;
    function = grouped(function, begin, 1, ast::GroupingForm::parenthesized);
    const auto type = ast::pointer_to(in_, function.type);
    const auto decay = ast::builtin_conversion(function.node, ast::ConversionKind::function_to_pointer, type);
    return IntExpression{builder_.add(decay, pos_ - begin), type};
  }

  enum class SlotAddress { none, local, field };

  Expression call(u32& depth, DirectName designator, CallSite site = {}) {
    auto [indirect, designator_effect, record_value, enum_formal] = site;
    using enum DirectIntCallProblem;
    std::optional<u32> callee_token;
    const auto fail = [&](u32 at, DirectIntCallProblem problem) {
      return Expression(std::unexpect, at, IntExpressionProblem::unsupported_nested_call, problem,
                        std::nullopt, std::nullopt, callee_token);
    };
    const u32 begin = indirect ? pos_ - builder_.width(indirect->node) : pos_;
    if ((constant_ && !unevaluated_) || !calls_ || (!indirect && !calls_->lookup)) {
      // A function call inside sizeof can be valid even when a closed
      // expression context has no function declarations to type-check it.
      return failure(constant_ && unevaluated_ ? IntExpressionProblem::unsupported_unevaluated_call
                                              : IntExpressionProblem::unsupported_nested_call);
    }
    const auto name = indirect ? ast::NameId{} : in_.names.intern(region_.name(region_.tokens[designator.token]));
    const ast::DeclSema* decl = nullptr;
    // N3096 §§6.2.1, 6.3.2.1, 6.5.2.2. A local or parameter hides an outer
    // function. Preserve parentheses and load its pointer just once,
    // using the same indirect call as a callback field.
    std::optional<IntExpression> parameter;
    if (!indirect) parameter = callback_slot(name);
    if (parameter) {
      if (designator.dereferenced) {
        pos_ = designator.token + 1;
        parameter = grouped_indirection(*parameter, begin);
      } else {
        const ast::ExprInfo info{parameter->type, ast::ValueCategory::lvalue, 0};
        parameter->node = group_designator(parameter->node, info, begin, designator.token);
      }
      indirect = &*parameter;
    }
    if (!indirect) {
      if (designator.dereferenced) return fail(designator.token, unsupported_designator);
      const auto resolved = visible_function(name);
      if (!resolved) return fail(designator.token, resolved.error());
      decl = *resolved;
    }
    if (designator.after == end_ || region_.tokens[designator.after].kind != Tk::l_paren)
      return fail(designator.after, expected_open_paren);
    const auto type = in_.canonical(indirect ? ast::pointee_of(in_, indirect->type) : decl->type);
    const auto fn = in_.types.get<ast::TFunction>(type);
    const auto params = in_.seqs.elements(fn.params);
    // #3883. Check the declaration before permitting null arguments
    // to otherwise opaque pointer parameters (N3096 §6.5.2.2).
    if (!indirect && std::ranges::any_of(params, [&](auto p) { return enum_pointee(in_, p).has_value(); }))
      return fail(designator.token, unsupported_pointer_to_enum_parameter);
    const bool returns_void = ast::is_void(in_, fn.ret);
    const bool discarded_void = returns_void && accepts_void(begin);
    const auto int_type = ast::builtin(in_, ast::Builtin::int_);
    const auto ulong_type = ast::builtin(in_, ast::Builtin::unsigned_long);
    // N3096 §§6.2.7, 6.5.2.2. Resolve direct calls at their point of use.
    // The composite alone cannot reveal an intervening compatible
    // integer declaration. Ask for the visible group's witness.
    const bool enum_guard = enum_guard_start_ == begin;
    // N3096 §§6.5.2.2, 6.5.16.1. A direct argument can consume
    // the nominal prvalue without an intervening integer promotion.
    if (enum_formal && (indirect || !in_.same_type(*enum_formal, fn.ret)))
      return fail(begin, unsupported_argument);
    const bool enum_result = enum_result_site_ && enum_result_site_->first == begin &&
                             in_.same_type(enum_result_site_->second, fn.ret);
    // N3096 §§6.3.1.1, 6.7.10, 6.8.6.4. A signed enum contributes
    // its promoted value to an int initializer or return. Preserve the
    // nominal call itself and any more local assignment destination.
    const auto short_type = ast::builtin(in_, ast::Builtin::short_);
    const auto signed_formal = [&](std::optional<ast::QualType> rep) {
      return rep == int_type || rep == short_type;
    };
    const bool integer_operand = int_destination_ && !enum_formal && !enum_result && !enum_guard &&
        in_.types.is<ast::TEnum>(fn.ret) && calls_->lookup_enum_integer &&
        (signed_integer_signature(in_, type, *calls_->lookup_enum_integer) ||
         (calls_->object_integer && (*calls_->object_integer)(fn.ret) == short_type));
    const bool enum_call = !indirect && begin == designator.token && calls_->enum_call &&
                           (enum_guard || enum_result || enum_formal || integer_operand || discarded_root_ == begin) &&
                           in_.types.is<ast::TEnum>(in_.canonical(fn.ret));
    std::optional<ast::QualType> call_integer;
    if (enum_call) {
      const auto result = (*calls_->enum_call)(name, in_.canonical(fn.ret));
      if (result.distinct)
        return Expression(std::unexpect, begin, IntExpressionProblem::mixed_enum_call_prototypes,
                          std::nullopt, std::nullopt, result.distinct);
      // N3096 §§6.7.2.2, 6.8.6.4. A matching destination supplies
      // its nominal type. Other uses check the group at the call site.
      call_integer = enum_result && ast::cv_of(fn.ret) == ast::Cv::none
          ? enum_representation(fn.ret) : result.argument_integer;
      if (!signed_formal(call_integer)) return failure_at(begin, IntExpressionProblem::unsupported_enum_call_result);
    }
    // N3096 §§6.5.2.2–3, 6.5.16.1. A direct record pointer
    // result must supply either an arrow or the designated store.
    const bool record_result = !indirect && begin == designator.token && record_pointer(in_, fn.ret);
    // N3096 §6.5.2.3 example 1. An ordinary direct record call can
    // supply the object of a dot. Check the suffix after the arguments.
    const bool projection = !indirect && !record_value && in_.types.is<ast::TClass>(fn.ret);
    const bool forwards_records = record_result || projection || enum_call || admits_record_forwarding(in_, fn.ret);
    // N3096 §6.5.2.2. A direct call can supply the designator
    // of a second call. Check each prototype at its own argument list.
    const bool factory = !indirect && callback_pointer(fn.ret);
    const bool callback_result = record_value || discarded_void || admitted_callback_integer(in_, fn.ret) || void_pointer_result(in_, fn.ret);
    const auto supported_record = [&](ast::QualType parameter) {
      return calls_->lookup_member &&
             admitted_record_parameter(in_, fn, parameter, calls_->lookup_member->complete_record(parameter, true));
    };
    // N3096 §6.5.2.2/1. Only the outer call supplies the structure.
    // Check layout here and nominal compatibility at the use site.
    if ((projection || record_value) && (!in_.types.is<ast::TClass>(fn.ret) || !supported_record(fn.ret)))
      return fail(designator.token, unsupported_prototype);
    if (fn.linkage != ast::LangLinkage::c || fn.variadic || fn.cv != ast::Cv::none ||
        fn.ref != ast::RefQual::none || fn.noexcept_ != ast::bool_value(in_, false) ||
        (indirect && (!callback_result || !std::ranges::all_of(params, [&](auto p) {
          const auto parameter = in_.canonical(p);
          return admitted_callback_integer(in_, p) || p == ulong_type || context_pointer(p) || integer_pointer_field(p) ||
                 record_pointer(in_, p) ||
                 (in_.types.is<ast::TClass>(parameter) && supported_record(parameter));
        }))) ||
        (!discarded_void && !enum_call && !record_result && !factory && !record_value && !projection &&
         !admitted_integer_value(in_, fn.ret) && !admitted_call_pointer(in_, fn.ret))) {
      if (indirect)
        return Expression(std::unexpect, designator.token, IntExpressionProblem::unsupported_nested_call,
                          unsupported_callback_prototype, std::nullopt, indirect->member_declaration);
      return fail(designator.token, unsupported_prototype);
    }
    // N3096 §6.5.2.2. Only a resolved direct call has a file-scope
    // prototype to cite for argument diagnostics. Nested calls retain
    // their own callee and callback fields keep their declaration note.
    if (!indirect) callee_token = designator.token;
    const auto prior_effects = effects_;
    std::vector<ast::Child> args;
    pos_ = designator.after + 1;
    if (kind() != Tk::r_paren) {
      for (;;) {
        if (kind() == Tk::eof) return fail(pos_, expected_close_paren);
        if (kind() == Tk::comma || kind() == Tk::r_paren) return fail(pos_, expected_argument);
        if (args.size() == params.size()) return fail(pos_, wrong_argument_count);
        const auto param = params[args.size()];
        // The AMD64 adjusted pointer must not admit calls through the
        // opaque-record null argument path before va_list calls are supported.
        if (param == calls_->va_list_parameter) return fail(designator.token, unsupported_prototype);
        const auto at = pos_;
        // N3096 §§6.3.2.1, 6.5.2.2–3. Keep a whole field argument
        // as a designator until the ordinary parameter conversion below.
        // The prototype checks indirect integer and context pointer
        // parameters. The return type does not constrain field reads.
        const bool pointer_field = admitted_call_pointer(in_, param) && whole_field_argument(false);
        const bool link = !indirect && record_pointer(in_, param) && forwards_records &&
                          whole_field_argument(true);
        const auto parameter_type = in_.canonical(param);
        const bool record = in_.types.is<ast::TClass>(parameter_type);
        const bool enumeration = in_.types.is<ast::TEnum>(parameter_type);
        bool signed_enum_argument = false;
        // structure_value checks the designator for a by-value structure.
        // N3096 §§6.5.2.2, 6.5.3.4. A size or product is a full
        // assignment-expression. Use the direct call parser and its
        // argument boundaries, effect tracking and parameter conversion.
        // N3096 §§6.3.2.3, 6.5.2.2. Callback context and integer pointers use
        // the same expression and assignment conversion as direct calls.
        // N3096 §§6.5.2.2, 6.5.4. Let assignment() resolve a cast
        // or grouped expression before converting to the integer formal.
        const bool grouped_integer = kind() == Tk::l_paren && admitted_callback_integer(in_, param);
        if (indirect && !pointer_field && !record && param != ulong_type &&
            !context_pointer(param) && !integer_pointer_field(param) && !grouped_integer) {
          const auto after = callback_argument(param);
          if (!after) return fail(at, unsupported_argument);
          if (*after < end_ && region_.tokens[*after].kind != Tk::comma && region_.tokens[*after].kind != Tk::r_paren)
            return fail(*after, unsupported_argument);
        }
        // A null constant converts to any declared pointer type without
        // accessing its pointee (both drafts §6.3.2.3/3). Passing an address
        // or an existing pointer value still needs the supported subset.
        const bool pointer_param = ast::is_pointer(in_, param);
        const bool null_only = pointer_param && !admitted_call_pointer(in_, param);
        if (record) {
          // Check indirect signatures above to retain the callback declaration note.
          if (!indirect && !supported_record(parameter_type)) return fail(designator.token, unsupported_prototype);
        } else if (enumeration) {
          if (indirect || !calls_->enum_call) return fail(designator.token, unsupported_prototype);
          const auto formal = (*calls_->enum_call)(name, parameter_type);
          if (formal.distinct)
            return Expression(std::unexpect, begin, IntExpressionProblem::mixed_enum_call_prototypes,
                              std::nullopt, std::nullopt, formal.distinct);
          if (!formal.argument_integer) return fail(designator.token, unsupported_prototype);
          signed_enum_argument = signed_formal(formal.argument_integer);
          const bool literal = kind() == Tk::int_lit ||
              (kind() == Tk::minus && at + 1 < end_ && region_.tokens[at + 1].kind == Tk::int_lit);
          if (kind() != Tk::l_paren && kind() != Tk::identifier && kind() != Tk::star &&
              !(signed_enum_argument && literal))
            return fail(at, unsupported_argument);
        } else if (!pointer_param && !admitted_integer_value(in_, param)) {
          return fail(designator.token, unsupported_prototype);
        }
        u32 arg_depth = 0;
        // Permit an opaque parameter only as a whole argument.
        // A nested call has its own argument sites.
        const auto outer_argument = record_operand_site_;
        const auto outer_assigned = assigned_argument_;
        const bool named_argument = kind() == Tk::identifier && at + 1 < end_ &&
            (region_.tokens[at + 1].kind == Tk::comma || region_.tokens[at + 1].kind == Tk::r_paren);
        if (pointer_param && forwards_records) {
          if (named_argument) {
            record_operand_site_ = at;
            // N3096 §§6.3.2.1, 6.5.2.2. Only a whole argument may
            // use the first-store fact. The ordinary prototype checks
            // below still enforce nominal identity and qualification.
            const bool void_statement = discarded_void && discarded_root_ == begin;
            // N3096 §§6.3.2.3, 6.5.16.1. Converting a proven record
            // pointer to void * needs the same read, without a dereference.
            if (!indirect && (fn.ret == int_type || enum_call || void_statement) &&
                (record_pointer(in_, param) || context_pointer(param)))
              assigned_argument_ = at;
          } else if (kind() == Tk::amp) {
            // N3096 §6.3.2.3. Form the object address before converting
            // to void pointer or diagnosing an incompatible pointer type.
            record_operand_site_ = at;
          }
        }
        // N3096 §§6.5.2.2, 6.5.3.2. A direct call can pass the
        // address of a link without reading the pointer stored there.
        auto slot_address = SlotAddress::none;
        if (!indirect && kind() == Tk::amp && end_ - at >= 3 && region_.tokens[at + 1].kind == Tk::identifier &&
            record_double_pointer(in_, param) && forwards_records) {
          const auto next = region_.tokens[at + 2].kind;
          if (next == Tk::comma || next == Tk::r_paren) slot_address = SlotAddress::local;
          if (next == Tk::period || next == Tk::arrow) slot_address = SlotAddress::field;
        }
        const auto outer_condition = std::exchange(condition_projection_, false);
        const auto outer_row = row_argument_;
        row_argument_.reset();
        if (!indirect && pointer_param && !null_only) row_argument_ = at;
        const auto outer_enumerator = std::exchange(allow_enumerator_, enumeration || admitted_integer_value(in_, param));
        // N3096 §§6.3.2.1/4, 6.5.2.2/2. A bare function argument
        // undergoes the same decay and type check as a callback store.
        const bool function_name = !indirect && named_argument && callback_pointer(param);
        // N3096 §§6.3.2.1, 6.5.2.2. Forward a matching enum object
        // directly. Its parameter conversion needs no arithmetic promotion.
        const auto enum_argument = [&]() -> Expression {
          if (kind() == Tk::identifier && at + 1 < end_ && region_.tokens[at + 1].kind == Tk::l_paren)
            return bounded_expression([&] {
              return call(arg_depth, {at, at + 1}, {.enum_formal = parameter_type});
            });
          if (kind() == Tk::l_paren) return unary(arg_depth, SlotAddress::none, parameter_type);
          // Literal, enumerator and file object reads share the ordinary
          // unary expression path. Preserve the nominal type for the
          // argument check, then apply the parameter assignment conversion.
          const auto slot = named_argument && calls_->find_slot
              ? (*calls_->find_slot)(in_.names.intern(region_.name(region_.tokens[at]))) : std::nullopt;
          if (!slot) {
            const auto token = kind();
            if (token == Tk::identifier && !named_argument) return fail(at, unsupported_argument);
            auto value = unary(arg_depth, SlotAddress::none);
            if (!value) return value;
            if (value->type != int_type && (!value->nominal_enum ||
                !in_.same_type(*value->nominal_enum, parameter_type))) return fail(at, unsupported_argument);
            return IntExpression{integer_store_value(in_, builder_, *value, parameter_type), parameter_type};
          }
          if (*slot >= calls_->locals.size()) return fail(at, unsupported_argument);
          const auto& local = calls_->locals[*slot];
          // N3096 §§6.2.1, 6.3.2.1, 6.5.2.2. Use ordinary scalar
          // lookup even for a local assigned after its declaration.
          if (!resolve_ || (*resolve_)(in_.names.intern(region_.name(region_.tokens[at]))) != *slot ||
              !sema::Sema::cv_within(ast::cv_of(local.type), ast::Cv::const_))
            return fail(at, unsupported_argument);
          const auto type = ast::without_cv(local.type);
          if (!in_.same_type(type, parameter_type) &&
              !((local.flags & sema::local_flag::parameter) && in_.same_type(type, int_type) &&
                signed_enum_argument)) return fail(at, unsupported_argument);
          ++pos_;
          arg_depth = 1;
          const auto value = integer_object_value(int_local_designator(builder_, local.type, *slot), type);
          if (in_.same_type(type, parameter_type)) return value;
          ++arg_depth;
          return IntExpression{integer_store_value(in_, builder_, value, parameter_type), parameter_type};
        };
        const auto arg = record ? structure_value(ast::without_cv(parameter_type), arg_depth, CopyUse::argument)
                       : enumeration ? enum_argument()
                       : function_name ? callback_designator(param)
                       : pointer_field ? field_path(arg_depth, FieldUse::pointer_argument)
                       : link ? field_path(arg_depth, FieldUse::link_value)
                       : slot_address != SlotAddress::none ? unary(arg_depth, slot_address)
                       : !indirect && kind() == Tk::l_paren && forwards_records
                           ? record_cast_argument(arg_depth) : assignment(arg_depth);
        row_argument_ = outer_row;
        condition_projection_ = outer_condition;
        allow_enumerator_ = outer_enumerator;
        record_operand_site_ = outer_argument;
        assigned_argument_ = outer_assigned;
        if (!arg) {
          const auto error = arg.error();
          if (error.call) return arg;
          if (function_name) return fail(at, incompatible_address_argument);
          // Preserve constraints inside the argument through every
          // enclosing call, including any field declaration note.
          using E = IntExpressionProblem;
          switch (error.problem) {
            case E::nested_too_deeply:
            case E::mixed_enum_call_prototypes:
            case E::unsupported_enum_call_result:
            case E::invalid_assignment_target:
            case E::invalid_pointer_compound:
            case E::invalid_void_conditional:
            case E::invalid_pointer_conditional:
            case E::invalid_pointer_order:
            case E::invalid_pointer_equality_operand:
            case E::unsupported_link_value_base:
            case E::unsupported_link_value_type:
            case E::unsupported_context_member_type:
            case E::context_discards_qualifiers:
            case E::invalid_offset_type:
            case E::invalid_offset_member:
            case E::unsupported_offset_index:
            case E::expected_direct_offset:
            case E::expected_alignof_open_paren:
            case E::expected_alignof_close_paren:
            case E::invalid_alignof_type:
            case E::incomplete_alignof_type:
            case E::unsupported_alignof_operand:
            case E::incomplete_sizeof_type:
            case E::unsupported_sizeof_operand:
            case E::incomplete_subscript_element:
            case E::unsupported_scalar_member_base:
            case E::invalid_bit_field_operand:
            case E::unsupported_scalar_member_type:
            case E::unsupported_comparison_member_base:
            case E::unsupported_comparison_member_type:
            case E::unsupported_callback_member_base:
            case E::unknown_callback_member:
            case E::volatile_negated_pointer_member:
            case E::unsupported_callback_member_type:
            case E::unsupported_callback_null_cast:
            case E::nonzero_callback_null_cast:
            case E::incompatible_record_pointer_types:
            case E::incompatible_callback_pointer_types:
            case E::invalid_boolean_pointer_compound:
            case E::invalid_update_target:
            case E::unsupported_compound_literal_context:
            case E::unsupported_compound_literal_type:
            case E::incomplete_compound_literal_type:
            case E::unsupported_compound_literal_storage:
            case E::unsupported_compound_literal_initializer:
            case E::excess_compound_literal_initializer:
            case E::expected_compound_literal_close_brace:
            case E::expected_generic_open_paren:
            case E::expected_generic_comma:
            case E::unsupported_generic_controller:
            case E::invalid_generic_type:
            case E::unsupported_generic_type:
            case E::expected_generic_colon:
            case E::duplicate_generic_type:
            case E::duplicate_generic_default:
            case E::unmatched_generic_type:
            case E::expected_generic_close_paren: return arg;
            case E::nonzero_null_pointer_cast: return fail(error.token, nonzero_pointer_argument);
            case E::unsupported_address_operand: return fail(error.token, unsupported_address_operand);
            case E::invalid_integer_constant: return fail(error.token, invalid_integer_constant);
            default: return fail(error.token, unsupported_argument);
          }
        }
        if (enumeration && (!in_.same_type(arg->type, parameter_type) ||
                            (kind() != Tk::comma && kind() != Tk::r_paren)))
          return fail(at, unsupported_argument);
        if (indirect && param == int_type && ast::without_cv(arg->type) != int_type) return fail(at, unsupported_argument);
        const auto argument = pointer_value(*arg);
        // N3096 §6.5.2.2/2,6. Convert as for assignment to each declared
        // parameter. A prototype keeps narrow values at their own rank.
        // Target-specific register extension belongs to ABI lowering.
        ast::NodeId value;
        if (record) {
          // Snapshot the argument during its own evaluation, even if a
          // sibling argument passes the address of the same object.
          if (++arg_depth > max_depth) return failure_at(at, IntExpressionProblem::nested_too_deeply);
          const auto object = ast::materialized_object(argument.type, {argument.node, 0}, ast::EntityId::none,
                                                       false, true);
          value = builder_.add(object, pos_ - at);
        } else if (function_name) {
          value = argument.node;
        } else if (const auto converted = pointer_param ? null_pointer(argument, param) : std::nullopt) {
          value = converted->node;
        } else if (pointer_param) {
          if (argument.constant_token) return fail(*argument.constant_token, nonzero_pointer_argument);
          const bool forwarding = record_pointer(in_, argument.type);
          // The callback prototype is supported. A non-null operand
          // that is neither a function designator nor a null constant
          // fails at the argument, including an ordinary void pointer.
          if (!indirect && callback_pointer(param)) return fail(at, incompatible_address_argument);
          // N3096 §§6.2.1, 6.5.2.2. A scalar hiding a record array
          // fails at the operand. The adjusted pointer formal is valid.
          if (null_only && !forwarding && slot_address == SlotAddress::none) {
            if (!indirect && forwards_records && record_pointer(in_, param) && !ast::is_pointer(in_, argument.type))
              return fail(at, pointer_argument_requires_address);
            return fail(designator.token, unsupported_prototype);
          }
          if (!ast::is_pointer(in_, argument.type)) return fail(at, pointer_argument_requires_address);
          const auto from = ast::pointee_of(in_, argument.type);
          const auto to = ast::pointee_of(in_, param);
          if (callback_pointer(argument.type) || !matching_pointees(from, to))
            return fail(at, incompatible_address_argument);
          if (!preserves_cv(from, to)) {
            if (pointer_field && context_pointer(argument.type))
              return Expression(std::unexpect, at + 2, IntExpressionProblem::context_discards_qualifiers,
                                std::nullopt, std::nullopt, arg->member_declaration);
            return fail(at, discarded_pointer_qualifiers);
          }
          // N3096 §6.5.16.1. A compatible record pointer can add
          // pointee qualifiers without requiring the record layout.
          // An incomplete object pointer can also supply a void context.
          if (forwarding && !record_pointer(in_, param) && !context_pointer(param))
            return fail(at, unsupported_argument);
          value = convert_pointer(argument, param);
        } else {
          if (!boolean_destination(param)) {
            if (is_nullptr(argument)) return fail(*argument.constant_token, nullptr_requires_pointer);
            if (ast::is_pointer(in_, argument.type))
              return fail(at, region_.tokens[at].kind == Tk::amp ? incompatible_address_argument : unsupported_argument);
          }
          value = integer_store_value(in_, builder_, argument, param);
        }
        depth = std::max(depth, arg_depth);
        args.push_back({value, at - begin});
        if (kind() == Tk::r_paren) break;
        if (kind() == Tk::eof) return fail(pos_, expected_close_paren);
        if (kind() != Tk::comma) return fail(pos_, unsupported_argument);
        ++pos_;
      }
    }
    if (args.size() != params.size()) return fail(pos_, wrong_argument_count);
    ++pos_;
    depth = std::max(depth, designator.token - begin);
    if (++depth > max_depth) return failure_at(begin, IntExpressionProblem::nested_too_deeply);
    if (record_result && record_result_site_ != begin && kind() != Tk::arrow)
      return fail(designator.token, unsupported_prototype);
    if (projection && kind() != Tk::period) return fail(designator.token, unsupported_prototype);
    if (factory && kind() != Tk::l_paren && after_group(callback_initializer_site_, begin) != end_)
      return fail(designator.token, unsupported_prototype);
    if (discarded_void && !void_operand(begin)) {
      if (discarded_root_ == begin) return fail(pos_, unexpected_token_after_call);
      return fail(designator.token, unsupported_prototype);
    }
    if (enum_call && !enum_guard && !enum_formal && !integer_operand && pos_ != end_) {
      // N3096 §§6.5.1, 6.5.16. A returned assignment may be grouped.
      // Leave its delimiters to the enclosing parser. The call must
      // still supply the whole value, without a trailing operation.
      auto after = pos_;
      if (enum_result)
        while (after < end_ && region_.tokens[after].kind == Tk::r_paren) ++after;
      if (after != end_) return fail(pos_, unexpected_token_after_call);
    }
    if (enum_call && enum_guard) {
      const auto op = sema::common_binary_operator(kind());
      if (!op || op->precedence != BinaryPrecedence::equality)
        return failure(IntExpressionProblem::expected_enum_guard_equality);
      const auto rhs = pos_ + 1;
      const bool negative = rhs < end_ && region_.tokens[rhs].kind == Tk::minus;
      const auto number = rhs + negative;
      const bool literal = !assigned_guard_ && number < end_ && region_.tokens[number].kind == Tk::int_lit;
      if (!literal && (rhs >= end_ || region_.tokens[rhs].kind != Tk::identifier))
        return failure_at(rhs, IntExpressionProblem::expected_guard_enumerator);
      auto after = literal ? number + 1 : rhs + 1;
      if (assigned_guard_)
        while (after < end_ && region_.tokens[after].kind == Tk::r_paren) ++after;
      if (after != end_) return failure_at(pos_ + 2, IntExpressionProblem::trailing_enum_guard_operand);
      if (!literal) guard_enumerator_ = rhs;
    }
    const auto callee = indirect ? pointer_value(*indirect).node : function_pointer_value(name, *decl, begin, designator.token);
    const auto entity = indirect ? ast::EntityId::none : decl->entity;
    const ast::ExprInfo info{fn.ret, ast::ValueCategory::prvalue, 0};
    // A nested call, update or assignment can change a value read by
    // the indirect designator (even with one argument) or another
    // argument. Preserve the C argument relation (N3096 §§6.5/3, 6.5.2.2/8).
    // A factory or index update can change even a pure argument read.
    const bool interleaved = (indirect && (designator_effect || indirect->direct_call()) && !args.empty()) ||
                             ((indirect || args.size() > 1) && effects_ != prior_effects);
    if (!unevaluated_) ++effects_;
    const auto make = [&]<class Node>() {
      return builder_.add(Node{info, entity, {callee, 0}, builder_.list(args)}, pos_ - begin);
    };
    // Preserve the nominal result at the ABI boundary. Only the
    // consuming expression promotes it (N3096 §§6.3.1.1, 6.3.1.8).
    const IntExpression call{interleaved ? make.operator()<ast::UnsequencedCall>() : make.operator()<ast::Call>(), fn.ret};
    if (projection) {
      // Give the shared member lowering a place exactly once. This
      // internal xvalue never becomes an addressable C expression.
      if (++depth > max_depth) return failure_at(begin, IntExpressionProblem::nested_too_deeply);
      const auto object = ast::materialized_object(fn.ret, {call.node, 0}, ast::EntityId::none, false, false);
      const IntExpression receiver{builder_.add(object, pos_ - begin), fn.ret, object.info.category};
      return field_suffix(receiver, begin, depth, FieldUse::scalar);
    }
    if (factory && kind() == Tk::l_paren)
      return this->call(depth, {designator.token, pos_}, {.indirect = &call});
    // N3096 §§6.5.1.1, 6.5.3.4. sizeof and _Generic can observe
    // this type before any promotion by the surrounding expression.
    return call_integer && (enum_guard || integer_operand) ? integer_object_value(call, call_integer) : call;
  }

  struct GenericType {
    ast::QualType integer;
    std::optional<ast::QualType> enumeration = std::nullopt;

    // N3096 §§6.2.7, 6.7.2.2. Compatibility is not transitive
    // through the integer shared by two different enumerations.
    bool compatible(GenericType other) const {
      if (enumeration && other.enumeration) return enumeration == other.enumeration;
      return integer == other.integer;
    }
  };

  std::expected<GenericType, IntExpressionError> generic_type() {
    using enum IntExpressionProblem;
    const u32 begin = pos_;
    BuiltinSpecifiers specs;
    type_specifiers(specs, pos_);
    const auto resolved = specs.resolve(in_);
    if (!resolved) return std::unexpected(IntExpressionError{resolved.error().token, invalid_generic_type});
    auto base = type_name_base(specs, pos_, *resolved);
    note_alias(specs, begin);
    std::optional<ast::QualType> underlying;
    if (!base && kind() == Tk::kw_enum && calls_ && calls_->enum_tag) {
      ++pos_;
      if (kind() == Tk::identifier)
        if (const auto tag = (*calls_->enum_tag)(pos_)) {
          ++pos_;
          while (kind() == Tk::kw_const || kind() == Tk::kw_volatile) {
            specs.add(kind(), pos_);
            ++pos_;
          }
          base = in_.qualified(tag->type, specs.qualifiers());
          underlying = tag->underlying;
        }
    }
    if (!base) return std::unexpected(IntExpressionError{begin, unsupported_generic_type});
    auto type = in_.canonical(*base);
    const auto tokens = std::span(region_.tokens).first(end_);
    if (!pointer_declarator(in_, type, tokens, pos_))
      return std::unexpected(IntExpressionError{begin, unsupported_generic_type});
    // N3096 §§6.5.1.1, 6.7.6.3, 6.7.7. An abstract pointer
    // declarator uses the same nested parameter adjustment as a declaration.
    if (const auto group = grouped_function_pointer(tokens, pos_)) {
      if (group->name || group->restricted)
        return std::unexpected(IntExpressionError{begin, invalid_generic_type});
      const auto open = group->prototype_open;
      const auto prototype = parse_direct_prototype(
          in_, type, calls_ ? calls_->compatibility : ast::Compatibility::spec, tokens.subspan(open), open,
          calls_ ? calls_->lookup_typedef : std::nullopt, std::nullopt, std::nullopt, PrototypeForm::direct);
      if (!prototype) {
        const auto at = std::visit([](const auto& error) { return error.token; }, prototype.error());
        return std::unexpected(IntExpressionError{at, invalid_generic_type});
      }
      // Declaration analysis normally validates bounds after parsing.
      for (const auto& parameter : prototype->parameters)
        if (parameter.array) return std::unexpected(IntExpressionError{parameter.begin, unsupported_generic_type});
      pos_ = prototype->next_token;
      type = ast::pointer_to(in_, prototype->function_type, group->qualifiers);
    }
    if (ast::is_void(in_, type)) return std::unexpected(IntExpressionError{begin, invalid_generic_type});
    if (kind() == Tk::l_square || kind() == Tk::l_paren)
      return std::unexpected(IntExpressionError{begin, unsupported_generic_type});
    if (const auto association = generic_identity(type, underlying)) return *association;
    return std::unexpected(IntExpressionError{begin, unsupported_generic_type});
  }

  // N3096 §§6.2.7, 6.7.6.1. A pointer carries the qualifications
  // of its referent through both nominal and integer comparisons.
  // N3096 §§6.5.1.1, 6.5.3.4, 6.7.2.2. The visible representation
  // supplies both compatible type and layout without changing the enum.
  std::optional<ast::QualType> enum_representation(ast::QualType type) const {
    if (!calls_) return std::nullopt;
    const auto& lookup = calls_->object_integer ? calls_->object_integer : calls_->lookup_enum_integer;
    return lookup ? (*lookup)(ast::without_cv(type)) : std::nullopt;
  }

  // N3096 §§6.2.7, 6.7.6.3. Canonical identity suffices for scalar
  // prototypes with one level of callback parameters. Enum and record
  // components need their own compatibility checks before choosing default.
  bool generic_signature(ast::QualType type, bool allow_callback) const {
    const auto fn = in_.types.get<ast::TFunction>(in_.canonical(type));
    const auto scalar = [&](ast::QualType component) {
      while (ast::is_pointer(in_, component)) component = ast::pointee_of(in_, component);
      return ast::builtin_of(in_, component).has_value();
    };
    if (fn.linkage != ast::LangLinkage::c || !scalar(fn.ret)) return false;
    for (const auto parameter : in_.seqs.elements(fn.params)) {
      if (scalar(parameter)) continue;
      if (!allow_callback || !callback_pointer(parameter) ||
          !generic_signature(ast::pointee_of(in_, parameter), false)) return false;
    }
    return true;
  }

  std::optional<GenericType> generic_identity(ast::QualType type,
                                              std::optional<ast::QualType> integer = std::nullopt) {
    const bool pointer = ast::is_pointer(in_, type);
    const auto base = pointer ? ast::pointee_of(in_, type) : type;
    if (callback_pointer(type) && generic_signature(base, true)) return GenericType{type};
    if (record_pointer(in_, type) || admitted_integer_value(in_, ast::without_cv(base))) return GenericType{type};
    if (!in_.types.is<ast::TEnum>(ast::without_cv(base))) return std::nullopt;
    // An explicit fixed tag supplies its base even before the definition.
    if (!integer) integer = enum_representation(base);
    if (!integer) return std::nullopt;
    auto compatible = in_.qualified(*integer, ast::cv_of(base));
    if (pointer) compatible = in_.qualified(ast::pointer_to(in_, compatible), ast::cv_of(type));
    return GenericType{compatible, type};
  }

  Expression generic_operand(u32& depth) {
    // N3096 §§6.3.2.1, 6.5.1.1, 6.5.3.2, 6.9. A function
    // designator and its address have the same converted type here.
    // Neither registers an evaluated use or requires a definition.
    if (const auto id = direct_name(NameUse::generic_function);
        id && id->after < end_ &&
        (region_.tokens[id->after].kind == Tk::comma || region_.tokens[id->after].kind == Tk::l_square)) {
      const auto name = in_.names.intern(region_.name(region_.tokens[id->token]));
      if (const auto decl = visible_function(name)) {
        // §6.5.2.1 requires a pointer to a complete object type.
        if (region_.tokens[id->after].kind == Tk::l_square)
          return failure_at(id->after, IntExpressionProblem::unsupported_generic_controller);
        pos_ = id->after;
        return IntExpression{ast::NodeId::none, ast::pointer_to(in_, in_.canonical((*decl)->type))};
      }
    }
    return assignment(depth);
  }

  Expression generic_selection(u32& depth) {
    using enum IntExpressionProblem;
    const u32 begin = pos_++;
    if (kind() != Tk::l_paren) return failure(expected_generic_open_paren);

    // N3096 §6.5.1.1/2–4, N3220 §6.5.2.1/2–4. The controller undergoes
    // type-domain lvalue conversion, without an actual load or promotion.
    const u32 controller_at = ++pos_;
    const auto outer = effects_;
    const bool saved = std::exchange(generic_controller_, true);
    const auto controller = generic_operand(depth);
    generic_controller_ = saved;
    if (!controller) return controller;
    if (kind() != Tk::comma) return failure(expected_generic_comma);
    const auto type = ast::without_cv(in_.canonical(controller->type));
    auto identity = generic_identity(type);
    if (!identity) return failure_at(controller_at, unsupported_generic_controller);
    if (controller->nominal_enum) identity->enumeration = controller->nominal_enum;

    // N3096 §§6.3.2.1, 6.5.1.1, 6.7.2.1. Use the declared
    // type without promotion. GCC instead matches a restricted field
    // against the standard signed or unsigned type of its exact width.
    // A three-bit field has no such association (#4816).
    const auto matches = [&](GenericType association) {
      if (!controller->bit_width || boolean_destination(type) || !calls_ ||
          calls_->compatibility != ast::Compatibility::gcc)
        return association.compatible(*identity);
      // Lvalue conversion strips top-level qualifiers from the
      // controller only. GCC's width match must not discard them
      // from an association when extracting its builtin type.
      if (ast::cv_of(association.integer) != ast::Cv::none ||
          ast::is_pointer(in_, association.integer)) return false;
      const auto candidate = *ast::builtin_of(in_, association.integer);
      return candidate != ast::Builtin::bool_ && candidate != ast::Builtin::char_ &&
             ast::width_of(target_, candidate) == controller->bit_width &&
             ast::is_signed(target_, candidate) == ast::is_signed(target_, *ast::builtin_of(in_, type));
    };

    struct Choice {
      IntExpression value;
      u32 at;
      u32 effects;
    };
    // Arbitrarily many distinct tags can share a base. Keep their
    // identities separate from the set of represented integers.
    std::set<ast::QualType> types, enum_bases;
    // N3096 §§6.2.7, 6.5.1.1. An alias may name an outer tag. The
    // same compatibility relation checks selection and duplicate arms.
    // Only shadowed complete structures of the same name need a
    // structural comparison. The set above handles identical types.
    std::map<ast::NameId, std::vector<ast::QualType>> records;
    const auto compare = [&](ast::QualType a, ast::QualType b) {
      if (a == b) return RecordMatch::compatible;  // also the same incomplete tag
      if (ast::cv_of(a) != ast::cv_of(b) || !record_pointer(in_, b)) return RecordMatch::different;
      const auto x = ast::pointee_of(in_, a);
      const auto y = ast::pointee_of(in_, b);
      if (ast::cv_of(x) != ast::cv_of(y)) return RecordMatch::different;
      if (!calls_ || !calls_->lookup_member) return RecordMatch::unsupported;
      return calls_->lookup_member->compare(ast::without_cv(x), ast::without_cv(y));
    };
    std::optional<Choice> selected;
    bool has_default = false;
    bool matched = false;
    do {
      const u32 association_at = ++pos_;
      bool choose;
      if (kind() == Tk::kw_default) {
        if (has_default) return failure(duplicate_generic_default);
        has_default = true;
        choose = !selected;
        ++pos_;
      } else {
        const auto association = generic_type();
        if (!association) return std::unexpected(association.error());
        const auto integer = association->integer;
        if (!types.insert(association->enumeration.value_or(integer)).second ||
            (association->enumeration ? types.contains(integer) : enum_bases.contains(integer)))
          return failure_at(association_at, duplicate_generic_type);
        if (association->enumeration) enum_bases.insert(integer);
        if (record_pointer(in_, integer)) {
          if (calls_ && calls_->lookup_member) {
            const auto base = ast::without_cv(ast::pointee_of(in_, integer));
            if (const auto name = calls_->lookup_member->complete_struct_name(base)) {
              auto& candidates = records[*name];
              for (const auto prior : candidates) {
                const auto match = compare(integer, prior);
                if (match == RecordMatch::compatible) return failure_at(association_at, duplicate_generic_type);
                if (match == RecordMatch::unsupported) return failure_at(association_at, unsupported_record_compatibility);
              }
              candidates.push_back(integer);
            }
          }
          const auto match = compare(integer, type);
          if (match == RecordMatch::unsupported) return failure_at(association_at, unsupported_record_compatibility);
          choose = match == RecordMatch::compatible;
        } else {
          choose = matches(*association);
        }
        if (choose && std::exchange(matched, true)) return failure_at(association_at, duplicate_generic_type);
      }
      if (kind() != Tk::colon) return failure(expected_generic_colon);
      const u32 result_at = ++pos_;
      effects_ = outer;
      u32 arm_depth = 0;
      const auto value = assignment(arm_depth);
      if (!value) return value;
      depth = std::max(depth, arm_depth);
      if (choose) selected = Choice{*value, result_at, effects_};
    } while (kind() == Tk::comma);

    if (kind() != Tk::r_paren) return invalid_continuation(expected_generic_close_paren);
    ++pos_;
    if (++depth > max_depth) return failure_at(begin, nested_too_deeply);
    if (!selected) return failure_at(controller_at, unmatched_generic_type);
    effects_ = selected->effects;

    // Only this child reaches the committed AST. Preserve its category,
    // pre-decay type and null-constant provenance across the full span.
    return grouped(selected->value, begin, selected->at - begin, ast::GroupingForm::generic_selection);
  }

  // N3096 §§6.3.2.1, 6.5.1. Keep the array lvalue directly below
  // its conversion even through grouping. Unary & needs that lvalue
  // and sizeof needs its type. Neither evaluates a decayed pointer.
  IntExpression before_decay(IntExpression value) {
    if (!value.array_type) return value;
    const auto decay = builder_.get<ast::ImplicitConversion>(value.node);
    return {decay.operand.id, *value.array_type, ast::ValueCategory::lvalue};
  }

  IntExpression grouped(IntExpression value, u32 begin, u32 offset, ast::GroupingForm form) {
    const bool array = value.array_type.has_value();
    value = before_decay(value);
    const ast::ExprInfo info{value.type, value.category, 0, value.bit_width};
    value.node = builder_.add(ast::Paren{info, {value.node, offset}, form}, pos_ - begin);
    return array ? array_decay(value.node, value.type) : value;
  }

  IntExpression array_decay(ast::NodeId object, ast::QualType type) {
    const auto value = ast::adjust_parameter(in_, type);
    const auto conversion = ast::builtin_conversion(object, ast::ConversionKind::array_to_pointer, value);
    return {builder_.add(conversion, builder_.width(object)), value, ast::ValueCategory::prvalue, type};
  }

  bool admits_array_decay(ast::QualType type) const {
    // A fixed matrix decays to a pointer to its first row. Array cv
    // resides on the leaf (N3096 §6.7.3). Preserve it through decay.
    const sema::Types types(in_, target_);
    const auto element = types.rec(type).inner;
    if (ast::is_array(in_, element))
      return admitted_integer_object(in_, types.innermost_array_element(element));
    return callback_pointer(element) || admitted_array_element(in_, element);
  }

  Expression array_identifier(ast::NodeId object, ast::QualType type) {
    // N3096 §6.3.2.1/3. A completed structure array has the
    // same decay and pre-conversion type at block and file scope.
    const auto element = sema::Types(in_, target_).rec(type).inner;
    if (in_.types.is<ast::TClass>(in_.canonical(element))) {
      const auto next = pos_ + 1 < end_ ? region_.tokens[pos_ + 1].kind : Tk::eof;
      const bool operand = record_operand_site_ == pos_ &&
                           (pos_ + 1 == end_ || next == Tk::comma || next == Tk::r_paren);
      if ((!unevaluated_ && !operand && next != Tk::l_square) || !calls_ || !calls_->lookup_member ||
          !calls_->lookup_member->complete(element))
        return failure(IntExpressionProblem::unsupported_identifier_operand);
      ++pos_;
      return array_decay(object, type);
    }
    if (!admits_array_decay(type)) return failure(IntExpressionProblem::unsupported_identifier_operand);
    ++pos_;
    return array_decay(object, type);
  }

  enum class PrimaryUse { ordinary, designate_slot, field_receiver };

  // N3096 §§6.2.1, 6.6/8, 6.7.2.2/11,14. An ordinary enumerator
  // is an int value. Resolve it even in a skipped operand. Body
  // bindings take precedence, including ones we cannot read.
  std::optional<Expression> enumerator(ast::NameId name) {
    if (!allow_enumerator_ || !calls_) return std::nullopt;
    const bool hidden = calls_->hidden && (*calls_->hidden)(name);
    const auto& lookup = hidden ? calls_->block_enumerator : calls_->lookup_enumerator;
    if (!lookup) return std::nullopt;
    const auto value = (*lookup)(name, pos_);
    if (!value) return std::nullopt;
    const auto type = value->type;
    const bool fixed = in_.types.is<ast::TEnum>(type);
    if (!in_.values.is<ast::VInt>(value->value))
      return failure(IntExpressionProblem::unsupported_identifier_operand);
    const auto integer = in_.values.get<ast::VInt>(value->value).type;
    if (!fixed && (integer != type || type != ast::builtin(in_, ast::Builtin::int_)))
      return failure(IntExpressionProblem::unsupported_identifier_operand);
    ++pos_;
    // Closed evaluation precedes publication of the enum layout. Use
    // the original unpromoted representation in its temporary tree.
    const auto literal = constant_ ? integer : type;
    const auto node = builder_.add(ast::Literal{{literal, ast::ValueCategory::prvalue, 0}, value->value}, 1);
    auto result = integer_object_value({node, literal}, integer);
    if (fixed) result.nominal_enum = type;
    return result;
  }

  // N3096 §§6.6, 7.21. A direct designator names a subobject,
  // without evaluating an address expression or calling a function.
  Expression member_offset(u32& depth) {
    using enum IntExpressionProblem;
    const auto begin = pos_;
    pos_ += 2;
    const auto type = pos_;
    const bool tagged = kind() == Tk::kw_struct || kind() == Tk::kw_union;
    if (tagged) ++pos_;
    if (kind() != Tk::identifier || !calls_ || !calls_->lookup_member) return failure(invalid_offset_type);
    std::optional<ast::QualType> alias;
    if (!tagged) {
      if (calls_->lookup_typedef) alias = (*calls_->lookup_typedef)(pos_);
      if (!alias) return failure(invalid_offset_type);
    }
    ++pos_;
    if (kind() != Tk::comma) return failure(expected_direct_offset);
    ++pos_;
    if (kind() != Tk::identifier) return failure(expected_direct_offset);
    std::vector<OffsetStep> path;
    for (;;) {
      path.push_back({pos_++});
      while (kind() == Tk::l_square) {
        const auto at = pos_ + 1;
        const auto index = layout_subscript(depth, unsupported_offset_index);
        if (!index) return std::unexpected(index.error());
        path.push_back({at, *index});
      }
      if (kind() != Tk::period) break;
      ++pos_;
      if (kind() != Tk::identifier) return failure(expected_direct_offset);
    }
    if (kind() != Tk::r_paren) return failure(expected_direct_offset);
    const auto name = tagged ? type + 1 : type;
    const auto record = calls_->lookup_member->layout_type(name, alias);
    if (!record) return failure_at(name, invalid_offset_type);
    const auto offset = calls_->lookup_member->offset(name, *record, path);
    if (!offset) return std::unexpected(offset.error());
    ++pos_;
    return integer_literal(target_.size_type, *offset, pos_ - begin);
  }

  // N3096 §§6.2.4, 6.5.2.5, 6.7.10. A compound literal is a
  // postfix expression, not a cast. Keep the initialization on this
  // evaluation path even when the object lives in the outer block.
  Expression compound_literal(u32& depth, u32 brace, bool copy_source = false) {
    using enum IntExpressionProblem;
    const auto begin = pos_;
    if (constant_ || unevaluated_) return failure(unsupported_compound_literal_context);
    if (const auto* literal = calls_ ? calls_->static_literal : nullptr;
        literal && literal->begin == begin && literal->end == end_) {
      pos_ = literal->end;
      const auto& object = literal->object;
      return IntExpression{builder_.add(object, pos_ - begin), object.info.type, object.info.category};
    }
    if (!pending_literals_) return failure(unsupported_compound_literal_context);
    const bool persistent = region_.tokens[begin + 1].kind == Tk::kw_static;
    const auto type_at = begin + 1 + persistent;
    if (persistent && !pending_literals_->static_integer)
      return failure_at(begin + 1, unsupported_compound_literal_storage);
    switch (region_.tokens[type_at].kind) {
      case Tk::kw_void:
        if (brace == type_at + 2) return failure_at(type_at, incomplete_compound_literal_type);
        return failure_at(type_at + 1, unsupported_compound_literal_type);
      case Tk::kw_auto: case Tk::kw_constexpr: case Tk::kw_extern: case Tk::kw_register:
      case Tk::kw_static: case Tk::kw_thread_local: case Tk::kw_typedef:
        return failure_at(type_at, unsupported_compound_literal_storage);
      case Tk::identifier:
      case Tk::kw_struct: {
        const auto name = type_at + (region_.tokens[type_at].kind == Tk::kw_struct);
        if (brace != name + 2 || region_.tokens[name].kind != Tk::identifier)
          return failure_at(type_at, unsupported_compound_literal_type);
        // Bound the declaration initializer to this operand. Commas
        // and empty scalar braces belong to the literal, not the call.
        pos_ = brace + 1;
        for (u32 open = 1; open; ++pos_) {
          if (kind() == Tk::eof || kind() == Tk::semi) return failure(expected_compound_literal_close_brace);
          if (kind() == Tk::l_brace) ++open;
          if (kind() == Tk::r_brace) --open;
        }
        // A whole-object read must go through structure_value. Never
        // feed a bare aggregate lvalue to the scalar conversion path.
        const bool address = begin && record_operand_site_ == begin - 1 &&
                             region_.tokens[begin - 1].kind == Tk::amp;
        if (!copy_source && !address && kind() != Tk::period) return failure_at(begin, unsupported_compound_literal_context);
        const auto value = pending_literals_->record(name, brace, persistent);
        if (!value) return std::unexpected(value.error());
        depth += 2;
        if (depth > max_depth) return failure_at(begin, nested_too_deeply);
        const auto type = value->type;
        const auto slot = u32(calls_->locals.size() + pending_literals_->slots.size());
        pending_literals_->slots.push_back({type, value->constant, begin});
        const auto place = int_local_designator(builder_, type, slot, pos_ - begin);
        if (persistent) return place;
        ++effects_;
        // Internal aggregate initialization yields the storage lvalue,
        // independently of the C assignment operator's result category.
        const ast::ExprInfo info{type, ast::ValueCategory::lvalue, 0};
        const auto store = ast::Assign{info, ast::AssignOp::trivial_class_copy,
                                       {place.node, 0}, {value->node, brace - begin}, type};
        return IntExpression{builder_.add(store, pos_ - begin), type, info.category};
      }
      case Tk::kw_int: break;
      default: return failure_at(type_at, unsupported_compound_literal_type);
    }
    if (brace != type_at + 2) return failure_at(type_at + 1, unsupported_compound_literal_type);

    const auto type = ast::builtin(in_, ast::Builtin::int_);
    if (persistent) {
      // N3096 §§6.2.4, 6.5.2.5, 6.6. A static literal designates the
      // same initialized object on every evaluation, without a store.
      const auto range = scalar_initializer_range(std::span(region_.tokens).first(end_), brace);
      if (!range) return failure_at(range.error(), unsupported_compound_literal_initializer);
      const auto value = (*pending_literals_->static_integer)(*range);
      if (!value) return std::unexpected(value.error());
      pos_ = range->next;
      const auto slot = u32(calls_->locals.size() + pending_literals_->slots.size());
      pending_literals_->slots.push_back({type, *value, begin});
      return int_local_designator(builder_, type, slot, pos_ - begin);
    }
    const auto init = pos_ = brace + 1;
    ast::NodeId value;
    if (kind() == Tk::r_brace) {
      value = integer_literal(ast::Builtin::int_, 0, 1).node;
    } else {
      if (kind() == Tk::eof) return failure(expected_compound_literal_close_brace);
      if (kind() == Tk::comma || kind() == Tk::period || kind() == Tk::l_square || kind() == Tk::l_brace)
        return failure(unsupported_compound_literal_initializer);
      const auto outer = std::exchange(allow_enumerator_, true);
      const auto operand = assignment(depth);
      allow_enumerator_ = outer;
      if (!operand) return operand;
      if (!admitted_integer_object(in_, operand->type))
        return failure_at(init, unsupported_compound_literal_initializer);
      value = integer_store_value(in_, builder_, *operand, type);
      if (kind() == Tk::comma) {
        ++pos_;
        if (kind() != Tk::r_brace && kind() != Tk::eof) return failure(excess_compound_literal_initializer);
      }
      if (kind() != Tk::r_brace) return failure(expected_compound_literal_close_brace);
    }
    ++pos_;
    depth += 2;
    if (depth > max_depth) return failure_at(begin, nested_too_deeply);
    ++effects_;
    const auto slot = u32(calls_->locals.size() + pending_literals_->slots.size());
    pending_literals_->slots.push_back({type});
    const auto place = int_local_designator(builder_, type, slot);
    const ast::ExprInfo result{type, ast::ValueCategory::prvalue, 0};
    const auto store = builder_.add(ast::ScalarAssign{result, {place.node, 0}, {value, init - begin},
                                                      ast::AssignOp::assign, type}, pos_ - begin);
    const ast::ExprInfo object{type, ast::ValueCategory::lvalue, 0};
    const auto node = builder_.add(ast::OrderedBinary{object, ast::OrderedOp::comma,
                                                      {store, 0}, {place.node, 0}}, pos_ - begin);
    return IntExpression{node, type, ast::ValueCategory::lvalue};
  }

  Expression primary(u32& depth, PrimaryUse use = PrimaryUse::ordinary) {
    using enum IntExpressionProblem;
    if (kind() == Tk::identifier && pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind == Tk::l_paren &&
        region_.name(region_.tokens[pos_]) == lex::builtin_offsetof_name)
      return member_offset(depth);
    if (const auto name = call_designator(); name && name->after < end_ && region_.tokens[name->after].kind == Tk::l_paren)
      return call(depth, *name);
    switch (kind()) {
      case Tk::identifier: {
        const auto name = in_.names.intern(region_.name(region_.tokens[pos_]));
        if (constant_ || guard_enumerator_ == pos_) {
          if (auto value = enumerator(name)) return std::move(*value);
          if (guard_enumerator_ == pos_) return failure(expected_guard_enumerator);
        }
        // N3096 §§6.5.1.1 and 6.5.3.4. A generic controller,
        // like sizeof, inspects the type without reading the object.
        if (constant_ && !unevaluated_ && !generic_controller_) return failure(unresolved_identifier);
        if (constant_ && !resolve_ && (!calls_ || !calls_->lookup_object)) return failure(unsupported_identifier_operand);
        // N3096 §§6.5.3.3, 6.5.9, 6.5.13–14, 6.5.16.1. A predicate
        // reads the callback slot. An assignment keeps the qualified
        // designator until the common modifiable-lvalue check.
        const bool store = discarded_root_ == pos_ && pos_ + 1 < end_ &&
                           region_.tokens[pos_ + 1].kind == Tk::equal;
        if (!constant_ && (store || comparison_site_ == pos_ || negated_name_ == pos_)) {
          if (const auto parameter = callback_slot(name, store)) {
            ++pos_;
            return *parameter;
          }
        }
        // N3096 §6.3.2.1. Completed arrays decay here. Scalar objects
        // remain designators until the surrounding operator is known.
        if (calls_ && calls_->find_slot) {
          const auto slot = (*calls_->find_slot)(name);
          if (slot && *slot < calls_->locals.size()) {
            const auto& local = calls_->locals[*slot];
            const auto type = local.type;
            // N3096 §§6.3.2.1/2, 6.5.3.2/4, 6.5.16.1. The same
            // *link designator serves a read or a simple store. Only
            // a read performs lvalue conversion on the pointer slot.
            const bool load_slot = record_operand_site_ && *record_operand_site_ + 1 == pos_ && pos_ + 1 == end_;
            const bool store_slot = discarded_root_ && *discarded_root_ + 1 == pos_ &&
                                    pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind == Tk::equal;
            if ((load_slot || store_slot) && region_.tokens[pos_ - 1].kind == Tk::star &&
                (local.flags & sema::local_flag::parameter) && record_double_pointer(in_, type) &&
                readable_automatic(local)) {
              ++pos_;
              return int_local_designator(builder_, type, *slot);
            }
            // N3096 §§6.3.2.1/2, 6.5.2.2–3, 6.5.9. A direct call
            // or a null test can read the pointer without a layout.
            // Arrow access separately requires a completed definition.
            if (record_pointer(in_, type)) {
              // N3096 §§6.5.2.4, 6.5.3.4. Check the slot without
              // reading its value. The postfix operator checks modifiability.
              if (unevaluated_ && (measured_update_ == pos_ || measured_pointee_ == pos_)) {
                ++pos_;
                return int_local_designator(builder_, type, *slot);
              }
              // A simple reassignment may advance an initialized local.
              const bool target = !(local.flags & sema::local_flag::parameter) && discarded_root_ == pos_ &&
                                  pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind == Tk::equal;
              // N3096 §6.3.2.1/2. A simple store designates the slot without
              // reading its indeterminate value. Do not admit it on the RHS.
              if (calls_->pointer_store && discarded_root_ == pos_ && pos_ + 1 < end_ &&
                  sema::assignment_operator(region_.tokens[pos_ + 1].kind) &&
                  (local.flags & ast::local_flag::indeterminate)) {
                if (!target) return failure_at(pos_ + 1, record_store_operator);
                const auto& written = *calls_->pointer_store->written;
                if (local.decl == ast::NodeId::none || ast::kind_of(local.decl) != ast::Nodes::index_of<ast::LocalVar>() ||
                    (local.flags & ast::local_flag::bypass_indeterminate) || (*slot < written.size() && written[*slot].written))
                  return failure(record_store_target);
                if (ast::cv_of(type) != ast::Cv::none ||
                    !sema::Sema::cv_within(ast::cv_of(in_.canonical(ast::pointee_of(in_, type))), ast::Cv::const_))
                  return failure(record_store_qualifiers);
                if (end_ - pos_ > 2 && region_.tokens[pos_ + 2].kind == Tk::identifier &&
                    !named_call_start(pos_ + 2))
                  return failure(record_store_value);
                first_store_slot_ = *slot;
                ++pos_;
                return int_local_designator(builder_, type, *slot);
              }
              const bool indexed = pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind == Tk::l_square;
              // N3096 §§6.5.3.3, 6.5.9. A guard may load the pointer,
              // without granting access to the pointed-to object.
              const bool guard_read = calls_->returning_guard &&
                  (comparison_site_ == pos_ || negated_name_ == pos_) && !indexed &&
                  (pos_ + 1 == end_ || region_.tokens[pos_ + 1].kind != Tk::arrow);
              // N3096 §§6.3.2.1, 6.5.2.1. The subscript reads the
              // pointer, then follows the ordinary element designation path.
              // N3096 §6.5.2.3. An arrow receiver needs the same
              // dominating assignment as a subscript base. Retain the
              // statement context and the enclosing jump checks.
              const bool arrow = record_operand_site_ == pos_ && pos_ + 1 < end_ &&
                                 region_.tokens[pos_ + 1].kind == Tk::arrow;
              const bool receiver = (indexed && calls_->pointer_store.has_value()) || arrow;
              const bool assigned_read = (guard_read || assigned_argument_ == pos_ || receiver) &&
                                         calls_->assigned_slot &&
                                         (*calls_->assigned_slot)(*slot);
              if (!generic_controller_ && use != PrimaryUse::designate_slot && ((!target && !indexed && record_operand_site_ != pos_) ||
                  (!readable_automatic(local) && !assigned_read)))
                return failure(unsupported_identifier_operand);
              ++pos_;
              return int_local_designator(builder_, type, *slot);
            }
            // Static initializers can inspect a local type but must
            // never decay an automatic array into an address constant.
            if (ast::is_array(in_, type) && (unevaluated_ || (resolve_ && local.decl != ast::NodeId::none))) {
              const auto object = int_local_designator(builder_, type, *slot).node;
              return array_identifier(object, type);
            }
            // N3096 §§6.2.1/7, 6.3.2.1/2. Neither sizeof nor direct
            // address formation reads the scalar being initialized.
            // Dot stores and direct addresses designate storage even
            // when the aggregate contents are still indeterminate.
            const auto next = pos_ + 1 < end_ ? region_.tokens[pos_ + 1].kind : Tk::eof;
            const bool address = address_name_ == pos_ && next != Tk::arrow && local.decl == ast::NodeId::none &&
                                 admitted_scalar_object(in_, type);
            // N3096 §§6.5.16, 6.5.16.1. A named destination, like
            // *out, designates storage. structure_copy checks the
            // qualified destination and the source before any copy.
            const bool member_or_address = record_operand_site_ == pos_ &&
                                           (address_name_ == pos_ || next == Tk::period);
            const bool record = (member_or_address || store || measured_name_ == pos_) &&
                                bound_record_object(in_, local);
            // N3096 §6.5.1.1/3. Like sizeof, the controller needs
            // only the local designator, even for an uninitialized int.
            // A selected arm still undergoes the constant operand check.
            const bool inspect_integer = (unevaluated_ || (constant_ && generic_controller_)) &&
                                         sema::Types(in_, target_).is_integral(type);
            if (record || address || inspect_integer || (unevaluated_ && ast::is_pointer(in_, type))) {
              ++pos_;
              return int_local_designator(builder_, type, *slot);
            }
          }
        }
        const auto index = resolve_ ? (*resolve_)(name)
                                    : std::expected<u32, IntExpressionProblem>(std::unexpect, unresolved_identifier);
        if (!index) {
          // An unsupported local or self-reference still hides an outer object.
          if (index.error() != unresolved_identifier) return failure(index.error());
          if (!constant_) {
            if (auto value = enumerator(name)) return std::move(*value);
          }
          if (!calls_ || !calls_->lookup_object) return failure(index.error());
          const auto object = (*calls_->lookup_object)(name);
          if (!object) return failure(unresolved_identifier);
          if (in_.types.is<ast::TEnum>(ast::without_cv(object->info.type))) {
            ++pos_;
            return enum_designator({builder_.add(*object, 1), object->info.type, object->info.category});
          }
          // N3096 §6.3.2.1/3. File and block arrays use the same decay.
          // measure_value still checks the source-point bound before decay.
          if (ast::is_array(in_, object->info.type))
            return array_identifier(builder_.add(*object, 1), object->info.type);
          // N3096 §§6.3.2.1, 6.5.2.3. Keep file-scope objects
          // as lvalues. Arrow and pointer initialization both read
          // the pointer once, without loading the whole structure.
          const auto next = pos_ + 1 < end_ ? region_.tokens[pos_ + 1].kind : Tk::eof;
          // N3096 §§6.5.3.2, 6.5.3.4, 6.5.16.1. As for locals,
          // retain the lvalue for a whole-object store. structure_copy
          // checks completeness and modifiability before the store.
          const bool receiver = ((use == PrimaryUse::field_receiver && next == Tk::period) ||
                                 store ||
                                 measured_name_ == pos_ || address_name_ == pos_) &&
                                in_.types.is<ast::TClass>(in_.canonical(object->info.type));
          // N3096 §§6.3.2.1, 6.5.9. The same comparison path as
          // for a local can test the stored pointer without a layout.
          const bool pointer_read = record_pointer(in_, object->info.type) &&
              (generic_controller_ || store || comparison_site_ == pos_ || negated_name_ == pos_ || assigned_argument_ == pos_ ||
               (record_operand_site_ == pos_ && pos_ && region_.tokens[pos_ - 1].kind == Tk::star &&
                next == Tk::equal) ||
               (record_operand_site_ == pos_ && pos_ + 1 == end_) ||
               (use == PrimaryUse::field_receiver && next == Tk::arrow));
          // N3096 §6.5.6. Even when the pointer itself is complete,
          // stepping it needs a stride at this point of declaration.
          if ((next == Tk::plus || next == Tk::minus) && record_pointer(in_, object->info.type) &&
              calls_->lookup_member && !calls_->lookup_member->complete(ast::pointee_of(in_, object->info.type)))
            return failure_at(pos_ + 1, incomplete_pointer_arithmetic);
          if (!receiver && !pointer_read && !admitted_scalar_object(in_, object->info.type) &&
              !enum_pointee(in_, object->info.type))
            return failure(unsupported_identifier_operand);
          ++pos_;
          // Keep the lvalue until its context applies conversion (N3096 §§6.5.1/3, 6.3.2.1/2).
          return IntExpression{builder_.add(*object, 1), object->info.type, object->info.category};
        }
        ++pos_;
        const auto type = calls_ && !calls_->locals.empty() ? calls_->locals[*index].type
                                                            : ast::builtin(in_, ast::Builtin::int_);
        // N3096 §§5.1.2.3, 6.5.2.2. A volatile read is a side effect
        // even with no update. _Generic restores the selected arm's count.
        if (!unevaluated_ && sema::Types::is_volatile(type)) ++effects_;
        const auto local = int_local_designator(builder_, type, *index);
        return in_.types.is<ast::TEnum>(ast::without_cv(type)) ? enum_designator(local) : Expression{local};
      }
      case Tk::int_lit: {
        const auto& literal = region_.literal(region_.tokens[pos_]);
        if (literal.bad) return failure(invalid_integer_constant);
        if (literal.ud_suffix != lex::no_name) return failure(unsupported_integer_constant);
        const auto type = sema::select_integer_literal_type(target_, literal);
        if (!type) return failure(unsupported_integer_constant);
        auto value = integer_value(*type, literal.value);
        value.constant_token = pos_ - 1;
        return value;
      }
      case Tk::l_paren: {
        if (const auto brace = compound_literal_brace(region_, pos_, end_))
          return compound_literal(depth, *brace);
        const u32 begin = pos_++;
        auto inner = comma_expression(depth, accepts_void(begin) ? VoidEnd::group : VoidEnd::comma);
        if (!inner) return inner;
        if (kind() == Tk::eof) return failure(expected_close_paren);
        if (kind() != Tk::r_paren) return invalid_continuation();
        ++pos_;
        if (++depth > max_depth)
          return failure_at(begin, nested_too_deeply);
        if (ast::is_void(in_, inner->type) && !void_operand(begin))
          return failure_at(begin, unsupported_token);
        // Parentheses preserve the operand's value category (N3096 §6.5.1/6, N3220 §6.5.2/6).
        return grouped(*inner, begin, 1, ast::GroupingForm::parenthesized);
      }
      case Tk::kw__Generic: {
        // The controller and unselected associations leave no runtime
        // expression. Do not allocate storage while checking those drafts.
        const auto outer = std::exchange(pending_literals_, nullptr);
        auto result = generic_selection(depth);
        pending_literals_ = outer;
        return result;
      }
      case Tk::char_lit: return character_constant();
      case Tk::string_lit: {
        if (constant_ && !unevaluated_) return failure(unsupported_literal_type);
        // N3096 §§6.4.5, 6.3.2.1. Phase 5 stores the decoded run in
        // its first token. Preserve the whole run for source positions.
        // C uses char[N], while C++ passes const char to the same builder.
        const auto begin = pos_;
        const auto end = ordinary_string_end(region_, begin);
        if (!end || *end > end_) return failure(unsupported_literal_type);
        const auto& literal = region_.literal(region_.tokens[begin]);
        pos_ = *end;
        sema::Types types(in_, target_);
        sema::Values values(in_, types);
        const auto element = ast::builtin(in_, ast::Builtin::char_);
        const auto [array, value] = sema::make_string_literal(types, values, element, literal.units);
        const auto object = builder_.add(ast::Literal{{array, ast::ValueCategory::lvalue, 0}, value}, pos_ - begin);
        return array_decay(object, array);
      }
      // Predefined constants have type bool (N3096 §6.4.4.5/3, N3220 §6.4.4.6/3).
      case Tk::kw_true:
      case Tk::kw_false: return integer_value(ast::Builtin::bool_, kind() == Tk::kw_true);
      case Tk::kw_nullptr: {
        if (constant_ && !unevaluated_) return failure(unsupported_literal_type);
        // N3096 §6.4.4.5/4, N3220 §6.4.4.6/4.
        sema::Types types(in_, target_);
        sema::Values values(in_, types);
        const auto type = types.builtin(ast::Builtin::nullptr_t);
        const auto node = builder_.add(ast::Literal{{type, ast::ValueCategory::prvalue, 0}, values.null_pointer(type)}, 1);
        return IntExpression{node, type, ast::ValueCategory::prvalue, std::nullopt, pos_++};
      }
      case Tk::float_lit: return failure(unsupported_literal_type);
      case Tk::star: return failure(unsupported_unary_operator);
      case Tk::eof:
      case Tk::colon:
      case Tk::r_paren: return failure(expected_expression);
      default: return failure(unsupported_token);
    }
  }

  // C predicates yield int, including when used by another operator.
  // N3096 §§6.5.3.3, 6.5.8–9, 6.5.13–14.
  IntExpression predicate_result(ast::NodeId node, ast::QualType bool_type) {
    const auto type = ast::builtin(in_, ast::Builtin::int_);
    return {convert_int_expression(builder_, {node, bool_type}, type), type};
  }

  // N3096 §§6.5.9, 6.5.15. Convert a null constant before joining
  // pointees: (void *)0 paired with int * produces int *, unlike a
  // variable of type void *. At least one operand must be a pointer.
  bool convert_null_operand(IntExpression& left, IntExpression& right) {
    const bool lp = ast::is_pointer(in_, left.type);
    const bool rp = ast::is_pointer(in_, right.type);
    if (lp && rp && !left.constant_token && !right.constant_token) return true;
    const bool on_right = lp && (!rp || right.constant_token);
    auto& constant = on_right ? right : left;
    const auto converted = null_pointer(constant, ast::without_cv(on_right ? left.type : right.type));
    if (!converted) return false;
    constant = *converted;
    return true;
  }

  // Both operands have undergone lvalue conversion and the operator has
  // checked compatibility (only equality and ?: permit mixed void/object).
  ast::QualType common_pointer(ast::QualType left, ast::QualType right) {
    if (left == right) return left;
    const auto a = ast::pointee_of(in_, left);
    const auto b = ast::pointee_of(in_, right);
    const auto element = ast::is_void(in_, a) ? a : b;
    sema::Types types(in_, target_);
    return types.pointer(types.add_cv(types.add_cv(element, types.object_cv(a)), types.object_cv(b)));
  }

  // N3096 §§6.5.6, 6.5.8–9. The caller has checked the operand pair.
  IntExpression pointer_binary(IntExpression left, IntExpression right, ast::BinaryOp op, u32 begin, u32 right_at) {
    left = pointer_value(left);
    right = pointer_value(right);
    const bool difference = op == ast::BinaryOp::sub && ast::is_pointer(in_, right.type);
    const bool comparison = op != ast::BinaryOp::add && op != ast::BinaryOp::sub;
    const auto pointer_type = comparison ? common_pointer(left.type, right.type)
                            : ast::is_pointer(in_, left.type) ? left.type : right.type;
    const auto operand = [&](IntExpression expr) {
      if (difference) return expr.node;
      return ast::is_pointer(in_, expr.type) ? convert_pointer(expr, pointer_type)
                                             : convert_int_expression(builder_, expr, promote(expr));
    };
    const auto result = difference ? ast::builtin(in_, target_.ptrdiff_type)
                      : comparison ? ast::builtin(in_, ast::Builtin::bool_) : pointer_type;
    const ast::ExprInfo info{result, ast::ValueCategory::prvalue, 0};
    const auto node = builder_.add(ast::Binary{info, op, {operand(left), 0}, {operand(right), right_at - begin}},
                                   pos_ - begin);
    return comparison ? predicate_result(node, result) : IntExpression{node, result};
  }

  // N3096 §6.5.3.2. Dereference and subscript preserve pointee
  // qualifiers until the enclosing expression requests a value.
  IntExpression dereference(IntExpression address, u32 begin, u32 offset) {
    address = pointer_value(address);
    const auto element = ast::pointee_of(in_, address.type);
    const ast::ExprInfo info{element, ast::ValueCategory::lvalue, 0};
    const auto node = builder_.add(ast::Unary{info, ast::UnaryOp::deref, {address.node, offset}}, pos_ - begin);
    // N3096 §6.5.2.1/3. Each subscript removes one dimension.
    if (ast::is_array(in_, element)) return array_decay(node, element);
    const IntExpression object{node, element, ast::ValueCategory::lvalue};
    // Both *p and p[i] can consume a member address in a controller.
    // Retain the nominal type for selection, but feed only integers
    // into promotions and the usual arithmetic conversions.
    if (in_.types.is<ast::TEnum>(ast::without_cv(element)) &&
        !(assignment_site_ == begin && kind() == Tk::equal) && address_name_ != begin && measured_name_ != begin)
      if (const auto identity = generic_identity(ast::without_cv(element)))
        return integer_object_value(object, identity->integer);
    return object;
  }

  static bool step(Tk token) { return token == Tk::plusplus || token == Tk::minusminus; }

  bool double_element(ast::QualType type) const {
    return sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_) &&
           ast::without_cv(type) == ast::builtin(in_, ast::Builtin::double_);
  }

  ast::NodeId double_value(IntExpression source) {
    const auto conversion = sema::arithmetic_conversion_kind(double_element(source.type), true, false);
    return scalar_conversion(builder_, source, ast::builtin(in_, ast::Builtin::double_), conversion);
  }

  bool indexed_scalar(ast::QualType type) const {
    return admitted_integer_object(in_, type) || double_element(type);
  }

  bool integer_pointer_field(ast::QualType type) const {
    return ast::is_pointer(in_, type) && !sema::Types::is_volatile(type) &&
           admitted_integer_object(in_, ast::pointee_of(in_, type));
  }

  // N3096 §§6.5.2.4, 6.5.3.1, 6.5.16. Both C forms yield a value,
  // including prefix, and the lvalue is evaluated only once.
  Expression update(IntExpression object, u32 begin, u32 op_at, bool prefix, bool unevaluated,
                    bool copy_source = false) {
    using enum IntExpressionProblem;
    const auto type = object.type;
    // N3096 §§6.5.2.4, 6.5.3.2. A record copy from *p++ reads
    // through the old pointer and updates the pointer slot once.
    const bool copy_step = copy_source && record_operand_site_ == begin;
    const bool record_step = !prefix && ((unevaluated && measured_update_ == begin) || copy_step) &&
        object.category == ast::ValueCategory::lvalue && ast::cv_of(type) == ast::Cv::none &&
        record_pointer(in_, type) && calls_ && calls_->lookup_member &&
        calls_->lookup_member->complete(ast::pointee_of(in_, type));
    // Grouping and sizeof can preserve a field designator. Apply
    // the same member limit even when the operator is outside it.
    if ((object.member_declaration && !admitted_integer_value(in_, type) && !integer_pointer_field(type)) ||
        (!record_step && !modifiable_scalar(in_, object)) ||
        (ast::is_pointer(in_, type) && ast::is_void(in_, ast::pointee_of(in_, type))))
      return std::unexpected(IntExpressionError{op_at, invalid_update_target, std::nullopt, begin});
    if (!unevaluated) ++effects_;
    using U = ast::UnaryOp;
    const bool increment = region_.tokens[op_at].kind == Tk::plusplus;
    const auto op = prefix ? (increment ? U::pre_inc : U::pre_dec) : (increment ? U::post_inc : U::post_dec);
    const ast::ExprInfo info{ast::without_cv(type), ast::ValueCategory::prvalue, 0};
    const ast::Unary node{info, op, {object.node, u32(prefix)}};
    IntExpression result{builder_.add(node, pos_ - begin), info.type};
    // N3096 §§6.5.2.4, 6.5.3.1. Prefix is equivalent to compound
    // assignment. Clang drops the restricted range of the old value
    // only after computing a postfix update (#4818).
    if (prefix || !calls_ || calls_->compatibility != ast::Compatibility::clang)
      result.bit_width = object.bit_width;
    return result;
  }

  bool callback_pointer(ast::QualType type) const {
    return ast::is_pointer(in_, type) && ast::is_function(in_, ast::pointee_of(in_, type));
  }

  // N3096 §§6.5.6, 6.5.16.2. A pointer field has the same
  // scaled displacement as a local. Keep the pointed-to cv intact.
  bool pointer_field_step(ast::QualType type, u32 begin, Tk op) const {
    return discarded_root_ == begin && (op == Tk::plusequal || op == Tk::minusequal) &&
           ast::is_pointer(in_, type);
  }

  enum class FieldUse { store, link, link_value, callback, comparison, scalar, pointer_argument, update,
                        indexed_member, indexed_read, indirect_store, copy_source };

  static IntExpressionProblem member_base_problem(FieldUse use) {
    using enum IntExpressionProblem;
    if (use == FieldUse::scalar || use == FieldUse::pointer_argument || use == FieldUse::update ||
        use == FieldUse::indexed_read)
      return unsupported_scalar_member_base;
    if (use == FieldUse::link_value) return unsupported_link_value_base;
    if (use == FieldUse::comparison) return unsupported_comparison_member_base;
    if (use == FieldUse::callback) return unsupported_callback_member_base;
    return unsupported_member_assignment_base;
  }

  // N3096 §§6.5.2.3/3–4, 6.5.16/2. Dot preserves the object
  // designator. Arrow reads its pointer once. Neither loads the record.
  Expression field_member(IntExpression receiver, u32 begin, u32& depth, FieldUse use) {
    using enum IntExpressionProblem;
    const bool indexed_read = use == FieldUse::indexed_read;
    const bool copy_source = use == FieldUse::copy_source;
    if (indexed_read || copy_source) use = FieldUse::scalar;
    const bool guard = use == FieldUse::callback || use == FieldUse::comparison;
    const bool nested = ast::kind_of(receiver.node) == ast::Nodes::index_of<ast::Member>();
    const auto base = nested ? pos_ : begin;
    const auto bad_base = member_base_problem(use);
    bool arrow = kind() == Tk::arrow;
    const auto category = arrow ? ast::ValueCategory::lvalue : receiver.category;
    if (!calls_ || !calls_->lookup_member) return failure_at(base, bad_base);
    if (arrow) {
      if (!record_pointer(in_, receiver.type)) return failure_at(base, bad_base);
    } else if (category == ast::ValueCategory::prvalue ||
               !in_.types.is<ast::TClass>(in_.canonical(receiver.type))) {
      return failure_at(base, bad_base);
    }
    ++pos_;
    if (kind() != Tk::identifier) return failure(expected_assignment_member);
    const auto member_at = pos_++;
    if (arrow && use == FieldUse::store && kind() == Tk::arrow) use = FieldUse::link;
    // N3096 §§6.5.2.3, 6.5.16.1. A dot continues the designator.
    // Only the last field receives the store, including in a union.
    if (use == FieldUse::store && kind() != Tk::period &&
        (!sema::assignment_operator(kind()) || (nested && !arrow && kind() != Tk::equal)))
      return failure(expected_member_assignment_operator);
    auto record = in_.canonical(arrow ? ast::pointee_of(in_, receiver.type) : receiver.type);
    const auto name = in_.names.intern(region_.name(region_.tokens[member_at]));
    const auto member = calls_->lookup_member->find(record, name, true);
    if (!member) {
      if (member.error() != unknown_assignment_member) return failure_at(base, bad_base);
      return failure_at(member_at, use == FieldUse::store || use == FieldUse::link ? unknown_assignment_member : unknown_callback_member);
    }
    const auto reject = [&](IntExpressionProblem problem) {
      return Expression(std::unexpect, member_at, problem, std::nullopt, std::nullopt, member->declaration_token);
    };
    sema::Types types(in_, target_);
    // As in Sema::anonymous_member_object, only the first hop can
    // dereference a pointer. Keep the written name on the leaf alone.
    for (const auto& hop : member->enclosing) {
      if (++depth > max_depth) return failure_at(member_at, nested_too_deeply);
      record = in_.canonical(sema::field_access_type(types, hop.field, record));
      const ast::ExprInfo info{record, category, 0};
      const auto node = sema::field_access_node(info, hop.field, hop.ordinal, arrow, false,
                                                {arrow ? pointer_value(receiver).node : receiver.node, 0});
      receiver = IntExpression{builder_.add(node, member_at - 1 - begin), record, info.category};
      arrow = false;
    }
    if (generic_controller_) calls_->lookup_member->note_designator(member_at, member->declaration_token);
    const auto type = in_.canonical(sema::field_access_type(types, member->field, record));
    // N3096 §§6.5.2.1, 6.7.2.1/20. A flexible member decays at its
    // declared offset. Subscript scaling requires only the complete
    // element, never a fabricated array bound or the padded record size.
    const bool flexible = types.is_array(type) && types.rec(type).bound_value == ast::ConstId::none;
    if (flexible && (!(indexed_read || use == FieldUse::indexed_member) ||
                     !indexed_scalar(types.rec(type).inner)))
      return reject(unsupported_indexed_member);
    const auto storage_type = flexible ? types.rec(type).inner : type;
    // N3096 §§6.3.1.1, 6.3.1.3, 6.5.16.1. Keep the declared width
    // for both reads and stores. The consuming operation promotes a
    // read, and simple assignment converts to the destination type.
    // N3096 §§6.3.1.1, 6.5.16.2. Reuse the scalar integer domain.
    // ScalarAssign promotes the old value and narrows on store.
    const bool integer_field = admitted_integer_value(in_, ast::without_cv(type));
    // N3096 §§5.1.2.3, 6.5.2.3, 6.7.3. A direct int subobject
    // of a volatile linked record uses the ordinary qualified place.
    // Bit-fields have separate load and store operations.
    const bool volatile_int = !arrow && member->enclosing.empty() && !member->field.bit_width &&
                              ast::kind_of(receiver.node) == ast::Nodes::index_of<ast::DeclRef>() &&
                              sema::Types::is_volatile(record) &&
                              ast::without_cv(type) == ast::builtin(in_, ast::Builtin::int_);
    const bool integer = member->enum_integer || integer_field;
    // N3096 §§6.3.2.1/2, 6.5.2.3. A dot traverses a record
    // designator without loading its value or choosing a union arm.
    // N3096 §6.5.3.2. Taking an embedded object's address likewise
    // preserves its qualified field designator through the unary operator.
    // N3096 §6.5.16.1. A whole record member on either side of
    // an assignment retains its type for structure_copy/structure_value.
    const bool whole = category == ast::ValueCategory::lvalue &&
                       (copy_source || (use == FieldUse::store && kind() == Tk::equal));
    const bool payload = (kind() == Tk::period || address_name_ == begin || whole) &&
                         in_.types.is<ast::TClass>(type) &&
                         (use == FieldUse::scalar || use == FieldUse::link_value || use == FieldUse::store || guard);
    if (category == ast::ValueCategory::xvalue && !payload && !integer)
      return reject(unsupported_scalar_member_type);
    // N3096 §§6.5.2.3, 6.5.9, 6.5.16.1. The same double lvalue
    // as a subscripted element can be addressed, stored or compared.
    // Do not project aggregate temporaries or widen the update domain.
    const bool real = !arrow && category == ast::ValueCategory::lvalue && !member->field.bit_width &&
                      double_element(type);
    const bool scalar = (use == FieldUse::scalar && !payload) ||
                        (guard && (integer || (real && use == FieldUse::comparison)) && kind() != Tk::l_paren);
    // N3096 §§6.3.2.1/3, 6.5.2.3/4. Decay selects the first
    // element of a field lvalue. Never treat an array as a callee.
    const bool array = (use == FieldUse::scalar || guard || use == FieldUse::pointer_argument || use == FieldUse::indexed_member) &&
                       kind() != Tk::l_paren && ast::is_array(in_, type);
    // N3096 §§6.3.2.1, 6.5.3.2. Read the pointer, not the structure.
    // The ordinary dereference retains pointee const for the store check.
    if (use == FieldUse::indirect_store) {
      if (kind() != Tk::equal || member->field.bit_width || !integer_pointer_field(type))
        return reject(unsupported_indirect_store_member);
    } else if (use == FieldUse::indexed_member && integer_pointer_field(type)) {
      // N3096 §§6.5.2.1, 6.5.16. Check modifiability on the pointed-to
      // element, independently of top-level const on the pointer field.
      if (member->field.bit_width) return reject(unsupported_indexed_member);
    } else if (use == FieldUse::indexed_member ||
               (indexed_read && array && (types.is_class(types.rec(type).inner) || double_element(types.rec(type).inner)))) {
      // A fixed record array uses the element layout visible at the
      // subscript below, rather than the scalar placement table.
      if (!array || member->field.bit_width)
        return reject(unsupported_indexed_member);
      const auto element = types.innermost_array_element(type);
      if (types.is_class(element) && types.is_array(types.rec(type).inner))
        return reject(unsupported_indexed_member);
      if (!types.is_class(element)) {
        // N3096 §§6.5.2.1, 6.5.16. Require a supported
        // scalar subscript. Preserve const for the lvalue check below.
        if (sema::Types::is_volatile(element)) return reject(unsupported_assignment_member_type);
        if (!indexed_scalar(element) || !types.fixed_scalar_placement(storage_type))
          return reject(unsupported_indexed_member);
      }
    } else if (use == FieldUse::update) {
      // N3096 §6.5.2.4. Keep the pointer lvalue for update().
      // Postfix yields the old pointer to any enclosing dereference.
      if (!admitted_integer_value(in_, type) && !integer_pointer_field(type))
        return reject(invalid_update_target);
    } else if (payload) {
      if (member->field.bit_width || sema::Types::is_volatile(type)) {
        if (use == FieldUse::store) return reject(unsupported_assignment_member_type);
        return reject(use == FieldUse::link_value ? unsupported_link_value_type : unsupported_scalar_member_type);
      }
    } else if (array) {
      if (member->field.bit_width || !admits_array_decay(type) || !types.fixed_scalar_placement(storage_type))
        return reject(unsupported_scalar_member_type);
    } else if (use == FieldUse::pointer_argument) {
      if (member->field.bit_width || sema::Types::is_volatile(type) ||
          (!admitted_call_pointer(in_, type) && !record_pointer(in_, type)))
        return reject(unsupported_context_member_type);
    } else if (scalar) {
      if ((!integer && !real && !integer_pointer_field(type) && !context_pointer(type) && !callback_pointer(type) &&
           !(generic_controller_ && record_pointer(in_, type))) ||
          (sema::Types::is_volatile(type) && !volatile_int &&
           !(generic_controller_ && address_name_ == begin && integer)))
        return reject(use == FieldUse::comparison ? unsupported_comparison_member_type : unsupported_scalar_member_type);
    } else if (guard) {
      // N3096 §§6.3.2.1/2, 6.5.3.3. Logical negation reads the
      // pointer once, regardless of the pointee's completeness.
      // Keep call and equality admission separate from the truth test.
      const bool negated = negated_name_ == begin && kind() != Tk::l_paren &&
                           ast::is_pointer(in_, type) && !callback_pointer(type);
      if (negated && sema::Types::is_volatile(type)) return reject(volatile_negated_pointer_member);
      // N3096 §6.5.9. Defer object pointer equality and null conversion
      // to the binary expression, just as for a named pointer.
      const bool compared = use == FieldUse::comparison && ast::is_pointer(in_, type);
      const bool link = kind() != Tk::l_paren && (negated || compared || record_pointer(in_, type));
      if (sema::Types::is_volatile(type) || (!link && !callback_pointer(type)))
        return reject(use == FieldUse::comparison ? unsupported_comparison_member_type : unsupported_callback_member_type);
    } else if (use == FieldUse::link || use == FieldUse::link_value) {
      // An intermediate field can be const. Only the final destination
      // must be modifiable. Never strip volatile from a field read.
      if (!record_pointer(in_, type) || sema::Types::is_volatile(type))
        return reject(use == FieldUse::link_value ? unsupported_link_value_type : unsupported_assignment_member_type);
    } else {
      const bool displacement = pointer_field_step(type, begin, kind());
      if (kind() != Tk::equal && !integer_field && !displacement)
        return failure(expected_member_assignment_operator);
      if (sema::Types::is_const(type)) return reject(unmodifiable_assignment_member);
      if (displacement && context_pointer(type)) return failure(invalid_pointer_compound);
      if (displacement && !integer_pointer_field(type))
        return reject(unsupported_assignment_member_type);
      // N3096 §6.5.16.1. Keep the qualified pointee for the same
      // assignment conversion as a pointer slot of the declared type.
      const bool direct_store = volatile_int && use == FieldUse::store && discarded_root_ == begin && kind() == Tk::equal;
      if ((sema::Types::is_volatile(type) && !direct_store) ||
          (!integer && !real && !displacement && !integer_pointer_field(type) && !context_pointer(type) &&
           !record_pointer(in_, type) && !callback_pointer(type)))
        return reject(unsupported_assignment_member_type);
    }
    if (++depth > max_depth) return failure_at(member_at, nested_too_deeply);
    const ast::ExprInfo info{type, category, 0, member->field.bit_width};
    const auto node = sema::field_access_node(info, member->field, member->ordinal, arrow, false,
                                              {arrow ? pointer_value(receiver).node : receiver.node, 0});
    const IntExpression field{builder_.add(node, pos_ - begin), type, info.category, {}, {},
                              member->declaration_token, info.bit_width, member_at};
    if (array) {
      // before_decay recovers this same lvalue under unary & and
      // sizeof uses its full type without evaluating the receiver.
      auto value = array_decay(field.node, type);
      value.member_declaration = member->declaration_token;
      return value;
    }
    // N3096 §§6.3.1.1, 6.7.2.2. These enums are compatible with
    // int or unsigned int. Read the nominal type before converting.
    // Unevaluated arithmetic needs the same promoted operand type.
    // N3096 §§6.3.2.1, 6.5.8. Keep a pointer designator for
    // pointer_value and the same operand checks as a named pointer.
    // N3096 §6.5.2.3/3. Preserve the temporary through nested dots
    // only. Even under & or an assignment, the leaf is a C value.
    if (category == ast::ValueCategory::xvalue && !payload)
      return integer_object_value(field, member->enum_integer);
    if (scalar && info.bit_width && assignment_site_ == begin && kind() == Tk::equal) {
      if (sema::Types::is_const(type)) return reject(unmodifiable_assignment_member);
      return field;
    }
    if (!scalar || payload || real || ast::is_pointer(in_, type) ||
        (member->enum_integer && assignment_site_ == begin && kind() == Tk::equal) ||
        (generic_controller_ && address_name_ == begin) ||
        ((unevaluated_ || address_name_ == begin) && !member->enum_integer)) return field;
    if (volatile_int && !unevaluated_) ++effects_;
    return integer_object_value(field, member->enum_integer);
  }

  // N3096 §§6.3.2.1, 6.5.16. File and block enum objects share
  // the same assignment conversion. Only a read needs the integer value.
  Expression enum_designator(IntExpression object) {
    if (const auto integer = enum_representation(object.type)) {
      if (address_name_ == pos_ - 1 || measured_name_ == pos_ - 1 ||
          (assignment_site_ == pos_ - 1 && kind() == Tk::equal)) return object;
      return integer_object_value(object, integer);
    }
    return failure_at(pos_ - 1, IntExpressionProblem::unsupported_identifier_operand);
  }

  IntExpression integer_object_value(IntExpression object, std::optional<ast::QualType> underlying = {}) {
    const auto type = underlying.value_or(ast::without_cv(object.type));
    IntExpression value{convert_int_expression(builder_, object, type), type};
    value.bit_width = object.bit_width;
    value.bit_token = object.bit_token;
    if (in_.types.is<ast::TEnum>(ast::without_cv(object.type)))
      value.nominal_enum = ast::without_cv(object.type);
    return value;
  }

  // N3096 §§6.3.2.1/2, 6.5.2.3/4. Each arrow reads its receiver
  // once. Bound the path by the same depth budget as subscripting.
  bool link_start() const {
    if (kind() == Tk::amp) return true;
    if (kind() != Tk::identifier) return false;
    if (pos_ + 1 == end_) return true;
    const auto next = region_.tokens[pos_ + 1].kind;
    return next == Tk::arrow || next == Tk::period || next == Tk::comma;
  }

  Expression link_value(u32& depth, FieldUse use) {
    if (kind() != Tk::amp && kind() != Tk::star) return field_path(depth, use);
    const auto saved = std::exchange(record_operand_site_, pos_);
    auto value = unary(depth);
    record_operand_site_ = saved;
    return value;
  }

  Expression field_path(u32& depth, FieldUse use, u32 receiver_offset = 0) {
    const auto begin = pos_;
    const auto saved = std::exchange(record_operand_site_, begin + receiver_offset);
    const bool read = use == FieldUse::indexed_read || use == FieldUse::scalar ||
                      use == FieldUse::copy_source || use == FieldUse::comparison;
    // N3096 §§6.5.2.3, 6.5.16.1. Use the record receiver for both
    // store forms. Only arrow reads a pointer value.
    const bool member_store = (use == FieldUse::store || use == FieldUse::indexed_member) && pos_ + 1 < end_ &&
                             (region_.tokens[pos_ + 1].kind == Tk::arrow || region_.tokens[pos_ + 1].kind == Tk::period);
    auto value = primary(depth, read || member_store ? PrimaryUse::field_receiver : PrimaryUse::ordinary);
    record_operand_site_ = saved;
    if (!value && (use == FieldUse::link_value ||
                   (receiver_offset == 1 && region_.tokens[begin + 1].kind == Tk::amp))) return value;
    if (!value) return failure_at(begin, member_base_problem(use));
    return field_suffix(value, begin, depth, use);
  }

  Expression field_suffix(Expression value, u32 begin, u32& depth, FieldUse use) {
    while (value && (kind() == Tk::arrow || kind() == Tk::period)) {
      value = field_member(*value, begin, depth, use);
      if (value && kind() == Tk::period && in_.types.is<ast::TClass>(value->type)) continue;
      if (use == FieldUse::scalar || use == FieldUse::pointer_argument || use == FieldUse::update ||
          use == FieldUse::indexed_read) break;
      if ((use == FieldUse::comparison || use == FieldUse::callback) && kind() != Tk::arrow) break;
    }
    return value;
  }

  // N3096 §§6.3.2.1, 6.5.1, 6.5.2.2. Only parentheses may surround a
  // whole operand. Leave their construction to the expression parser.
  std::optional<u32> after_group(std::optional<u32> start, u32 begin) const {
    if (!start || begin < *start || begin - *start > max_depth) return std::nullopt;
    auto after = pos_;
    for (auto i = *start; i < begin; ++i) {
      if (region_.tokens[i].kind != Tk::l_paren || after == end_ ||
          region_.tokens[after++].kind != Tk::r_paren) return std::nullopt;
    }
    return after;
  }

  bool whole_row_argument(u32 begin) const {
    const auto after = after_group(row_argument_, begin);
    return after && *after < end_ &&
           (region_.tokens[*after].kind == Tk::comma || region_.tokens[*after].kind == Tk::r_paren);
  }

  enum class PostfixUse { ordinary, prefix_update, copy_source, address };

  Expression postfix(u32& depth, PostfixUse context = PostfixUse::ordinary) {
    // N3096 §6.5.2.1. Either operand can be the index in E1[E2].
    const auto before_designator = effects_;
    const bool prefix_update = context == PostfixUse::prefix_update;
    const auto begin = pos_;
    // N3096 §§6.5.2.3–4, 6.5.3.1. Keep the field lvalue for the
    // ordinary unary update path. In (*p).field the existing primary
    // parser builds the dereference and parentheses at their own sites.
    std::optional<u32> update_receiver;
    std::optional<FieldUse> indexed_member;
    const auto updating = [&](u32 member_op) {
      return prefix_update || (end_ - member_op > 2 && step(region_.tokens[member_op + 2].kind));
    };
    // N3096 §§6.5.1.1, 6.5.2.3, 6.5.3.2. In a constant expression
    // the controller can still take a field's address. Keep the normal
    // member path and unary checks without reading the record.
    if (constant_ && generic_controller_ && context == PostfixUse::address &&
        end_ - begin >= 2 && kind() == Tk::identifier && region_.tokens[begin + 1].kind == Tk::period) {
      address_name_ = begin;
      return field_path(depth, FieldUse::scalar);
    }
    if (!constant_ && end_ - begin >= 2) {
      const auto tokens = std::span{region_.tokens}.subspan(begin, end_ - begin);
      const auto compound = [&](u32 op) {
        if (prefix_update || tokens.size() <= op + 2) return false;
        const auto after = tokens[op + 2].kind;
        return after != Tk::equal && sema::assignment_operator(after);
      };
      const auto next = tokens[1].kind;
      // N3096 §§6.5.2.2–3, 6.5.3.2. In (*p->handler)(args)
      // the indirection belongs to the designator, before the call.
      if (tokens.size() >= 7 && kind() == Tk::l_paren && next == Tk::star &&
          tokens[2].kind == Tk::identifier && (tokens[3].kind == Tk::arrow || tokens[3].kind == Tk::period) &&
          tokens[4].kind == Tk::identifier && tokens[5].kind == Tk::r_paren && tokens[6].kind == Tk::l_paren) {
        pos_ += 2;
        const auto field = field_path(depth, FieldUse::callback);
        if (!field) return field;
        if (!callback_pointer(field->type))
          return failure_at(begin + 4, IntExpressionProblem::unsupported_callback_member_type);
        const auto callee = grouped_indirection(*field, begin);
        return call(depth, {begin + 4, pos_}, {.indirect = &callee});
      }
      if (kind() == Tk::identifier && (next == Tk::arrow || next == Tk::period)) {
        // N3096 §§6.5.2.2–3. The call is a postfix expression. Read
        // the selected pointer once, including on each loop iteration.
        if (named_call_start(begin)) {
          const auto field = field_path(depth, FieldUse::callback);
          if (!field) return field;
          return call(depth, {pos_ - 1, pos_}, {.indirect = &*field});
        }
        if (compound(1)) return field_path(depth, FieldUse::store);
        // N3096 §§6.5.2.1, 6.5.2.3. Feed the decayed member into
        // the same subscript as a named array or pointer.
        if (tokens.size() >= 4 && tokens[3].kind == Tk::l_square) {
          indexed_member = context == PostfixUse::copy_source || discarded_root_ == begin
              ? FieldUse::indexed_member : FieldUse::indexed_read;
        } else if (updating(begin + 1)) {
          update_receiver = 0;
        } else {
          // A discarded conditional still reads its test.
          const bool test = tokens.size() >= 4 && tokens[3].kind == Tk::question;
          const auto use = context == PostfixUse::copy_source ? FieldUse::copy_source
                         : test ? FieldUse::scalar
                         : comparison_site_ == begin ? FieldUse::comparison
                         : record_operand_site_ == begin && next == Tk::arrow ? FieldUse::callback
                         : discarded_root_ == begin ? FieldUse::store : FieldUse::scalar;
          return field_path(depth, use);
        }
      } else if (kind() == Tk::l_paren && (next == Tk::identifier || next == Tk::amp)) {
        // N3096 §§6.5.1, 6.5.2.3, 6.5.3.2. The group contains
        // either a pointer read or an address. Let the ordinary
        // primary expression preserve that distinction and the sites.
        const u32 name = next == Tk::amp ? 2 : 1;
        // The grouped address can designate a member of the named
        // object. Keep the receiver and field offsets in the normal path.
        const bool embedded = next == Tk::amp && tokens.size() >= name + 3 &&
            (tokens[name + 1].kind == Tk::arrow || tokens[name + 1].kind == Tk::period) &&
            tokens[name + 2].kind == Tk::identifier;
        const auto close = name + (embedded ? 3 : 1);
        if (tokens.size() >= close + 3 && tokens[name].kind == Tk::identifier &&
            tokens[close].kind == Tk::r_paren && tokens[close + 1].kind == Tk::arrow) {
          if (discarded_root_ == begin && tokens.size() >= close + 4 &&
              sema::assignment_operator(tokens[close + 3].kind))
            return field_path(depth, FieldUse::store, 1);
          if (embedded && !updating(begin + close + 1))
            return field_path(depth, FieldUse::scalar, 1);
        }
      } else if (tokens.size() >= 5 && kind() == Tk::l_paren && next == Tk::star &&
                 tokens[2].kind == Tk::identifier && tokens[3].kind == Tk::r_paren &&
                 tokens[4].kind == Tk::period) {
        if (compound(4)) return field_path(depth, FieldUse::store, 2);
        if (!updating(begin + 4)) return field_path(depth, FieldUse::scalar, 2);
        update_receiver = 2;
      }
    }
    const bool member_read = indexed_member == FieldUse::indexed_read;
    auto left = indexed_member ? field_path(depth, *indexed_member)
              : update_receiver ? field_path(depth, FieldUse::update, *update_receiver) : primary(depth);
    // N3096 §6.5.2.3/4. The pointer is a value, but its pointee
    // designates storage. Evaluate the call once as the arrow base.
    if (left && left->direct_call() && kind() == Tk::arrow && record_pointer(in_, left->type)) {
      const auto saved = address_name_;
      if (context == PostfixUse::address) address_name_ = begin;
      const bool store = end_ - pos_ >= 3 && sema::assignment_operator(region_.tokens[pos_ + 2].kind);
      auto field = field_suffix(left, begin, depth, store ? FieldUse::store : FieldUse::scalar);
      address_name_ = saved;
      return field;
    }
    if (left && kind() == Tk::period &&
        (ast::kind_of(left->node) == ast::Nodes::index_of<ast::Assign>() ||
         (region_.tokens[begin].kind == Tk::l_paren && region_.tokens[begin + 1].kind == Tk::kw_static &&
          ast::kind_of(left->node) == ast::Nodes::index_of<ast::LocalRef>() && in_.types.is<ast::TClass>(left->type))))
      return field_suffix(left, begin, depth, FieldUse::scalar);
    // N3096 §§6.3.2.1, 6.5.2.1. A buffer field already has
    // pointer type. The subscript reads it once via pointer_binary.
    if (member_read && left && !integer_pointer_field(left->type)) {
      sema::Types types(in_, target_);
      if (!left->array_type || (!record_pointer(in_, left->type) &&
                                !indexed_scalar(types.innermost_array_element(*left->array_type))))
        return failure(IntExpressionProblem::unsupported_identifier_operand);
    }
    while (left && (kind() == Tk::l_square || step(kind()))) {
      if (step(kind())) {
        const auto at = pos_++;
        if (++depth > max_depth) return failure_at(at, IntExpressionProblem::nested_too_deeply);
        left = update(*left, begin, at, false, unevaluated_, context == PostfixUse::copy_source);
        continue;
      }
      const auto bracket = pos_++;
      if (kind() == Tk::r_square) return failure(IntExpressionProblem::expected_expression);
      const auto right_at = pos_;
      u32 right_depth = 0;
      // N3096 §§6.5.2.1, 6.7.2.2. The index has its own integer
      // operands even when the enclosing store restricts bare names.
      const auto outer_enumerator = std::exchange(allow_enumerator_, true);
      const auto right = comma_expression(right_depth);
      allow_enumerator_ = outer_enumerator;
      if (!right) return right;
      if (kind() != Tk::r_square) return invalid_continuation();
      ++pos_;
      depth = 2 + std::max(depth, right_depth);
      if (depth > max_depth) return failure_at(bracket, IntExpressionProblem::nested_too_deeply);
      const bool lp = ast::is_pointer(in_, left->type);
      if (is_nullptr(*left) || is_nullptr(*right) || lp == ast::is_pointer(in_, right->type) ||
          ast::is_void(in_, ast::pointee_of(in_, lp ? left->type : right->type)))
        return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
      // N3096 §§6.5.2.1, 6.5.6. Even &p[i] needs a complete
      // referent for the stride. A later definition cannot supply it.
      const auto pointer = lp ? left->type : right->type;
      const bool record = record_pointer(in_, pointer);
      if (callback_pointer(pointer) || (record && (!calls_ || !calls_->lookup_member ||
          !calls_->lookup_member->complete(ast::pointee_of(in_, pointer)))))
        return failure_at(bracket, IntExpressionProblem::incomplete_subscript_element);
      // E1[E2] is *((E1)+(E2)) in either operand order. The C++ subscript
      // would sequence its operands (N3096 §§6.5/3, 6.5.2.1/2).
      const auto address = pointer_binary(*left, *right, ast::BinaryOp::add, begin, right_at);
      left = dereference(address, begin, 0);
      // N3096 §§6.5.2.1–2. Keep the selected slot as the callee.
      // The implicit load and the index expression each occur once.
      // A store takes the same selected lvalue without a load.
      if (callback_pointer(left->type) && discarded_root_ == begin && kind() == Tk::equal)
        return left;
      if (callback_pointer(left->type) && kind() == Tk::l_paren)
        return call(depth, {begin, pos_}, {.indirect = &*left, .designator_effect = effects_ != before_designator});
      // N3096 §§6.5.2.4, 6.5.3.1. Both updates consume the same
      // element lvalue. Never reparse the index or update a decayed row.
      if (indexed_member && double_element(left->type)) {
        // N3096 §§6.5.2.1, 6.5.16.1. Keep the indexed lvalue and
        // its single index evaluation. Never route it to integer update.
        if (discarded_root_ == begin && kind() == Tk::equal) {
          if (sema::Types::is_const(left->type))
            return failure(IntExpressionProblem::unmodifiable_assignment_member);
          return left;
        }
        if (member_read) return left;
        return failure(IntExpressionProblem::unsupported_identifier_operand);
      }
      if (indexed_member && !record && !left->array_type) {
        if (step(kind())) continue;
        if (prefix_update) return left;
      }
      // N3096 §§6.3.2.1, 6.5.2.1. Preserve the row stride through
      // array decay. Only the final integer undergoes lvalue conversion.
      // N3096 §§6.5.2.1, 6.5.3.4. The index has been checked, but
      // sizeof consumes only the complete row type, without loading it.
      // Do not admit a record inside an arithmetic operand or another
      // subscript. Only grouping can separate the row from sizeof.
      if (record && measured_row_ == begin && kind() != Tk::period) {
        auto after = pos_;
        for (auto open = begin; open && region_.tokens[open - 1].kind == Tk::l_paren; --open) {
          if (after == end_ || region_.tokens[after].kind != Tk::r_paren)
            return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
          ++after;
        }
        const auto next = after < end_ ? region_.tokens[after].kind : Tk::eof;
        if (next != Tk::period && next != Tk::arrow && next != Tk::l_square && next != Tk::l_paren && !step(next))
          return left;
      }
      if (member_read) {
        // N3096 §§6.5.2.1, 6.5.2.3. Select directly on the qualified
        // element lvalue, without loading the record or replaying the index.
        if (record) {
          if (kind() != Tk::period) return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
          if (begin && discarded_root_ == begin - 1 && region_.tokens[begin - 1].kind == Tk::star)
            return field_member(*left, begin, depth, FieldUse::indirect_store);
          const auto use = comparison_site_ == begin ? FieldUse::comparison : FieldUse::scalar;
          auto field = field_suffix(left, begin, depth, use);
          if (field && field->array_type) return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
          return field;
        }
        if (left->array_type) {
          // N3096 §§6.3.2.1, 6.5.16.1. The dereferenced row has
          // already decayed. Its element pointer goes through the usual
          // assignment checks, including qualification and compatibility.
          if ((row_assignment_site_ == begin && pos_ == end_) || whole_row_argument(begin)) return left;
          // N3096 §§6.3.2.1, 6.5.3.4. sizeof recovers the full row
          // type through grouping. Still check any further postfix operators.
          // Evaluated grouped rows must not bypass the member store checks.
          if (!unevaluated_ && kind() != Tk::l_square)
            return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
          continue;
        }
        // N3096 §6.5.3.2/3. Under & the final subscript designates
        // the element without reading it, including at one past the end.
        if (unevaluated_ || context == PostfixUse::address) return left;
        return integer_object_value(*left);
      }
      // N3096 §§6.5.2.1, 6.5.16.1–2. Pass the subscript lvalue to
      // ScalarAssign so a compound operation evaluates its index once.
      if (indexed_member && !record) {
        // Each intermediate row has already decayed with its own stride.
        // Only the final scalar designates the assignment destination.
        if (left->array_type) {
          if (kind() == Tk::l_square) continue;
          return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
        }
        if (discarded_root_ == begin && sema::assignment_operator(kind())) return left;
        return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
      }
      if (record) {
        // Keep the qualified lvalue for . and &. Never request a
        // whole-record value from the scalar expression reader.
        if (!indexed_member && kind() == Tk::period) {
          // N3096 §§6.5.2.3–4, 6.5.3.1. Retain the field designator
          // for the same prefix or postfix operation as a direct member.
          // The receiver already contains the single index evaluation.
          if (updating(pos_)) {
            left = field_suffix(left, begin, depth, FieldUse::update);
            continue;
          }
          const auto after = end_ - pos_ > 2 ? region_.tokens[pos_ + 2].kind : Tk::eof;
          const bool store = discarded_root_ == begin && sema::assignment_operator(after);
          return field_suffix(left, begin, depth, store ? FieldUse::store : FieldUse::scalar);
        }
        if ((discarded_root_ == begin && kind() == Tk::equal) ||
            (context == PostfixUse::copy_source && (kind() == Tk::eof || kind() == Tk::comma)))
          return left;
        if (!indexed_member && begin && record_operand_site_ == begin - 1 && region_.tokens[begin - 1].kind == Tk::amp)
          return left;
        return failure_at(bracket, IntExpressionProblem::unsupported_identifier_operand);
      }
    }
    // N3096 §§6.5.1.1 and 6.5.2.3. Check a grouped pointer
    // receiver in the unevaluated controller just as under unary &.
    if (left && (generic_controller_ ||
                 (unevaluated_ && measured_update_ && begin <= *measured_update_)) &&
        kind() == Tk::arrow && record_pointer(in_, left->type))
      return field_suffix(left, begin, depth, FieldUse::scalar);
    return left;
  }

  struct SizeBound {
    ast::ConstId value;
    u32 at;
  };

  // N3096 §§6.3.2.1, 6.5.3.4, N3220 §§6.3.2.1, 6.5.4.4. All admitted
  // operands have fixed size. Only the size_t constant reaches the body.
  Expression measure_value(ast::QualType type, u32 begin, u32 operand_at,
                          std::span<const SizeBound> bounds = {},
                          std::optional<ast::QualType> grouped_pointer = {}) {
    using enum IntExpressionProblem;
    // N3096 §6.5.3.4. Both operators use target placement and
    // produce size_t constants. A fixed array retains element alignment.
    const bool alignment = region_.tokens[begin].kind == Tk::kw_alignof;
    const auto incomplete = alignment ? incomplete_alignof_type : incomplete_sizeof_type;
    const auto unsupported = alignment ? unsupported_alignof_operand : unsupported_sizeof_operand;
    sema::Types types(in_, target_);
    if (ast::is_void(in_, type)) return failure_at(operand_at, incomplete);
    if (types.is_array(type) && types.rec(type).bound_value == ast::ConstId::none)
      return failure_at(operand_at, incomplete);
    // N3096 §§6.5.3.4, 6.7.8. Consult the same completed layout
    // used for member lookup, without evaluating a record operand.
    const auto element = types.innermost_array_element(type);
    std::optional<ast::Placed> layout;
    if (types.is_class(element) && calls_ && calls_->lookup_member &&
        !grouped_pointer && (alignment || sema::Sema::cv_within(ast::cv_of(element), ast::Cv::const_))) {
      const auto record = calls_->lookup_member->placement(ast::without_cv(element), alignment,
                                                            !bounds.empty() || types.is_array(type));
      if (!record) return failure_at(operand_at, record.error());
      layout = types.fixed_placement(type, *record);
    } else if (types.is_enum(element)) {
      if (const auto integer = enum_representation(element))
        if (const auto scalar = types.fixed_scalar_placement(*integer))
          layout = types.fixed_placement(type, *scalar);
    } else {
      layout = types.fixed_scalar_placement(type);
    }
    if (!layout) return failure_at(operand_at, unsupported);
    // N3096 §§6.7.6.2, 6.7.7. Apply abstract declarator suffixes
    // inside out, starting with the entire element (possibly a typedef).
    const auto mode = calls_ ? calls_->compatibility : ast::Compatibility::spec;
    for (const auto& bound : std::views::reverse(bounds)) {
      const auto count = fixed_array_count(in_, target_, mode, bound.value, layout->size);
      if (!count) return failure_at(bound.at, unsupported);
      layout = ast::array_placed(*layout, *count, ast::ptrdiff_max_bytes(target_));
      if (layout->overflow) return failure_at(bound.at, unsupported);
      if (grouped_pointer) type = types.array(type, *count);
    }
    if (grouped_pointer) {
      layout = types.fixed_scalar_placement(bind_row_pointer(in_, *grouped_pointer, type));
      if (!layout) return failure_at(operand_at, unsupported);
    }
    return integer_literal(target_.size_type, alignment ? layout->align : layout->size, pos_ - begin);
  }

  // N3096 §§6.7.7–8. A type-name in sizeof, _Generic or a cast observes the
  // same ordinary identifier scope. Leave a hidden typedef unconsumed.
  void type_specifiers(BuiltinSpecifiers& specs, u32& next) {
    const auto lookup = calls_ ? calls_->lookup_typedef : std::nullopt;
    while (next < end_ && specs.add(region_.tokens[next].kind, next, lookup)) ++next;
  }

  // Use the enclosing parser's frame and stack guards even when the
  // bound contains another sizeof. A fixed bound must itself be constant
  // even inside an unevaluated operand. Only its own effects count.
  std::expected<ast::ConstId, IntExpressionError> layout_subscript(u32& depth, IntExpressionProblem unsupported) {
    const auto at = ++pos_;
    if (kind() == Tk::r_square) return std::unexpected(IntExpressionError{at, unsupported});
    u32 child_depth = 0;
    const auto constant = std::exchange(constant_, true);
    const auto unevaluated = std::exchange(unevaluated_, false);
    const auto comma = std::exchange(has_constant_comma_, false);
    const auto effects = std::exchange(effects_, 0);
    auto bound = expression(child_depth);
    effects_ = effects;
    has_constant_comma_ = comma;
    unevaluated_ = unevaluated;
    constant_ = constant;
    if (!bound) return std::unexpected(bound.error());
    if (kind() != Tk::r_square) return std::unexpected(IntExpressionError{pos_, unsupported});
    ++pos_;
    const auto mode = calls_ ? calls_->compatibility : ast::Compatibility::spec;
    const auto value = checked_integer_operand(in_, target_, mode, builder_, *bound, {{}, at});
    if (!value) return std::unexpected(IntExpressionError{value.error().where.offset, unsupported});
    depth = std::max(depth, child_depth);
    return *value;
  }

  // N3096 §§6.5.3.4, 6.5.4, 6.7.2.3. A cast and sizeof
  // resolve the same visible tag, independently of ordinary names.
  std::optional<ast::QualType> type_name_base(BuiltinSpecifiers& specs, u32& cursor,
                                              std::optional<ast::QualType> base, bool layout = false) {
    const auto token = [&] { return cursor < end_ ? region_.tokens[cursor].kind : Tk::eof; };
    const bool enumeration = layout && token() == Tk::kw_enum;
    if (!base && (enumeration || token() == Tk::kw_struct || (layout && token() == Tk::kw_union))) {
      ++cursor;
      if (!calls_ || token() != Tk::identifier) return std::nullopt;
      std::optional<ast::QualType> tag;
      if (enumeration) {
        if (!calls_->enum_tag) return std::nullopt;
        if (const auto entry = (*calls_->enum_tag)(cursor)) tag = entry->underlying;
      } else if (layout && calls_->lookup_member) {
        tag = calls_->lookup_member->layout_type(cursor, std::nullopt);
      } else if (calls_->lookup_tag) {
        tag = (*calls_->lookup_tag)(cursor);
      }
      if (!tag) return std::nullopt;
      ++cursor;
      while (token() == Tk::kw_const || token() == Tk::kw_volatile) {
        specs.add(token(), cursor);
        ++cursor;
      }
      base = in_.qualified(*tag, specs.qualifiers());
    }
    return base;
  }

  void note_alias(BuiltinSpecifiers& specs, u32 type_at) {
    // Keep the written alias after the type name folds to a literal.
    // Ordinary lookup above has already checked for hidden names.
    if (specs.written_alias() && calls_ && calls_->lookup_member) {
      for (auto at = type_at; at < pos_; ++at) {
        if (region_.tokens[at].kind != Tk::identifier) continue;
        calls_->lookup_member->layout_type(at, specs.written_alias());
        break;
      }
    }
  }

  Expression measure_type(u32& depth, BuiltinSpecifiers& specs) {
    using enum IntExpressionProblem;
    const bool alignment = kind() == Tk::kw_alignof;
    const auto unsupported = alignment ? unsupported_alignof_operand : unsupported_sizeof_operand;
    const auto invalid = alignment ? invalid_alignof_type : invalid_sizeof_type;
    const u32 begin = pos_;
    if (alignment) {
      ++pos_;
      if (kind() != Tk::l_paren) return failure(expected_alignof_open_paren);
      ++pos_;
      if (kind() == Tk::r_paren || kind() == Tk::eof) return failure(invalid);
    }
    const u32 type_at = begin + 2;
    // A struct tag still needs lookup. Other initial specifiers
    // were consumed by the type-name lookahead.
    if (!alignment) {
      const auto first = region_.tokens[type_at].kind;
      pos_ = type_at + (first != Tk::kw_struct && first != Tk::kw_union && first != Tk::kw_enum);
    }
    type_specifiers(specs, pos_);
    const bool tag = kind() == Tk::kw_struct || kind() == Tk::kw_union || kind() == Tk::kw_enum;
    if (alignment && pos_ == type_at && !tag) return failure(unsupported);
    const auto site = alignment && tag ? pos_ + 1 : type_at;
    const auto type = specs.resolve(in_);
    if (!type) return failure_at(type.error().token, invalid);
    note_alias(specs, type_at);
    const auto resolved = type_name_base(specs, pos_, *type, alignment || kind() == Tk::kw_union || kind() == Tk::kw_enum);
    if (!resolved) return failure(invalid);
    auto operand = in_.canonical(*resolved);
    const auto tokens = std::span(region_.tokens).first(end_);
    std::optional<ast::QualType> grouped_pointer;
    if (kind() == Tk::l_paren) {
      // N3096 §§6.5.3.4, 6.7.7. In (*)[N] validate the complete
      // row before measuring its pointer. In *[N] measure N pointers.
      const sema::Types types(in_, target_);
      if (!admitted_integer_object(in_, types.innermost_array_element(operand)))
        return failure(unsupported);
      ++pos_;
      grouped_pointer = operand;
      if (kind() != Tk::star || !pointer_declarator(in_, *grouped_pointer, tokens, pos_, RowPointers::bind) ||
          kind() != Tk::r_paren) return failure(unsupported);
      ++pos_;
    } else if (!pointer_declarator(in_, operand, tokens, pos_, RowPointers::bind)) {
      return failure(unsupported);
    }
    std::vector<SizeBound> bounds;
    if (kind() == Tk::l_square) {
      const sema::Types types(in_, target_);
      u32 rank = types.array_rank(operand);
      while (kind() == Tk::l_square) {
        if (++rank > max_fixed_array_rank) return failure(unsupported);
        const auto at = pos_ + 1;
        const auto value = layout_subscript(depth, unsupported);
        if (!value) return std::unexpected(value.error());
        bounds.push_back({*value, at});
      }
    }
    if (kind() == Tk::eof) return failure(alignment ? expected_alignof_close_paren : expected_close_paren);
    if (kind() != Tk::r_paren) return failure(unsupported);
    ++pos_;
    if (++depth > max_depth) return failure_at(begin, nested_too_deeply);
    // As for a named array object, sizeof preserves the complete
    // array type supplied by a typedef (N3096 §§6.5.3.4, 6.7.8).
    if (alignment || grouped_pointer || ast::is_array(in_, operand) || in_.types.is<ast::TClass>(operand) ||
        in_.types.is<ast::TEnum>(ast::without_cv(operand)))
      return measure_value(operand, begin, site, bounds, grouped_pointer);
    auto element = operand;
    while (ast::is_pointer(in_, element)) element = ast::pointee_of(in_, element);
    if (ast::is_array(in_, element)) return measure_value(operand, begin, type_at, bounds);
    const auto base = ast::builtin_of(in_, element);
    if (!base || (*base != ast::Builtin::void_ && !ast::is_arithmetic(*base)))
      return failure_at(type_at, unsupported);
    return measure_value(operand, begin, type_at, bounds);
  }

  Expression unary(u32& depth, SlotAddress slot_address = SlotAddress::none,
                   std::optional<ast::QualType> enum_parameter = std::nullopt,
                   PostfixUse context = PostfixUse::ordinary) {
    const u32 begin = pos_;
    // C cast-expressions and unary prefix operators associate to the
    // right (N3096 §§6.5.3, 6.5.4). A parenthesis without a type specifier
    // still begins an ordinary grouped expression. Only casts need storage.
    struct Cast {
      u32 begin, operand;
      ast::QualType type;
      std::optional<ast::QualType> enumeration = std::nullopt;
    };
    std::vector<Cast> casts;
    // An inner update in sizeof ++x is unevaluated, but an outer
    // update such as ++*(&a[sizeof x]) still has its usual effect.
    u32 first_sizeof = end_;
    BuiltinSpecifiers size_specs;
    for (u32 count = 0;; ++count) {
      if (kind() == Tk::kw_sizeof) {
        if (pos_ + 1 < end_ && compound_literal_brace(region_, pos_ + 1, end_))
          return failure_at(pos_ + 1, IntExpressionProblem::unsupported_compound_literal_context);
        // A visible typedef can start the type-name (N3096 §§6.7.7, 6.7.8/3,
        // N3220 §§6.7.8, 6.7.9/3). A nearer object leaves the parentheses
        // for ordinary expression parsing, including postfix operators.
        if (end_ - pos_ > 2 && region_.tokens[pos_ + 1].kind == Tk::l_paren &&
            (region_.tokens[pos_ + 2].kind == Tk::kw_struct || region_.tokens[pos_ + 2].kind == Tk::kw_union ||
             region_.tokens[pos_ + 2].kind == Tk::kw_enum ||
             size_specs.add(region_.tokens[pos_ + 2].kind, pos_ + 2, calls_ ? calls_->lookup_typedef : std::nullopt)))
          break;
        first_sizeof = std::min(first_sizeof, pos_);
        ++pos_;
      } else if (kind() == Tk::l_paren && pos_ + 1 < end_) {
        if (compound_literal_brace(region_, pos_, end_)) break;
        BuiltinSpecifiers specs;
        u32 next = pos_ + 1;
        using enum IntExpressionProblem;
        type_specifiers(specs, next);
        if (generic_controller_ && next < end_ && region_.tokens[next].kind == Tk::kw_struct) {
          auto cursor = pos_;
          const auto record = record_cast_type(cursor);
          if (!record || enum_parameter) return failure_at(next, unsupported_body_int_cast_type);
          casts.push_back({pos_, cursor, ast::without_cv(*record)});
          pos_ = cursor;
          if (count == max_depth) return failure_at(begin, nested_too_deeply);
          continue;
        }
        const bool tagged = next < end_ && region_.tokens[next].kind == Tk::kw_enum;
        if (!tagged && next == pos_ + 1) {
          if (enum_parameter && pos_ == begin) return failure_at(next, unsupported_body_int_cast_type);
          break;
        }
        const auto type = specs.resolve(in_);
        if (!type) return failure_at(type.error().token, unsupported_body_int_cast_type);
        if (tagged) {
          // N3096 §§6.5.4, 6.7.2.2. The first fixed declaration or
          // completed ordinary list supplies the compatible integer.
          // A cast yields an unqualified value with the same tag.
          if (*type || enum_parameter || !calls_ || !calls_->enum_tag || end_ - next < 3 ||
              region_.tokens[next + 1].kind != Tk::identifier)
            return failure_at(next, unsupported_body_int_cast_type);
          const auto tag = (*calls_->enum_tag)(next + 1);
          if (!tag) return failure_at(next + 1, unsupported_body_int_cast_type);
          next += 2;
          while (next < end_ && (region_.tokens[next].kind == Tk::kw_const ||
                                 region_.tokens[next].kind == Tk::kw_volatile)) ++next;
          if (next == end_ || region_.tokens[next].kind != Tk::r_paren)
            return failure_at(next, unsupported_body_int_cast_type);
          casts.push_back({pos_, next + 1, tag->underlying, tag->type});
          pos_ = next + 1;
          if (count == max_depth) return failure_at(begin, nested_too_deeply);
          continue;
        }
        if (!*type) return failure_at(pos_ + 1, unsupported_body_int_cast_type);
        auto destination = in_.canonical(**type);
        if (!pointer_declarator(in_, destination, std::span(region_.tokens).first(end_), next))
          return failure_at(next, unsupported_body_int_cast_type);
        const auto base = ast::builtin_of(in_, destination);
        // Only a whole equality operand may introduce a typed callback
        // null. A qualified alias or a general cast remains unsupported.
        // N3096 §§6.5.2.2, 6.5.4. Only the outermost explicit
        // cast can supply the nominal parameter. Reuse the ordinary
        // unary operand, conversion and source span below.
        if (enum_parameter && pos_ == begin) {
          if (!in_.same_type(ast::without_cv(destination), *enum_parameter))
            return failure_at(pos_ + 1, unsupported_body_int_cast_type);
        } else if (callback_pointer(destination) && record_operand_site_ == pos_ + 1) {
          if (ast::cv_of(destination) != ast::Cv::none || next != pos_ + 2 || end_ - next < 2 ||
              region_.tokens[next].kind != Tk::r_paren || region_.tokens[next + 1].kind != Tk::int_lit)
            return failure_at(pos_ + 1, unsupported_callback_null_cast);
        } else if (!(base && (ast::is_integral(*base) || *base == ast::Builtin::void_)) &&
                   !admitted_call_pointer(in_, destination))
          return failure_at(pos_ + 1, unsupported_body_int_cast_type);
        // The cast does not produce a qualified lvalue (N3096 §§6.3.2.1,
        // 6.5.4). Preserve pointee qualifiers and the written extent.
        destination = ast::without_cv(destination);
        if (next == end_ || region_.tokens[next].kind != Tk::r_paren) {
          if (next < end_ && (region_.tokens[next].kind == Tk::star || region_.tokens[next].kind == Tk::l_square))
            return failure_at(next, unsupported_body_int_cast_type);
          return failure_at(next, expected_close_paren);
        }
        casts.push_back({pos_, next + 1, destination});
        pos_ = next + 1;
      } else if (kind() == Tk::star || kind() == Tk::amp || kind() == Tk::kw___extension__ || step(kind()) ||
                 sema::arithmetic_prefix_operator(kind())) {
        ++pos_;
      } else {
        break;
      }
      if (count == max_depth) return failure_at(begin, IntExpressionProblem::nested_too_deeply);
    }
    u32 at = pos_;
    const bool saved = unevaluated_;
    unevaluated_ = saved || first_sizeof != end_;
    const auto void_cast_before = [&](u32 token) {
      return !casts.empty() && casts.back().operand == token && ast::is_void(in_, casts.back().type);
    };
    // N3096 §§6.5.1/6, 6.5.3.2. Only the name in &x or &((x))
    // designates the object directly. In &x[i], x itself is read.
    // Keep normal grouping, source locations and depth checks.
    const auto saved_site = record_operand_site_;
    const auto saved_name = address_name_;
    const auto saved_negation = negated_name_;
    // N3096 §§6.5.3.2, 6.5.16.1. Both sides of *out = *in read
    // the pointer slot and retain the qualified record designator.
    const bool record_designator = !constant_ && at == begin + 1 && region_.tokens[begin].kind == Tk::star &&
        kind() == Tk::identifier &&
        ((discarded_root_ == begin && at + 1 < end_ && region_.tokens[at + 1].kind == Tk::equal) ||
         (context == PostfixUse::copy_source &&
          (at + 1 == end_ || region_.tokens[at + 1].kind == Tk::comma ||
           (end_ - at == 2 && step(region_.tokens[at + 1].kind)))));
    if (record_designator) record_operand_site_ = at;
    // N3096 §§6.3.2.1, 6.3.2.2, 6.5.4. Discarding a pointer
    // reads its slot, without requiring a complete referent. Leave
    // readability and shadowing to ordinary operand lookup.
    if (void_cast_before(at)) {
      if (const auto name = direct_name(); name &&
          (name->after == end_ || region_.tokens[name->after].kind == Tk::comma ||
           region_.tokens[name->after].kind == Tk::r_paren))
        record_operand_site_ = name->token;
    }
    const bool addressing = at != begin && region_.tokens[at - 1].kind == Tk::amp;
    // N3096 §§6.5.1, 6.5.3.2. In &(p->d[i]) grouping preserves the
    // element lvalue. A nested index or arithmetic subexpression does
    // not inherit that address context.
    const auto saved_group = addressed_group_;
    if (addressing && kind() == Tk::l_paren) addressed_group_ = at;
    if (addressing && generic_controller_ && kind() == Tk::l_paren) address_name_ = at;
    if (addressing && resolve_ && !constant_) {
      // N3096 §§6.3.2.1, 6.5.3.2. &((p->n)) designates the field,
      // but still reads p. Never grant the receiver the exemption
      // for addressing an uninitialized local slot.
      if (const auto name = direct_name(NameUse::address)) {
        const auto next = name->after == end_ ? Tk::eof : region_.tokens[name->after].kind;
        if (next != Tk::l_square && next != Tk::l_paren && !step(next)) address_name_ = name->token;
        // N3096 §§6.5.2.2, 6.5.3.2. A whole &name operand may group
        // the name. Keep casts, offsets and postfix uses out of this path.
        // For &p[i] the address site remains the ampersand, as in
        // a call argument. It designates the element, never the slot p.
        if (saved_site == begin && at == begin + 1 && next != Tk::l_square &&
            (comparison_site_ == begin || next == Tk::comma || next == Tk::r_paren || next == Tk::eof))
          record_operand_site_ = name->token;
      }
    }
    // N3096 §6.5.3.3. Negating the parameter itself needs no record
    // layout. Negating its callback field still requires member lookup.
    // Postfix operators bind more tightly in both cases.
    if (!constant_ && at != begin && region_.tokens[at - 1].kind == Tk::exclaim) {
      if (const auto name = direct_name(NameUse::truth)) {
        const auto next = name->after == end_ ? Tk::eof : region_.tokens[name->after].kind;
        if (next != Tk::l_square && next != Tk::l_paren && next != Tk::arrow && next != Tk::period && !step(next))
          negated_name_ = record_operand_site_ = name->token;
      }
    }
    const auto primary_operand = [&] {
      // Only a whole local operand can designate an uninitialized
      // pointer slot. An arrow receiver still needs a readable value.
      if (slot_address == SlotAddress::local) return primary(depth, PrimaryUse::designate_slot);
      if (slot_address == SlotAddress::field) return field_path(depth, FieldUse::link);
      if (kind() == Tk::kw_sizeof || kind() == Tk::kw_alignof) return measure_type(depth, size_specs);
      if (addressing) return postfix(depth, PostfixUse::address);
      if (record_designator && context == PostfixUse::copy_source) return postfix(depth, context);
      // N3096 §§6.5.2.3, 6.5.9, 6.8.4.1. A grouped cast
      // can supply either scalar operand of the comparison.
      if (condition_projection_ && kind() == Tk::l_paren && end_ - pos_ > 1 &&
          region_.tokens[pos_ + 1].kind == Tk::l_paren) {
        if (auto field = record_cast_operand(depth, true)) return *field;
      }
      return postfix(depth, at != begin && step(region_.tokens[at - 1].kind)
                                ? PostfixUse::prefix_update : PostfixUse::ordinary);
    };
    const bool measured = at != begin && region_.tokens[at - 1].kind == Tk::kw_sizeof;
    // N3096 §§6.3.2.1, 6.5.3.4. Only a whole record name can be
    // measured without a read. Nested arithmetic still requires values.
    const auto saved_measurement = measured_name_;
    const auto saved_row = measured_row_;
    const auto saved_update = measured_update_;
    const auto saved_pointee = measured_pointee_;
    if (measured) {
      auto row = at;
      while (row < end_ && region_.tokens[row].kind == Tk::l_paren && row - at < max_depth) ++row;
      if (row + 1 < end_ && region_.tokens[row].kind == Tk::identifier && region_.tokens[row + 1].kind == Tk::l_square)
        measured_row_ = row;
      // N3096 §§6.2.1, 6.5.3.4. The declaration is visible in its
      // initializer. A fixed sizeof(*p) needs the pointee type alone.
      if (row + 2 < end_ && region_.tokens[row].kind == Tk::star &&
          region_.tokens[row + 1].kind == Tk::identifier && region_.tokens[row + 2].kind == Tk::r_paren)
        measured_pointee_ = row + 1;
      // Only grouping can separate the postfix update from the arrow.
      if (row + 1 < end_ && region_.tokens[row].kind == Tk::identifier && step(region_.tokens[row + 1].kind)) {
        auto after = row + 2;
        while (after < end_ && after - (row + 2) < row - at && region_.tokens[after].kind == Tk::r_paren) ++after;
        if (after < end_ && region_.tokens[after].kind == Tk::arrow) measured_update_ = row;
      }
      if (const auto name = direct_name()) {
        const auto next = name->after == end_ ? Tk::eof : region_.tokens[name->after].kind;
        if (next != Tk::l_square && next != Tk::l_paren && next != Tk::arrow && next != Tk::period && !step(next))
          measured_name_ = name->token;
      }
    }
    auto operand = measured ? with_void(VoidEnd::sizeof_operand, primary_operand)
                 : void_cast_before(at) ? with_void(VoidEnd::operand, primary_operand) : primary_operand();
    unevaluated_ = saved;
    measured_name_ = saved_measurement;
    measured_row_ = saved_row;
    measured_update_ = saved_update;
    measured_pointee_ = saved_pointee;
    address_name_ = saved_name;
    addressed_group_ = saved_group;
    negated_name_ = saved_negation;
    record_operand_site_ = saved_site;
    if (!operand && operand.error().token == at && addressing &&
        operand.error().problem == IntExpressionProblem::unresolved_identifier)
      return failure_at(operand.error().token, IntExpressionProblem::unsupported_address_operand);
    if (!operand) return operand;
    // Fold prefixes from the inside out without recursing per token. A
    // parenthesized operand has already consumed part of the depth budget.
    while (at != begin) {
      const u32 operand_at = at;
      const bool cast = !casts.empty() && casts.back().operand == at;
      at = cast ? casts.back().begin : at - 1;
      // N3096 §§6.5.3.4, 6.6. Only prefixes inside sizeof inherit its
      // unevaluated context. A cast around sizeof still applies to the result.
      const bool unevaluated = saved || at > first_sizeof;
      if (++depth > max_depth) return failure_at(at, IntExpressionProblem::nested_too_deeply);
      // Match the C++ parser's transparent grouping of the GNU marker.
      if (double_element(operand->type) && (cast || region_.tokens[at].kind != Tk::amp))
        return failure_at(at, IntExpressionProblem::unsupported_unary_operator);
      if (!cast && region_.tokens[at].kind == Tk::kw___extension__) {
        operand = grouped(*operand, at, 1, ast::GroupingForm::parenthesized);
        continue;
      }
      if (!cast && step(region_.tokens[at].kind)) {
        operand = update(*operand, at, at, true, unevaluated);
        if (!operand) return operand;
        continue;
      }
      // A nonzero token identifies the field designator. A C
      // assignment keeps only its width for later promotions.
      if (!cast && operand->bit_width && operand->bit_token &&
          (region_.tokens[at].kind == Tk::amp || region_.tokens[at].kind == Tk::kw_sizeof))
        return Expression(std::unexpect, operand->bit_token, IntExpressionProblem::invalid_bit_field_operand,
                          std::nullopt, std::nullopt, operand->member_declaration);
      if (!cast && region_.tokens[at].kind == Tk::amp) {
        // N3096 §6.5.3.2/1,3. Keep the qualified lvalue under &. Shared
        // address lowering of *p returns p, so neither &*p nor &a[i]
        // accesses storage, even for null p or a one-past subscript.
        *operand = before_decay(*operand);
        const auto object = sema::Types(in_, target_).rec(operand->type);
        const bool fixed = object.kind == sema::TypeKind::array && object.bound_value != ast::ConstId::none;
        const bool record = (saved_site == at || ast::kind_of(operand->node) == ast::Nodes::index_of<ast::DeclRef>()) &&
                            in_.types.is<ast::TClass>(in_.canonical(operand->type));
        // N3096 §§6.5.1.1, 6.5.3.2. A pointer to a volatile integer
        // member can select an association without reading its value.
        const bool inspect_member = generic_controller_ && operand->member_declaration &&
                                    admitted_integer_value(in_, ast::without_cv(operand->type));
        const bool allowed = slot_address != SlotAddress::none ? record_pointer(in_, operand->type)
            : inspect_member || fixed || record || double_element(operand->type) || (in_.types.is<ast::TEnum>(ast::without_cv(operand->type)) &&
                                    generic_identity(ast::without_cv(operand->type))) ||
              (admitted_scalar_object(in_, operand->type) &&
                                  pointer_depth(in_, operand->type) < max_pointer_depth);
        if (operand->category != ast::ValueCategory::lvalue || !allowed)
          return failure_at(operand_at, IntExpressionProblem::unsupported_address_operand);
        const auto type = ast::pointer_to(in_, operand->type);
        const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
        const ast::Unary address{info, ast::UnaryOp::address_of, {operand->node, operand_at - at}};
        operand = IntExpression{builder_.add(address, pos_ - at), type};
        continue;
      }
      if (cast && ast::is_void(in_, casts.back().type)) {
        // N3096 §§6.3.2.2, 6.5.4. Argument separators never discard a value.
        const auto type = casts.back().type;
        casts.pop_back();
        if ((constant_ && !unevaluated) || (!void_cast_before(at) && !void_operand(at)))
          return failure_at(at + 1, IntExpressionProblem::unsupported_body_int_cast_type);
        const auto node = scalar_conversion(builder_, *operand, type, ast::ConversionKind::to_void, operand_at - at);
        operand = IntExpression{node, type};
        continue;
      }
      if (cast && ast::is_pointer(in_, casts.back().type)) {
        if (constant_ && !unevaluated && !(generic_controller_ && record_pointer(in_, casts.back().type)))
          return failure_at(at, IntExpressionProblem::unsupported_body_int_cast_type);
        const auto type = casts.back().type;
        casts.pop_back();
        // Both drafts §§6.3.2.3, 6.5.4. An explicit cast may drop pointee
        // qualifiers. Only integer constant zero cast to unqualified void *
        // remains a null pointer constant for a subsequent conversion.
        if (ast::is_pointer(in_, operand->type)) {
          const auto to = ast::pointee_of(in_, type);
          if (matching_pointees(ast::pointee_of(in_, operand->type), to)) {
            operand = IntExpression{convert_pointer(*operand, type, operand_at - at), type};
          } else {
            // N3096 §§6.3.2.3/7, 6.5/7. A character pointer can inspect
            // the object representation starting at its lowest address.
            // Only an explicit cast permits this change of access type.
            const auto character = ast::builtin_of(in_, to);
            if (callback_pointer(operand->type) || !character || !sema::ordinary_string_element(*character))
              return failure_at(operand_at, IntExpressionProblem::unsupported_body_int_cast_type);
            const auto node = scalar_conversion(builder_, *operand, type, ast::ConversionKind::reinterpret,
                                                operand_at - at);
            operand = IntExpression{node, type};
          }
        } else if (auto converted = null_pointer(*operand, type, operand_at - at)) {
          if (admitted_integer_value(in_, operand->type) &&
              ast::pointee_of(in_, type) == ast::builtin(in_, ast::Builtin::void_))
            converted->constant_token = at;
          operand = *converted;
        } else if (operand->constant_token) {
          return failure_at(*operand->constant_token, callback_pointer(type)
              ? IntExpressionProblem::nonzero_callback_null_cast : IntExpressionProblem::nonzero_null_pointer_cast);
        } else {
          return failure_at(operand_at, IntExpressionProblem::unsupported_body_int_cast_type);
        }
        continue;
      }
      const bool boolean_cast = cast && boolean_destination(casts.back().type);
      if (is_nullptr(*operand) && !boolean_cast && region_.tokens[at].kind != Tk::exclaim)
        return failure_at(*operand->constant_token, IntExpressionProblem::unsupported_literal_type);
      if (!cast && region_.tokens[at].kind == Tk::kw_sizeof) {
        auto type = operand->array_type.value_or(operand->type);
        // GCC sizes a restricted assignment result in the smallest
        // supported integer container. No store occurs inside sizeof.
        if (operand->bit_width && calls_ && calls_->compatibility == ast::Compatibility::gcc) {
          for (const auto candidate : {ast::Builtin::unsigned_char, ast::Builtin::unsigned_short, ast::Builtin::unsigned_int}) {
            if (ast::width_of(target_, candidate) < operand->bit_width) continue;
            type = ast::builtin(in_, candidate);
            break;
          }
        }
        operand = measure_value(type, at, operand_at);
        if (!operand) return operand;
        continue;
      }
      const bool pointer = ast::is_pointer(in_, operand->type);
      if (!cast && region_.tokens[at].kind == Tk::star) {
        if (!pointer || callback_pointer(operand->type) || ast::is_void(in_, ast::pointee_of(in_, operand->type)))
          return failure_at(operand_at, IntExpressionProblem::unsupported_identifier_operand);
        // Only (*p).field and whole-object copy operands consume
        // a record lvalue here. Keep it out of scalar conversions.
        if (record_pointer(in_, operand->type) && !record_designator &&
            !(saved_pointee == operand_at && at + 1 == operand_at) &&
            !(saved_site == operand_at && at == begin && kind() == Tk::r_paren &&
              pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind == Tk::period))
          return failure_at(operand_at, IntExpressionProblem::unsupported_identifier_operand);
        operand = dereference(*operand, at, operand_at - at);
        continue;
      }
      if (pointer && !boolean_cast && region_.tokens[at].kind != Tk::exclaim)
        return failure_at(operand_at, cast ? IntExpressionProblem::unsupported_body_int_cast_type
                                           : IntExpressionProblem::unsupported_identifier_operand);
      if (cast) {
        const auto type = casts.back().type;
        const auto enumeration = casts.back().enumeration;
        casts.pop_back();
        if (enumeration && !admitted_integer_value(in_, ast::without_cv(operand->type)))
          return failure_at(operand_at, IntExpressionProblem::unsupported_body_int_cast_type);
        if (enumeration && boolean_cast && calls_->compatibility == ast::Compatibility::clang) {
          // #3840. Clang 23.1.6 tests bit zero for integer conversions
          // to a bool-backed C enum. Read a volatile source only once.
          const auto integer = promote(*operand);
          const auto read = convert_int_expression(builder_, *operand, integer);
          const ast::ExprInfo info{integer, ast::ValueCategory::prvalue, 0};
          const auto one = builder_.add(ast::Literal{info, ast::int_value(in_, target_, integer, 1)}, 1);
          const auto mask = ast::Binary{info, ast::BinaryOp::bit_and, {read, 0}, {one, 0}};
          operand = IntExpression{builder_.add(mask, pos_ - operand_at), integer};
        }
        // N3096 §§6.3.1.2–3. Test bool in the full source width. Signed
        // narrowing uses the same low-bit policy as return conversion.
        const auto conversion = boolean_cast ? ast::ConversionKind::boolean : ast::ConversionKind::integral;
        const auto node = scalar_conversion(builder_, *operand, type, conversion, operand_at - at);
        operand = IntExpression{node, type};
        if (enumeration) {
          if (!constant_) {
            const auto nominal = convert_int_expression(builder_, *operand, *enumeration);
            operand = integer_object_value({nominal, *enumeration}, type);
          }
          operand->nominal_enum = *enumeration;
        }
        continue;
      }
      const auto op = *sema::arithmetic_prefix_operator(region_.tokens[at].kind);
      const bool logical = op == ast::UnaryOp::not_;
      const auto type = logical ? ast::builtin(in_, ast::Builtin::bool_)
                                : promote(*operand);
      const auto value = logical ? scalar_truth_value(builder_, *operand, type)
                                 : convert_int_expression(builder_, *operand, type);
      const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
      const auto node = builder_.add(ast::Unary{info, op, {value, 1}}, pos_ - at);
      operand = logical ? predicate_result(node, type) : IntExpression{node, type};
    }
    return operand;
  }

  ast::QualType promote(const IntExpression& value) {
    return ast::promoted(in_, target_, value.type, value.bit_width);
  }

  // N3096 §§6.3.1.8, 6.5.7. Binary and compound operators apply the
  // same conversions. Shift counts promote independently of the left.
  std::pair<ast::QualType, ast::QualType> arithmetic_types(const IntExpression& lhs, const IntExpression& rhs, bool shift) {
    const auto left = promote(lhs);
    const auto right = promote(rhs);
    if (shift) return {left, right};
    const auto common = *ast::usual_arithmetic(in_, target_, left, right);
    return {common, common};
  }

  // N3096 §§6.3.2.1, 6.5.16.1. Discard only the pointer
  // object's qualifiers. Its adjusted function type must still match.
  Expression callback_value(IntExpression object, ast::QualType destination, u32 token,
                            std::optional<u32> declaration) {
    if (!in_.same_type(ast::without_cv(object.type), ast::without_cv(destination)))
      return Expression(std::unexpect, token, IntExpressionProblem::incompatible_callback_assignment_value,
                        std::nullopt, std::nullopt, declaration);
    return pointer_value(object);
  }

  // #4027. The two prototypes already carry adjusted parameter types.
  // Require exact identity before decay. A null pointer constant
  // has no designator and takes the ordinary null conversion instead.
  Expression callback_designator(ast::QualType destination, std::optional<u32> declaration = {}) {
    const bool address = kind() == Tk::amp;
    if (address) ++pos_;
    using enum IntExpressionProblem;
    const auto name = in_.names.intern(region_.name(region_.tokens[pos_]));
    if (!address) {
      if (const auto parameter = callback_slot(name))
        return callback_value(*parameter, destination, pos_++, declaration);
    }
    const auto decl = visible_function(name);
    if (!decl) {
      if (address) return failure(unsupported_callback_assignment_value);
      // A lone enumerator follows the same null conversion as a
      // parenthesized integer constant expression (N3096 §6.3.2.3).
      const auto at = pos_;
      if (auto value = enumerator(name)) {
        if (!*value) return std::move(*value);
        return pointer_store_value(**value, destination, at);
      }
      return failure(unsupported_callback_assignment_value);
    }
    const auto type = in_.canonical((*decl)->type);
    if (in_.types.get<ast::TFunction>(type).linkage != ast::LangLinkage::c ||
        !in_.same_type(type, ast::pointee_of(in_, destination)))
      return Expression(std::unexpect, pos_, incompatible_callback_assignment_value,
                        std::nullopt, std::nullopt, declaration);
    const auto token = pos_++;
    return IntExpression{function_pointer_value(name, **decl, token, token, address), destination};
  }

  enum class CopyUse { initialization, assignment, argument, result };

  // N3096 §§6.2.1/7, 6.3.2.1, 6.5.16.1, 6.7.10/14. Only a
  // compatible copy can consume a local, linked or indexed record.
  // A slot without a declaration already hides any outer binding.
  Expression structure_value(ast::QualType type, u32& depth, CopyUse use) {
    using enum IntExpressionProblem;
    const auto rhs = pos_;
    const bool assignment = use == CopyUse::assignment;
    const bool argument = use == CopyUse::argument;
    const bool result = use == CopyUse::result;
    const auto mismatch = result ? unsupported_structure_return_operand
                         : assignment ? incompatible_structure_source : incompatible_structure_initializer;
    // N3096 §§6.5.16.1 and 6.7.10. A call produces a value directly.
    // Only a designated source below requires an lvalue conversion.
    if (kind() == Tk::identifier && pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind == Tk::l_paren) {
      // N3096 §6.5.2.2. A record argument can itself be a call.
      // Bound this recursive edge and leave delimiters to the outer call.
      auto value = bounded_expression([&] { return call(depth, {rhs, rhs + 1}, {.record_value = true}); });
      if (value && (!in_.same_type(value->type, type) ||
                    (!argument && kind() != Tk::eof && !(assignment && kind() == Tk::comma))))
        return failure_at(rhs, mismatch);
      return value;
    }
    const auto designator = [&]() -> Expression {
      // N3096 §§6.3.2.1, 6.5.2.2, 6.5.16.1. Check literal
      // identity and load the lvalue just like a named source.
      if (kind() == Tk::l_paren)
        if (const auto brace = compound_literal_brace(region_, pos_, end_))
          return compound_literal(depth, *brace, true);
      if (kind() == Tk::identifier && calls_->find_slot &&
          (pos_ + 1 == end_ || region_.tokens[pos_ + 1].kind == Tk::comma ||
           (argument && region_.tokens[pos_ + 1].kind == Tk::r_paren))) {
        const auto name = in_.names.intern(region_.name(region_.tokens[pos_]));
        const auto slot = (*calls_->find_slot)(name);
        if (slot) {
          if (*slot >= calls_->locals.size()) return failure(mismatch);
          const auto& local = calls_->locals[*slot];
          if (!bound_record_object(in_, local)) return failure(mismatch);
          ++pos_;
          depth = 1;
          return int_local_designator(builder_, local.type, *slot);
        }
        // N3096 §§6.2.1, 6.3.2.1. A visible linked object denotes
        // its current storage, including after a block extern. Keep
        // the qualified lvalue for the common read below.
        if (!calls_->lookup_object || !calls_->lookup_member) return failure(mismatch);
        const auto object = (*calls_->lookup_object)(name);
        if (!object || object->entity == ast::EntityId::none ||
            !in_.types.is<ast::TClass>(in_.canonical(object->info.type)))
          return failure(mismatch);
        ++pos_;
        depth = 1;
        return IntExpression{builder_.add(*object, 1), object->info.type, object->info.category};
      }
      if (argument || result) return failure(mismatch);
      if (kind() == Tk::star)
        return unary(depth, SlotAddress::none, std::nullopt, PostfixUse::copy_source);
      return postfix(depth, PostfixUse::copy_source);
    };
    const auto source = designator();
    if (!source) return source;
    const auto from = in_.canonical(source->type);
    if (source->category != ast::ValueCategory::lvalue ||
        (!argument && kind() != Tk::eof && !(assignment && kind() == Tk::comma)))
      return failure_at(rhs, mismatch);
    // Linked and embedded sources need the same complete layout and
    // recursive volatile-member check before reading their value.
    if (ast::kind_of(source->node) == ast::Nodes::index_of<ast::Member>() ||
        ast::kind_of(source->node) == ast::Nodes::index_of<ast::DeclRef>()) {
      const auto* limits = calls_->lookup_member->complete_record(from, true);
      if (!limits) return failure_at(rhs, mismatch);
      if (limits->volatile_member)
        return Expression(std::unexpect, rhs, assignment ? unsupported_volatile_structure_copy
                                                         : unsupported_volatile_structure_initializer,
                          std::nullopt, std::nullopt, limits->volatile_member);
    }
    if (!same_unqualified(from, type)) {
      if (argument || result || !calls_ || !calls_->lookup_member) return failure_at(rhs, mismatch);
      const auto match = calls_->lookup_member->compare(from, type);
      if (match == RecordMatch::unsupported) return failure_at(rhs, unsupported_record_compatibility);
      if (match != RecordMatch::compatible) return failure_at(rhs, mismatch);
    }
    if (sema::Types::is_volatile(from))
      return failure_at(rhs, assignment ? unsupported_volatile_structure_copy : unsupported_volatile_structure_initializer);
    if (++depth > max_depth) return failure_at(rhs, nested_too_deeply);
    // The read retains the source identity. The destination already
    // carries its own nominal type on the initializer or assignment.
    const auto value_type = ast::without_cv(from);
    const auto read = ast::builtin_conversion(source->node, ast::ConversionKind::lvalue_to_rvalue, value_type);
    return IntExpression{builder_.add(read, pos_ - rhs), value_type};
  }

  // A discarded whole-object assignment additionally requires a
  // modifiable destination. Preserve the single unsequenced store.
  Expression structure_copy(IntExpression destination, u32 begin, u32& depth) {
    using enum IntExpressionProblem;
    const auto type = in_.canonical(destination.type);
    // A compatible union assignment copies the whole representation.
    const auto* limits = calls_->lookup_member->complete_record(type, true);
    if (!limits) return failure_at(begin, incomplete_structure_destination);
    // N3096 §§6.5.16.1, 6.7.2.1/20. A flexible member contributes
    // alignment but no elements to sizeof. The ordinary record store
    // copies that fixed extent, including any trailing padding.
    if (sema::Types::is_const(type) || limits->const_member)
      return Expression(std::unexpect, pos_, unmodifiable_structure_destination, std::nullopt,
                        std::nullopt, limits->const_member);
    if (sema::Types::is_volatile(type) || limits->volatile_member)
      return Expression(std::unexpect, pos_, unsupported_volatile_structure_copy, std::nullopt,
                        std::nullopt, limits->volatile_member);
    const auto op = pos_++;
    const auto rhs = pos_;
    u32 right_depth = 0;
    const auto source = structure_value(type, right_depth, CopyUse::assignment);
    if (!source) return source;
    depth = 1 + std::max(depth, right_depth);
    if (depth > max_depth) return failure_at(op, nested_too_deeply);
    const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
    const ast::ScalarAssign copy{info, {destination.node, 0}, {source->node, rhs - begin}, ast::AssignOp::trivial_class_copy};
    ++effects_;
    return IntExpression{builder_.add(copy, pos_ - begin), type};
  }

  // Distinguish an ordinary pointer link from a call before choosing
  // the first-store path. The normal postfix parser checks the callee.
  bool named_call_start(u32 at) const {
    const auto& tokens = region_.tokens;
    if (at >= end_ || tokens[at].kind != Tk::identifier || end_ - at < 2) return false;
    if (tokens[at + 1].kind == Tk::l_paren) return true;
    return end_ - at >= 4 && (tokens[at + 1].kind == Tk::arrow || tokens[at + 1].kind == Tk::period) &&
           tokens[at + 2].kind == Tk::identifier && tokens[at + 3].kind == Tk::l_paren;
  }

  // Probe a type-name on a separate cursor for arguments. Ordinary
  // parenthesized expressions and hidden typedefs retain their grammar.
  std::optional<ast::QualType> record_cast_type(u32& cursor) {
    const auto token = [&] { return cursor < end_ ? region_.tokens[cursor].kind : Tk::eof; };
    if (token() != Tk::l_paren) return std::nullopt;
    ++cursor;
    BuiltinSpecifiers specs;
    type_specifiers(specs, cursor);
    const auto type = specs.resolve(in_);
    if (!type) return std::nullopt;
    const auto base = type_name_base(specs, cursor, *type);
    if (!base) return std::nullopt;
    auto cast = in_.canonical(*base);
    if (!pointer_declarator(in_, cast, std::span(region_.tokens).first(end_), cursor) ||
        token() != Tk::r_paren || !record_pointer(in_, cast))
      return std::nullopt;
    ++cursor;
    return in_.canonical(cast);
  }

  // N3096 §§6.3.2.3/7, 6.5.2.2–3, 6.5.4. Recover a typed pointer
  // from a parameter field. A cast supplies neither storage nor a
  // guarantee that the referenced object can be accessed as that type.
  Expression record_cast_argument(u32& depth) {
    const bool project = end_ - pos_ > 1 && region_.tokens[pos_ + 1].kind == Tk::l_paren;
    auto result = record_cast_operand(depth, project);
    if (!result) return assignment(depth);
    if (*result && kind() != Tk::comma && kind() != Tk::r_paren)
      return failure(IntExpressionProblem::unsupported_identifier_operand);
    return *result;
  }

  // A failed type probe leaves ordinary grouped expressions untouched.
  std::optional<Expression> record_cast_operand(u32& depth, bool project) {
    using enum IntExpressionProblem;
    const auto start = pos_;
    const auto cast_at = start + project;
    auto operand = cast_at;
    const auto cast = record_cast_type(operand);
    if (!cast || end_ - operand < 3 || region_.tokens[operand].kind != Tk::identifier ||
        region_.tokens[operand + 1].kind != Tk::arrow)
      return std::nullopt;
    if (!calls_->find_slot) return failure_at(operand, unsupported_link_value_base);
    const auto name = in_.names.intern(region_.name(region_.tokens[operand]));
    const auto slot = (*calls_->find_slot)(name);
    if (!slot || *slot >= calls_->locals.size() || !(calls_->locals[*slot].flags & sema::local_flag::parameter))
      return failure_at(operand, unsupported_link_value_base);
    pos_ = operand;
    auto source = field_path(depth, FieldUse::link_value);
    if (!source) return source;
    if (pos_ != operand + 3 || !record_pointer(in_, source->type) ||
        !preserves_cv(ast::pointee_of(in_, source->type), ast::pointee_of(in_, *cast)))
      return Expression(std::unexpect, operand + 2, unsupported_link_value_type,
                        std::nullopt, std::nullopt, source->member_declaration);
    const auto type = ast::without_cv(*cast);
    const auto value = pointer_value(*source);
    const auto node = scalar_conversion(builder_, value, type, ast::ConversionKind::reinterpret, operand - cast_at);
    IntExpression result{node, type};
    if (++depth > max_depth) return failure_at(cast_at, nested_too_deeply);
    if (project) {
      if (kind() != Tk::r_paren) return failure(unsupported_scalar_member_base);
      ++pos_;
      if (kind() != Tk::arrow) return failure(unsupported_scalar_member_base);
      if (++depth > max_depth) return failure_at(start, nested_too_deeply);
      auto receiver = grouped(result, start, 1, ast::GroupingForm::parenthesized);
      auto field = field_member(receiver, start, depth, FieldUse::scalar);
      if (!field) return field;
      if (!admitted_integer_value(in_, field->type)) return failure_at(pos_ - 1, unsupported_scalar_member_type);
      result = *field;
    }
    return result;
  }

  // N3096 §§6.3.2.3, 6.5.4, 6.5.16.1. Both spellings use the shared
  // pointer conversion. An explicit cast also contributes its token span.
  Expression converted_record_store(ast::QualType destination, u32& depth, bool member) {
    using enum IntExpressionProblem;
    const auto start = pos_;
    // N3096 §§6.2.4, 6.5.2.5, 6.5.3.2. The literal outlives
    // this first store. Form its address as for a pointer argument,
    // then check the complete RHS before publishing the slot write.
    if (!member && kind() == Tk::amp && compound_literal_brace(region_, pos_ + 1, end_)) {
      const auto saved = std::exchange(record_operand_site_, start);
      const auto address = unary(depth);
      record_operand_site_ = saved;
      if (!address) return address;
      if (pos_ != end_) return failure(record_store_value);
      return pointer_store_value(*address, destination, start);
    }
    if (kind() == Tk::l_paren) {
      const auto type_at = pos_ + 1;
      const auto cast = record_cast_type(pos_);
      if (!cast) return failure_at(type_at, record_store_cast);
      if (*cast != in_.canonical(destination))
        return failure_at(type_at, member ? record_member_cast_type : record_store_type);
      // N3096 §§6.3.2.3/7, 6.5.4. Interpret an explicitly cast
      // opaque field exactly as in a fixed argument. Require the
      // complete initializer or RHS before publishing a first store.
      if (!member && end_ - pos_ == 3 && region_.tokens[pos_ + 1].kind == Tk::arrow) {
        pos_ = start;
        auto field = record_cast_operand(depth, false);
        if (!field || (*field && pos_ != end_)) return failure_at(start, record_store_value);
        return *field;
      }
    }
    const auto operand = pos_;
    if (member) {
      // N3096 §6.3.2.3/7. Convert the pointer value only. Neither the
      // cast nor the store accesses an object through the destination type.
      const auto& assigned = calls_->pointer_store->assigned;
      if (!assigned || !calls_->find_slot || kind() != Tk::identifier || pos_ + 1 != end_)
        return failure(record_member_cast_source);
      const auto name = in_.names.intern(region_.name(region_.tokens[pos_]));
      const auto slot = (*calls_->find_slot)(name);
      if (!slot || *slot >= calls_->locals.size() || !(*assigned)(*slot))
        return failure(record_member_cast_source);
      const auto type = calls_->locals[*slot].type;
      if (!record_pointer(in_, type) ||
          !preserves_cv(ast::pointee_of(in_, type), ast::pointee_of(in_, destination)))
        return failure(record_member_cast_source);
      ++pos_;
      const auto source = pointer_value(int_local_designator(builder_, type, *slot));
      const auto node = scalar_conversion(builder_, source, destination, ast::ConversionKind::reinterpret,
                                          operand - start);
      return IntExpression{node, destination};
    }
    if (kind() != Tk::identifier) return failure(record_store_value);
    // N3096 §§6.3.2.3, 6.5.4. Recover a typed pointer from a
    // callback context. The cast converts a pointer, never the object.
    if (start != operand && operand + 1 == end_ && calls_->find_slot) {
      const auto name = in_.names.intern(region_.name(region_.tokens[operand]));
      const auto slot = (*calls_->find_slot)(name);
      if (!slot || *slot >= calls_->locals.size()) return failure(record_store_value);
      const auto& local = calls_->locals[*slot];
      if (!(local.flags & sema::local_flag::parameter) || sema::Types::is_volatile(local.type) ||
          !context_pointer(local.type)) return failure(record_store_value);
      ++pos_;
      const auto source = pointer_value(int_local_designator(builder_, local.type, *slot));
      return IntExpression{convert_pointer(source, destination, operand - start), destination};
    }
    const auto before = effects_;
    if (start == operand) record_result_site_ = operand;
    auto value = postfix(depth);
    record_result_site_.reset();
    if (!value) return value;
    if (!value->direct_call() || effects_ != before + 1 || pos_ != end_)
      return failure_at(start, record_store_value);
    if (record_pointer(in_, value->type)) return pointer_store_value(*value, destination, start);
    if (!void_pointer_result(in_, value->type)) return failure_at(start, record_store_value);
    return IntExpression{convert_pointer(*value, destination, operand - start), destination};
  }

  // Distinct names establish disjoint destinations only for direct
  // fields of a structure. A promoted name can hide a union arm.
  bool direct_struct_field(ast::NodeId id) const {
    const auto field = builder_.get<ast::Member>(id);
    if (!field.arrow || ast::kind_of(field.object.id) != ast::Nodes::index_of<ast::ImplicitConversion>())
      return false;
    const auto pointer = builder_.get<ast::ImplicitConversion>(field.object.id).info.type;
    return calls_ && calls_->lookup_member && record_pointer(in_, pointer) &&
           calls_->lookup_member->complete(ast::pointee_of(in_, pointer));
  }

  void note_pointer_store(u32 slot) {
    const auto& store = *calls_->pointer_store;
    auto& written = *store.written;
    written.resize(calls_->locals.size());
    written[slot].written = true;
    if (slot >= store.first_local && store.unconditional_at)
      written[slot].unconditional_at = store.unconditional_at;
  }

  // N3096 §6.5.16, N3220 §6.5.17. Parse the right-associative chain
  // iteratively. Each store consumes the converted result of the inner
  // assignment, including when the outermost result is discarded.
  Expression assignment(u32& depth) {
    bool converted_record = false;
    using enum IntExpressionProblem;
    using A = ast::AssignOp;
    struct Destination {
      IntExpression object;
      A op;
      u32 start, operator_at, depth;
    };
    std::vector<Destination> stores;
    bool chained_fields = false;
    u32 start = pos_;
    // Only the leftmost designator can be the destination here.
    // In a + p->field = x the field still undergoes an ordinary read.
    const auto outer_site = std::exchange(assignment_site_, start);
    auto value = expression(depth);
    assignment_site_ = outer_site;
    while (value) {
      const auto written = sema::assignment_operator(kind());
      if (!written) break;
      const auto op = sema::Sema::assignment_node_operator(*written);
      const auto type = value->type;
      if (discarded_root_ == start && op == A::assign && value->category == ast::ValueCategory::lvalue &&
          in_.types.is<ast::TClass>(in_.canonical(type)) && calls_ && calls_->lookup_member)
        return structure_copy(*value, start, depth);
      const bool offset = op != A::assign && ast::is_pointer(in_, type);
      const bool member = ast::kind_of(value->node) == ast::Nodes::index_of<ast::Member>();
      // N3096 §6.5.16. A checked enum field can supply the value
      // after conversion to its nominal type, including in a return.
      const bool enum_field = member && in_.types.is<ast::TEnum>(type);
      // N3096 §§6.5.9, 6.5.16. Compare the converted pointer result
      // directly. ScalarAssign already evaluates and stores it once.
      const bool buffer_field = condition_projection_ && member && integer_pointer_field(type);
      const bool bit_field = member && value->bit_width != 0;
      const bool simple = (discarded_root_ == start || enum_field || bit_field || buffer_field) && op == A::assign &&
                          value->category == ast::ValueCategory::lvalue && ast::cv_of(type) == ast::Cv::none;
      const bool double_store = simple && double_element(type);
      // field_member already checked the direct volatile int store.
      // Keep its qualified lvalue until ScalarAssign emits the write.
      const bool volatile_store = discarded_root_ == start && op == A::assign &&
                                  sema::Types::is_volatile(type) && modifiable_scalar(in_, *value);
      const bool field_store = member && (simple || chained_fields || volatile_store);
      // Both lookups checked the compatible integer type. Keep the
      // nominal enum on the lvalue and the result (N3096 §6.5.16).
      const bool local = ast::kind_of(value->node) == ast::Nodes::index_of<ast::LocalRef>();
      const bool global = ast::kind_of(value->node) == ast::Nodes::index_of<ast::DeclRef>();
      const bool enum_store = simple && in_.types.is<ast::TEnum>(type);
      const bool enum_pointer_store = simple && global && enum_pointee(in_, type);
      const bool callback_store = callback_pointer(type) &&
                                  (field_store || (simple && (local || global || dereferenced_slot(*value))));
      const bool link_store = simple && record_pointer(in_, type) &&
                              (member || local || global || dereferenced_slot(*value));
      // N3096 §6.5.16.2. Pass a single field designator to ScalarAssign.
      // Its usual arithmetic conversions and store also apply to members.
      const bool field_compound = op != A::assign &&
          (type == ast::builtin(in_, ast::Builtin::int_) ||
           (member && ast::cv_of(type) == ast::Cv::none &&
            (admitted_integer_value(in_, type) || pointer_field_step(type, start, kind()))));
      if ((value->member_declaration && !field_store && !field_compound) ||
          (!callback_store && !link_store && !enum_store && !enum_pointer_store && !double_store &&
           !modifiable_scalar(in_, *value)) ||
          (offset && ast::is_void(in_, ast::pointee_of(in_, type))))
        return std::unexpected(IntExpressionError{pos_, invalid_assignment_target, std::nullopt, start});
      if (offset && op != A::add && op != A::sub) return failure(invalid_pointer_compound);
      if (stores.size() == max_depth) return failure_at(stores.front().operator_at, nested_too_deeply);
      stores.push_back({*value, op, start, pos_, depth});
      start = ++pos_;
      if (double_store) {
        depth = 1;
        value = kind() == Tk::float_lit ? double_literal() : expression(depth);
        if (!value) return value;
        if ((!admitted_integer_object(in_, value->type) && !double_element(value->type)) || pos_ != end_)
          return failure_at(start, unsupported_identifier_operand);
        break;
      }
      if (callback_store) {
        // N3096 §§6.3.2.3, 6.5.16.1. Check the whole operand before
        // converting it to the precise destination function pointer.
        // Object-pointer conversions do not apply to a function pointer.
        if (kind() == Tk::kw_nullptr || kind() == Tk::int_lit || kind() == Tk::l_paren) {
          value = expression(depth);
          if (!value) return value;
          const auto converted = null_pointer(*value, ast::without_cv(type));
          if (!converted) return failure_at(start, unsupported_callback_assignment_value);
          value = *converted;
          ++depth;
          break;
        }
        // #4830. Resolve the source as a read even when both
        // designators name the same slot. Only ScalarAssign stores.
        if (kind() == Tk::identifier && end_ - pos_ >= 3 && region_.tokens[pos_ + 1].kind == Tk::arrow) {
          const auto source = field_path(depth, FieldUse::callback);
          if (!source) return source;
          if (pos_ < end_ && kind() != Tk::comma) return failure(unsupported_callback_assignment_value);
          value = callback_value(*source, type, pos_ - 1, value->member_declaration);
          ++depth;
          break;
        }
        const auto name = pos_ + unsigned(kind() == Tk::amp);
        if (name >= end_ || region_.tokens[name].kind != Tk::identifier ||
            (name + 1 < end_ && region_.tokens[name + 1].kind != Tk::comma))
          return failure(unsupported_callback_assignment_value);
        depth = name == pos_ ? 1 : 2;
        value = callback_designator(type, value->member_declaration);
        break;
      }
      // Leave grouped operands and null constants to ordinary expression
      // analysis. Recognize a tag or the (Alias *) spelling here.
      const bool member_cast = link_store && member && calls_ && calls_->pointer_store &&
          kind() == Tk::l_paren && end_ - pos_ >= 5 &&
          (region_.tokens[pos_ + 1].kind == Tk::kw_struct ||
           region_.tokens[pos_ + 1].kind == Tk::kw_const || region_.tokens[pos_ + 1].kind == Tk::kw_volatile ||
           (region_.tokens[pos_ + 1].kind == Tk::identifier && region_.tokens[pos_ + 2].kind == Tk::star));
      // N3096 §§6.3.2.3, 6.5.16.1. A global uses the same call
      // conversion. Only the first store to an automatic updates the
      // definite-assignment facts for local slots.
      const bool global_call = global && named_call_start(pos_);
      if (link_store && (first_store_slot_ || member_cast || global_call) && discarded_root_ == stores.back().start) {
        depth = 0;
        value = converted_record_store(type, depth, member_cast);
        if (!value) return value;
        converted_record = true;
        if (first_store_slot_ && !member_cast && !global_call) note_pointer_store(*first_store_slot_);
        break;
      }
      if (link_store && local && named_call_start(pos_))
        return failure_at(stores.back().start, record_store_target);
      if (link_store && link_start()) {
        depth = 0;
        value = link_value(depth, FieldUse::link);
        if (value && kind() != Tk::eof && kind() != Tk::comma) return failure(unsupported_pointer_assignment);
        break;
      }
      if (kind() == Tk::comma || kind() == Tk::eof) return failure(expected_expression);
      depth = 0;
      // N3096 §§6.5.16, 6.5.16.1 example 2. Keep the inner store
      // as an expression so the next conversion sees the stored value.
      // Admit only direct fields of one non-union object after a
      // possible prefix of ordinary local integer destinations.
      if (end_ - start >= 4 && kind() == Tk::identifier && region_.tokens[start + 1].kind == Tk::arrow &&
          region_.tokens[start + 2].kind == Tk::identifier && region_.tokens[start + 3].kind == Tk::equal) {
        if (discarded_root_ != stores.front().start) return failure(unsupported_member_chain);
        if (member) {
          const auto& outer = stores.back();
          if (outer.op != A::assign || outer.operator_at != outer.start + 3 ||
              region_.tokens[outer.start].kind != Tk::identifier || region_.tokens[outer.start + 1].kind != Tk::arrow ||
              region_.name(region_.tokens[outer.start]) != region_.name(region_.tokens[start]))
            return failure(unsupported_member_chain);
          if (!admitted_integer_value(in_, type)) return failure_at(outer.start + 2, unsupported_member_chain);
          // N3096 §§6.5/2, 6.5.16. Check the whole run, including
          // nonadjacent repeats. Each arrow has the same base and
          // each additional assignment adds one level of AST depth.
          if (stores.size() >= max_depth) return failure(nested_too_deeply);
          const auto field = region_.name(region_.tokens[start + 2]);
          for (const auto& prior : stores | std::views::reverse) {
            if (ast::kind_of(prior.object.node) != ast::Nodes::index_of<ast::Member>()) break;
            if (field == region_.name(region_.tokens[prior.start + 2]))
              return failure_at(start + 2, unsupported_member_chain);
          }
        } else {
          for (const auto& slot : stores)
            if (slot.op != A::assign || ast::kind_of(slot.object.node) != ast::Nodes::index_of<ast::LocalRef>() ||
                !admitted_integer_value(in_, slot.object.type)) return failure(unsupported_member_chain);
        }
        if (member && !direct_struct_field(stores.back().object.node)) return failure(unsupported_member_chain);
        value = field_path(depth, FieldUse::store);
        if (!value) return value;
        if (!admitted_integer_value(in_, value->type)) return failure_at(start + 2, unsupported_member_chain);
        if (member && (ast::kind_of(value->node) != ast::Nodes::index_of<ast::Member>() ||
                       !direct_struct_field(value->node))) return failure_at(start, unsupported_member_chain);
        chained_fields = true;
        continue;
      }
      if (chained_fields) {
        if (pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind != Tk::comma)
          return failure(unsupported_member_chain);
        if (kind() != Tk::int_lit) {
          if (kind() != Tk::identifier || !calls_ || !calls_->find_slot) return failure(unsupported_member_chain);
          const auto slot = (*calls_->find_slot)(in_.names.intern(region_.name(region_.tokens[pos_])));
          if (!slot || *slot >= calls_->locals.size() ||
              !(calls_->locals[*slot].flags & sema::local_flag::parameter) ||
              !admitted_integer_object(in_, calls_->locals[*slot].type))
            return failure(unsupported_member_chain);
        }
      }
      // N3096 §§6.5.16, 6.7.2.2. Lookup on the right depends on
      // the destination type, regardless of how the lvalue was formed.
      const bool integer_store = enum_store || admitted_integer_value(in_, ast::without_cv(type));
      const auto outer_enumerator = std::exchange(allow_enumerator_, allow_enumerator_ || integer_store);
      // N3096 §§6.5.2.2, 6.5.16.1. Only the direct call supplying a
      // whole nominal store inherits its destination. Nested calls and
      // unrelated argument expressions still check their own prototypes.
      const auto outer_result = enum_result_site_;
      if (enum_store && kind() == Tk::identifier && pos_ + 1 < end_ &&
          region_.tokens[pos_ + 1].kind == Tk::l_paren)
        enum_result_site_.emplace(start, type);
      // N3096 §§6.5.9, 6.5.16.1. A comparison stored in an int has
      // the same operand conversions as a controlling expression.
      const auto outer_guard = enum_guard_start_;
      const auto outer_assigned = assigned_guard_;
      if (simple && local && type == ast::builtin(in_, ast::Builtin::int_) && calls_ && calls_->enum_call) {
        auto first = start;
        while (first < end_ && region_.tokens[first].kind == Tk::l_paren) ++first;
        // N3096 §§6.5.13–14. Only open the comparison site. The
        // shared ordered binary builder owns both short-circuit edges.
        if (first + 1 < end_ && region_.tokens[first].kind == Tk::identifier) {
          const auto op = sema::common_binary_operator(region_.tokens[first + 1].kind);
          if (op && (op->precedence == sema::BinaryPrecedence::logical_and ||
                     op->precedence == sema::BinaryPrecedence::logical_or)) {
            first += 2;
            while (first < end_ && region_.tokens[first].kind == Tk::l_paren) ++first;
          }
        }
        if (first + 1 < end_ && region_.tokens[first].kind == Tk::identifier &&
            region_.tokens[first + 1].kind == Tk::l_paren) {
          enum_guard_start_ = first;
          assigned_guard_ = true;
        }
      }
      const auto outer_row = row_assignment_site_;
      if (simple && local && discarded_root_ == stores.back().start && ast::is_pointer(in_, type) &&
          admitted_integer_object(in_, ast::pointee_of(in_, type)))
        row_assignment_site_ = start;
      const auto outer_operand = record_operand_site_;
      if (link_store && pos_ + 1 == end_ && kind() == Tk::identifier)
        record_operand_site_ = pos_;
      value = expression(depth);
      record_operand_site_ = outer_operand;
      row_assignment_site_ = outer_row;
      if (value && member && !direct_struct_field(stores.back().object.node)) {
        auto rhs = value->node;
        while (ast::kind_of(rhs) == ast::Nodes::index_of<ast::Paren>())
          rhs = builder_.get<ast::Paren>(rhs).operand.id;
        if (ast::kind_of(rhs) == ast::Nodes::index_of<ast::ScalarAssign>() &&
            ast::kind_of(builder_.get<ast::ScalarAssign>(rhs).lhs.id) == ast::Nodes::index_of<ast::Member>())
          return failure_at(start, unsupported_member_chain);
      }
      enum_guard_start_ = outer_guard;
      assigned_guard_ = outer_assigned;
      enum_result_site_ = outer_result;
      allow_enumerator_ = outer_enumerator;
      if (!value && member && ast::is_pointer(in_, type) &&
          (value.error().problem == nonzero_null_pointer_cast || value.error().problem == unsupported_body_int_cast_type))
        return failure_at(start, unsupported_member_assignment_value);
    }
    if (!value || stores.empty()) return value;
    if (!unevaluated_) ++effects_;
    for (const auto& target : stores | std::views::reverse) {
      depth = 1 + std::max(depth, target.depth);
      if (depth > max_depth) return failure_at(target.operator_at, nested_too_deeply);
      const auto rhs = target.operator_at + 1;
      const auto type = ast::without_cv(target.object.type);
      const bool pointer = ast::is_pointer(in_, type);
      auto computation = type;
      ast::NodeId converted;
      if (pointer && target.op == A::assign) {
        if (!callback_pointer(type) && !(converted_record && discarded_root_ == target.start)) {
          const bool member = ast::kind_of(target.object.node) == ast::Nodes::index_of<ast::Member>();
          value = pointer_store_value(*value, type, rhs, member);
          if (!value) return value;
        }
        converted = value->node;
      } else if (target.op == A::add && boolean_destination(type) && ast::is_pointer(in_, value->type) &&
                 !callback_pointer(value->type) && !ast::is_void(in_, ast::pointee_of(in_, value->type))) {
        // N3096 §6.5.16.2/1 excludes a pointer RHS here. Both peers
        // apply /4 despite that constraint. For b += p the old bool is
        // the offset. Only the resulting pointer converts back to bool.
        if (!calls_ || calls_->compatibility == ast::Compatibility::spec)
          return failure_at(target.operator_at, invalid_boolean_pointer_compound);
        const auto base = pointer_value(*value);
        computation = base.type;
        converted = base.node;
      } else {
        if (pointer && (is_nullptr(*value) || ast::is_pointer(in_, value->type)))
          return failure_at(target.operator_at, invalid_pointer_compound);
        if (target.op != A::assign || !boolean_destination(type)) {
          if (is_nullptr(*value)) return failure_at(*value->constant_token, unsupported_literal_type);
          if (ast::is_pointer(in_, value->type)) return failure_at(rhs, unsupported_identifier_operand);
        }
        if (target.op == A::assign) {
          converted = double_element(type) ? double_value(*value) : integer_store_value(in_, builder_, *value, type);
        } else if (pointer) {
          // The shared pointer operation scales the promoted offset.
          converted = convert_int_expression(builder_, *value, promote(*value));
        } else {
          const bool shift = target.op == A::shl || target.op == A::shr;
          const auto [result, operand] = arithmetic_types(target.object, *value, shift);
          computation = result;
          converted = convert_int_expression(builder_, *value, operand);
        }
      }
      // ScalarAssign reads the object once for a compound, then converts
      // back to its unqualified type for both the store and the C result.
      const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
      const ast::ScalarAssign store{info, {target.object.node, 0}, {converted, rhs - target.start},
                                    target.op, computation};
      value = IntExpression{builder_.add(store, pos_ - target.start), type};
      if (discarded_root_ == target.start && callback_pointer(type) && calls_ && calls_->pointer_store &&
          ast::kind_of(target.object.node) == ast::Nodes::index_of<ast::LocalRef>()) {
        const auto slot = builder_.get<ast::LocalRef>(target.object.node).local;
        if (calls_->locals[slot].flags & ast::local_flag::indeterminate) note_pointer_store(slot);
      }
      // N3096 §§6.3.1.1, 6.5.16. The result is no longer an
      // lvalue. Both peers still promote it using the field width.
      value->bit_width = target.object.bit_width;
      // Preserve the enum on ScalarAssign itself. When its value
      // escapes, expose the compatible integer just as for a field
      // read, before the usual arithmetic conversions (N3096 §6.3.1.8).
      if (discarded_root_ != target.start && in_.types.is<ast::TEnum>(type)) {
        if (calls_ && calls_->lookup_enum_integer)
          if (const auto integer = (*calls_->lookup_enum_integer)(type)) {
            value = integer_object_value(*value, integer);
            continue;
          }
        return failure_at(target.start, unsupported_assignment_member_type);
      }
    }
    return value;
  }

  // N3096 §§6.3.2.1, 6.5.17, N3220 §§6.3.2.1, 6.5.18. Only an
  // expression production consumes comma. Call arguments, assignment
  // operands and the final arm of ?: stop before their enclosing separator.
  Expression comma_expression(u32& depth, VoidEnd end = VoidEnd::comma) {
    const auto begin = pos_;
    // Mark only the first token of a potential comma operand. A
    // comma separating call arguments cannot discard a void argument.
    const auto operand = [&](u32& level) {
      return with_void(end, [&] { return assignment(level); });
    };
    auto left = operand(depth);
    while (left && kind() == Tk::comma) {
      if (constant_ && !unevaluated_) has_constant_comma_ = true;
      const auto comma = pos_++;
      if (kind() == Tk::comma) return failure(IntExpressionProblem::expected_expression);
      u32 right_depth = 0;
      const auto right = operand(right_depth);
      if (!right) return right;
      if (is_nullptr(*left) || is_nullptr(*right))
        return failure_at(comma, IntExpressionProblem::unsupported_infix_operator);
      depth = 1 + std::max(depth, right_depth);
      if (depth > max_depth) return failure_at(comma, IntExpressionProblem::nested_too_deeply);
      // Both operands undergo value conversion without integer promotion.
      // C never propagates the RHS lvalue or a pre-decay array through comma.
      const auto discarded = discard_expression(in_, builder_, *left);
      const auto type = ast::without_cv(right->type);
      const auto rhs = ast::is_void(in_, type) ? right->node : convert_int_expression(builder_, *right, type);
      const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
      const ast::OrderedBinary sequence{info, ast::OrderedOp::comma, {discarded, 0}, {rhs, comma + 1 - begin}};
      left = IntExpression{builder_.add(sequence, pos_ - begin), type};
      left->nominal_enum = right->nominal_enum;
    }
    return left;
  }

  Expression bounded_expression(auto&& parse) {
    // Bound descent even on threads without discoverable stack bounds. A
    // recursive edge enters an argument, parentheses, a subscript, a conditional arm or a right operand.
    // The post-order checks also count iteratively parsed left and unary chains.
    if (frames_ == 0) root_ = pos_;
    // Allow one excess level so the post-order diagnostic can name the offending operator.
    if (frames_ > max_depth + 1 || stack::deep())
      return failure_at(root_, IntExpressionProblem::nested_too_deeply);
    ++frames_;
    auto result = parse();
    --frames_;
    return result;
  }

  Expression expression(u32& depth, unsigned minimum_precedence = std::to_underlying(BinaryPrecedence::logical_or)) {
    return bounded_expression([&] {
      const u32 begin = pos_;
      auto result = binary_operands(depth, minimum_precedence);
      if (result && minimum_precedence == std::to_underlying(BinaryPrecedence::logical_or) && kind() == Tk::question)
        result = conditional(*result, begin, depth);
      return result;
    });
  }

  ast::QualType conditional_pointer(ast::QualType left, ast::QualType right, u32 question) {
    // N3096 §§6.5.15, 6.7.3. Clang 23.1.6 diagnoses different array
    // qualifications and recovers with void * (#4338). Equality and
    // scalar pointer operands retain the ordinary composite type.
    if (calls_ && calls_->compatibility == ast::Compatibility::clang && left != right) {
      const auto a = ast::pointee_of(in_, left);
      const auto b = ast::pointee_of(in_, right);
      sema::Types types(in_, target_);
      if (types.is_array(a) && types.is_array(b) && types.object_cv(a) != types.object_cv(b)) {
        if (calls_->warn)
          (*calls_->warn)(question, lex::Warning::pointer_type_mismatch,
                          "pointer type mismatch in conditional expression between differently qualified arrays");
        return types.pointer(ast::builtin(in_, ast::Builtin::void_));
      }
    }
    return common_pointer(left, right);
  }

  // N3096 §6.5.15, N3220 §6.5.16. Both arms are analyzed. The shared
  // Conditional evaluates the truth conversion before only the selected
  // arm, including its lvalue conversion. C produces a value even for
  // identically typed lvalues. Pointer results need separate composition.
  Expression conditional(IntExpression condition, u32 begin, u32& depth) {
    using enum IntExpressionProblem;
    const u32 question = pos_++;
    const u32 then_at = pos_;
    u32 then_depth = 0, else_depth = 0;
    auto then_expr = comma_expression(then_depth, VoidEnd::middle);
    if (!then_expr) return then_expr;
    if (kind() != Tk::colon) return invalid_continuation(expected_conditional_colon);
    const u32 else_at = ++pos_;
    auto else_expr = with_void(VoidEnd::operand, [&] { return expression(else_depth); });
    if (!else_expr) return else_expr;
    depth = 1 + std::max({depth, then_depth, else_depth});
    if (depth > max_depth) return failure_at(question, nested_too_deeply);
    // A void result carries only control flow. As for C++ [expr.cond],
    // the common Conditional node discards just the selected arm.
    const bool no_value = ast::is_void(in_, then_expr->type);
    if (no_value != ast::is_void(in_, else_expr->type)) return failure_at(question, invalid_void_conditional);
    if (no_value && !void_operand(begin)) return failure_at(question, unsupported_token);
    const bool pointers = ast::is_pointer(in_, then_expr->type) || ast::is_pointer(in_, else_expr->type);
    if (pointers) {
      if (!convert_null_operand(*then_expr, *else_expr) ||
          !matching_pointees(ast::pointee_of(in_, then_expr->type), ast::pointee_of(in_, else_expr->type)))
        return failure_at(question, invalid_pointer_conditional);
      *then_expr = pointer_value(*then_expr);
      *else_expr = pointer_value(*else_expr);
    } else if (is_nullptr(*then_expr) || is_nullptr(*else_expr)) {
      return failure_at(question, unsupported_infix_operator);
    }
    const auto type = no_value ? ast::builtin(in_, ast::Builtin::void_)
                    : pointers ? conditional_pointer(then_expr->type, else_expr->type, question)
                               : *ast::usual_arithmetic(in_, target_, promote(*then_expr), promote(*else_expr));
    const auto arm = [&](IntExpression value) {
      if (no_value) return value.node;
      return pointers ? convert_pointer(value, type) : convert_int_expression(builder_, value, type);
    };
    const auto test = scalar_truth_value(builder_, condition, ast::builtin(in_, ast::Builtin::bool_));
    const auto true_value = arm(*then_expr);
    const auto false_value = arm(*else_expr);
    const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
    const auto node = builder_.add(ast::Conditional{info, {test, 0}, {true_value, then_at - begin},
                                                   {false_value, else_at - begin}}, pos_ - begin);
    return IntExpression{node, type};
  }

  // N3096 §§6.3.2.3/3, 6.5.9/2–6, 6.5.13–14. Grant access only to a whole
  // operand, optionally parenthesized. A tighter operator on either side
  // (as in 1 + p == 0 or 0 == p[1]) must not gain a record operand.
  std::optional<u32> predicate_name(unsigned minimum_precedence) const {
    constexpr auto equality = std::to_underlying(BinaryPrecedence::equality);
    if (constant_ || minimum_precedence > equality + 1) return std::nullopt;
    const auto name = direct_name(NameUse::equality);
    if (!name) return std::nullopt;
    if (name->over_depth) return name->token;
    const auto next = name->after == end_ ? Tk::eof : region_.tokens[name->after].kind;
    const auto op = sema::common_binary_operator(next);
    // Only a complete operand can be read. In particular, a pointer
    // on the RHS of && must not gain access to a tighter + or &.
    const auto operand = [&](BinaryPrecedence level) {
      const auto precedence = std::to_underlying(level);
      if (minimum_precedence <= precedence) return op && op->precedence == level;
      if (minimum_precedence != precedence + 1) return false;
      return op ? std::to_underlying(op->precedence) <= precedence
                : next == Tk::eof || next == Tk::comma || next == Tk::r_paren || next == Tk::r_square ||
                  next == Tk::question || next == Tk::colon;
    };
    if (operand(BinaryPrecedence::equality)) return name->token;
    if (operand(BinaryPrecedence::logical_and) || operand(BinaryPrecedence::logical_or)) {
      if (const auto truth = direct_name(NameUse::truth); truth && truth->after == name->after) return truth->token;
    }
    return std::nullopt;
  }

  // Equal precedence groups on the left (N3096 §§6.5.5–6, 6.5.8–14).
  Expression binary_operands(u32& depth, unsigned minimum_precedence) {
    const u32 begin = pos_;
    const auto saved_site = record_operand_site_;
    const auto saved_comparison = comparison_site_;
    if (!saved_site) comparison_site_ = record_operand_site_ = predicate_name(minimum_precedence);
    auto left = unary(depth);
    comparison_site_ = saved_comparison;
    record_operand_site_ = saved_site;
    if (!left) return left;
    // N3096 §§6.3.1.8, 6.5.9. A real array element can supply
    // one equality operand. Reject other consumers before promotion.
    if (double_element(left->type) && !(discarded_root_ == begin && kind() == Tk::equal)) {
      if (addressed_group_ && *addressed_group_ < begin && kind() == Tk::r_paren) {
        auto first = *addressed_group_;
        while (first < begin && region_.tokens[first].kind == Tk::l_paren) ++first;
        if (first == begin) return left;
      }
      const auto op = sema::common_binary_operator(kind());
      if (!op || op->precedence != BinaryPrecedence::equality ||
          minimum_precedence > std::to_underlying(op->precedence))
        return failure(IntExpressionProblem::unsupported_infix_operator);
    }
    while (const auto op = sema::common_binary_operator(kind())) {
      const auto precedence = std::to_underlying(op->precedence);
      if (precedence < minimum_precedence) break;
      const u32 right_at = ++pos_;
      u32 right_depth = 0;
      // N3096 §§6.3.2.1/4, 6.5.9. A visible function name on
      // the right decays before the usual callback compatibility check.
      auto right = [&]() -> Expression {
        if (double_element(left->type)) {
          right_depth = 1;
          auto operand = kind() == Tk::float_lit ? double_literal() : unary(right_depth);
          if (!operand) return operand;
          if (!double_element(operand->type) && !admitted_integer_object(in_, operand->type))
            return failure_at(right_at, IntExpressionProblem::unsupported_identifier_operand);
          if (auto next = sema::common_binary_operator(kind()); next && std::to_underlying(next->precedence) > precedence)
            return failure(IntExpressionProblem::unsupported_infix_operator);
          return operand;
        }
        if (op->precedence == BinaryPrecedence::equality && callback_pointer(left->type) &&
            left->member_declaration && kind() == Tk::identifier && predicate_name(precedence + 1) == pos_) {
          const auto name = in_.names.intern(region_.name(region_.tokens[pos_]));
          if (const auto decl = visible_function(name)) {
            const auto at = pos_++;
            const auto type = ast::pointer_to(in_, in_.canonical((*decl)->type));
            return IntExpression{function_pointer_value(name, **decl, at, at), type};
          }
        }
        return expression(right_depth, precedence + 1);
      }();
      if (!right) return right;
      depth = 1 + std::max(depth, right_depth);
      if (depth > max_depth)
        return std::unexpected(IntExpressionError{right_at - 1, IntExpressionProblem::nested_too_deeply});
      bool lp = ast::is_pointer(in_, left->type);
      bool rp = ast::is_pointer(in_, right->type);
      if (op->precedence == BinaryPrecedence::equality && (lp || rp)) {
        // N3096 §§6.3.2.3/3–5, 6.5.9/2. (Callback)0 is a pointer
        // value, not a null pointer constant. Only an adjusted signature
        // matching the field may bypass the ordinary null conversion.
        if (callback_pointer(left->type) || callback_pointer(right->type)) {
          using enum IntExpressionProblem;
          // A callback parameter can use the same null conversion as
          // a member. Keep field-specific checking for two pointer values.
          const bool field_left = left->member_declaration.has_value() ||
                                  (!right->member_declaration && callback_pointer(left->type));
          if (left->member_declaration.has_value() == right->member_declaration.has_value() &&
              lp && rp && !left->constant_token && !right->constant_token)
            return failure_at(right_at - 1, unsupported_infix_operator);
          const auto& field = field_left ? *left : *right;
          const auto& other = field_left ? *right : *left;
          auto site = field_left ? right_at : begin;
          if (callback_pointer(other.type)) {
            if (!in_.same_type(ast::without_cv(field.type), other.type)) {
              while (site < pos_ && region_.tokens[site].kind == Tk::l_paren) ++site;
              return Expression(std::unexpect, site, incompatible_callback_pointer_types,
                                std::nullopt, std::nullopt, field.member_declaration);
            }
          } else if (ast::is_pointer(in_, other.type) && !other.constant_token) {
            return failure_at(site, invalid_pointer_equality_operand);
          }
        }
        // Two pointer values would bypass the null conversion. A cast
        // of integer constant zero to void * retains its constant site.
        if (lp && rp && !left->constant_token && !right->constant_token) {
          // Two record pointers use the ordinary pointee compatibility
          // and qualifier join below. Mixed record/void values remain
          // outside this subset, unlike a null pointer constant.
          const bool left_record = record_pointer(in_, left->type);
          const bool right_record = record_pointer(in_, right->type);
          if (left_record != right_record) {
            auto site = left_record ? begin : right_at;
            while (site < pos_ && region_.tokens[site].kind == Tk::l_paren) ++site;
            return failure_at(site, IntExpressionProblem::unsupported_identifier_operand);
          }
        }
        if (!convert_null_operand(*left, *right)) {
          const auto& constant = lp ? *right : *left;
          return failure_at(constant.constant_token.value_or(lp ? right_at : begin),
                            IntExpressionProblem::invalid_pointer_equality_operand);
        }
        lp = rp = true;
      }
      if (const auto* ordered = std::get_if<ast::OrderedOp>(&op->c_op)) {
        // && and || share the C++ short-circuit node. Test each operand
        // independently, without applying the usual arithmetic conversions.
        const auto type = ast::builtin(in_, ast::Builtin::bool_);
        const auto lhs = scalar_truth_value(builder_, *left, type);
        const auto rhs = scalar_truth_value(builder_, *right, type);
        const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
        const auto node = builder_.add(ast::OrderedBinary{info, *ordered, {lhs, 0}, {rhs, right_at - begin}},
                                       pos_ - begin);
        left = predicate_result(node, type);
        continue;
      }
      if (is_nullptr(*left) || is_nullptr(*right))
        return failure_at(right_at - 1, IntExpressionProblem::unsupported_infix_operator);
      if (lp || rp) {
        // N3096 §§6.5.6, 6.5.8–9. Ordering and subtraction require
        // compatible pointees. Only equality admits mixed void/object
        // pairs. Two void pointers can be compared but have no stride.
        const auto token = region_.tokens[right_at - 1].kind;
        const auto element = ast::pointee_of(in_, lp ? left->type : right->type);
        // Function pointers admit equality but have neither object
        // ordering nor a stride for arithmetic (N3096 §§6.5.6, 6.5.8).
        if (ast::is_function(in_, element) && op->precedence != BinaryPrecedence::equality)
          return failure_at(right_at - 1, IntExpressionProblem::unsupported_infix_operator);
        const bool compatible = lp && rp &&
            same_unqualified(element, ast::pointee_of(in_, right->type));
        if (op->precedence == BinaryPrecedence::relational) {
          if (!compatible) return failure_at(right_at - 1, IntExpressionProblem::invalid_pointer_order);
        } else {
          const bool equality = lp && rp && op->precedence == BinaryPrecedence::equality &&
                                matching_pointees(element, ast::pointee_of(in_, right->type));
          if (!equality && op->precedence == BinaryPrecedence::equality && record_pointer(in_, left->type))
            return failure_at(right_at, IntExpressionProblem::incompatible_record_pointer_types);
          const bool offset = lp != rp && (token == Tk::plus || (lp && token == Tk::minus));
          const bool difference = compatible && token == Tk::minus;
          if (!equality && (!(offset || difference) || ast::is_void(in_, element)))
            return failure_at(rp ? right_at : begin, IntExpressionProblem::unsupported_identifier_operand);
        }
        left = pointer_binary(*left, *right, std::get<ast::BinaryOp>(op->c_op), begin, right_at);
        continue;
      }
      const bool comparison = op->precedence == BinaryPrecedence::equality ||
                              op->precedence == BinaryPrecedence::relational;
      const bool real = double_element(left->type);
      const auto unqualified = ast::without_cv(left->type);
      const auto [type, operand] = real ? std::pair{unqualified, unqualified}
          : arithmetic_types(*left, *right, op->precedence == BinaryPrecedence::shift);
      const auto lhs = real ? double_value(*left) : convert_int_expression(builder_, *left, type);
      const auto rhs = real ? double_value(*right) : convert_int_expression(builder_, *right, operand);
      const auto result_type = comparison ? ast::builtin(in_, ast::Builtin::bool_) : type;
      const ast::ExprInfo info{result_type, ast::ValueCategory::prvalue, 0};
      // The operands are unsequenced, and the shared signed lowering carries their overflow
      // contract (N3096 §6.5/3,5 and N3220 §6.5.1/3,5).
      const auto node = builder_.add(ast::Binary{info, std::get<ast::BinaryOp>(op->c_op), {lhs, 0}, {rhs, right_at - begin}},
                                     pos_ - begin);
      left = comparison ? predicate_result(node, result_type) : IntExpression{node, result_type};
    }
    return left;
  }

  ast::Interners& in_;
  ast::Builder& builder_;
  const ast::Target& target_;
  const pp::Region& region_;
  u32 pos_;
  u32 end_;
  std::optional<ResolveIntLocal> resolve_;
  const IntCallContext* calls_;
  LiteralStorage* pending_literals_ = calls_ ? calls_->pending_literals : nullptr;
  bool condition_projection_ = false;
  bool allow_enumerator_ = calls_ && !calls_->enumerator_arguments_only;
  bool has_constant_comma_ = false;
  bool constant_ = false;
  bool generic_controller_ = false;
  bool unevaluated_ = false;
  u32 effects_ = 0;
  u32 frames_ = 0;
  u32 root_ = 0;
  std::optional<u32> assignment_site_;
  std::optional<u32> measured_name_, measured_row_, measured_update_, measured_pointee_;
  std::optional<u32> address_name_, addressed_group_;
  std::optional<u32> record_operand_site_;
  std::optional<u32> comparison_site_;
  std::optional<u32> negated_name_;
  std::optional<u32> callback_initializer_site_;
  std::optional<u32> assigned_argument_, record_result_site_, row_assignment_site_, row_argument_;
  bool int_destination_ = false;
  std::optional<u32> enum_guard_start_, guard_enumerator_;
  bool assigned_guard_ = false;
  std::optional<std::pair<u32, ast::QualType>> enum_result_site_;
  std::optional<u32> discarded_root_;
  std::optional<u32> first_store_slot_;
  std::optional<VoidContext> void_context_;
};

}  // namespace

std::expected<IntExpression, IntExpressionError> analyze_int_expression(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target,
    const pp::Region& region, u32 begin, u32 end, std::optional<ResolveIntLocal> resolve, const IntCallContext* calls,
    ExpressionUse use) {
  const u32 eof_at = region.tokens.empty() ? 0 : u32(region.tokens.size() - 1);
  if (region.tokens.empty() || begin > end || end > eof_at)
    return std::unexpected(IntExpressionError{std::min(begin, eof_at), IntExpressionProblem::invalid_range});
  return Parser(in, builder, target, region, begin, end, resolve, calls).run(use);
}

std::expected<CommaOperand, IntExpressionError> analyze_comma_operand(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target,
    const pp::Region& region, u32 begin, u32 end, ResolveIntLocal resolve,
    const IntCallContext& calls, ExpressionUse use) {
  if (begin > end || end >= region.tokens.size())
    return std::unexpected(IntExpressionError{std::min(begin, region.tokens.empty() ? 0u : u32(region.tokens.size() - 1)),
                                              IntExpressionProblem::invalid_range});
  Parser parser(in, builder, target, region, begin, end, resolve, &calls);
  const auto value = parser.run(use, true);
  if (!value) return std::unexpected(value.error());
  return CommaOperand{*value, parser.next()};
}

// N3096 §6.6. Only a closed integer expression may enter the
// evaluator. In particular, neither a read nor an assignment becomes
// an integer constant expression just because the result is known.
// sizeof already produced an integer literal and _Generic retained
// only the selected expression. Keep this check independent of the
// caller's draft transaction (direct calls use Builder::try_append).
std::expected<ast::ConstId, sema::PredicateError> checked_integer_operand(
    ast::Interners& in, const ast::Target& target, ast::Compatibility mode,
    ast::Builder& builder, IntExpression value, ast::Loc begin) {
  const auto invalid = std::unexpected(sema::PredicateError{begin, "expected an integer constant expression"});
  if (!admitted_integer_value(in, value.type)) return invalid;
  ast::Builder constants(in);
  bool comma = false;
  const auto check = [&](this auto&& visit, ast::NodeId id) -> ast::NodeId {
    if (stack::deep()) return ast::NodeId::none;
    return ast::dispatch<ast::Nodes>(ast::kind_of(id), [&]<class T>(std::type_identity<T>) -> ast::NodeId {
      if constexpr (std::is_same_v<T, ast::Literal> || std::is_same_v<T, ast::Paren> ||
                    std::is_same_v<T, ast::ImplicitConversion> || std::is_same_v<T, ast::Unary> ||
                    std::is_same_v<T, ast::Binary> || std::is_same_v<T, ast::OrderedBinary> ||
                    std::is_same_v<T, ast::Conditional>) {
        auto node = builder.get<T>(id);
        if constexpr (std::is_same_v<T, ast::OrderedBinary>) {
          if (node.op == ast::OrderedOp::comma) comma = true;
        }
        if constexpr (std::is_same_v<T, ast::Unary>) {
          using enum ast::UnaryOp;
          if (node.op != plus && node.op != minus && node.op != not_ && node.op != compl_)
            return ast::NodeId::none;
        }
        if constexpr (std::is_same_v<T, ast::ImplicitConversion>) {
          using enum ast::ConversionKind;
          if (node.conversion != integral && node.conversion != boolean && node.conversion != to_void)
            return ast::NodeId::none;
        } else if constexpr (std::is_same_v<T, ast::Literal>) {
          // This copy is evaluated without a published enum layout.
          if (in.types.is<ast::TEnum>(node.info.type) && in.values.is<ast::VInt>(node.value))
            node.info.type = in.values.get<ast::VInt>(node.value).type;
          if (!admitted_integer_value(in, node.info.type)) return ast::NodeId::none;
        } else if (!admitted_integer_value(in, node.info.type)) {
          return ast::NodeId::none;
        }
        bool valid = true;
        ast::for_each_ref(node, [&](auto& ref) {
          if constexpr (std::is_same_v<std::remove_cvref_t<decltype(ref)>, ast::NodeId>) {
            if (valid) {
              ref = visit(ref);
              valid = ref != ast::NodeId::none;
            }
          }
        });
        if (valid) return constants.add(node, builder.width(id));
      }
      return ast::NodeId::none;
    });
  };
  value.node = check(value.node);
  if (value.node == ast::NodeId::none) return invalid;
  if (comma) {
    if (const auto at = evaluated_comma(in, target, mode, constants.commit(value.node), begin.offset))
      return std::unexpected(sema::PredicateError{{begin.item, *at}, "evaluated comma in integer constant expression"});
  }
  return integer_constant_value(in, target, mode, constants, value, value.type, begin);
}

std::expected<ast::ConstId, sema::PredicateError> integer_constant_value(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility,
    ast::Builder& builder, IntExpression expression, ast::QualType destination, ast::Loc begin) {
  const auto type = ast::without_cv(destination);
  // A literal needs only the shared integer conversion. In a computed
  // expression unary minus (including -1u) runs before any widening.
  if (ast::kind_of(expression.node) == ast::Nodes::index_of<ast::Literal>())
    return ast::convert_integral(in, target, builder.get<ast::Literal>(expression.node).value, type);
  const auto converted = integer_store_value(in, builder, expression, type);
  return sema::evaluate_closed_integer(in, target, compatibility, type, builder.commit(converted), begin);
}

ast::NodeId integer_store_value(const ast::Interners& in, ast::Builder& builder, IntExpression value,
                                ast::QualType destination) {
  // Both drafts §§6.3.1.2–3. Test the entire source value against zero
  // before any narrowing. An existing bool value is already normalized.
  // On supported targets signed narrowing interprets the low bits at
  // destination width as two's complement.
  const auto type = ast::without_cv(destination);
  if (ast::builtin_of(in, type) == ast::Builtin::bool_ && ast::without_cv(value.type) != type)
    return scalar_truth_value(builder, value, type);
  return convert_int_expression(builder, value, type);
}

IntExpression int_local_designator(ast::Builder& builder, ast::QualType int_type, u32 index, u32 width) {
  // An ordinary identifier designating an object is an lvalue (N3096 §6.5.1/3, N3220 §6.5.2/3).
  const auto ref = builder.add(ast::LocalRef{{int_type, ast::ValueCategory::lvalue, 0}, index}, width);
  return {ref, int_type, ast::ValueCategory::lvalue};
}

ast::NodeId discard_expression(ast::Interners& in, ast::Builder& builder, IntExpression value) {
  if (ast::is_void(in, value.type)) return value.node;
  return scalar_conversion(builder, value, ast::builtin(in, ast::Builtin::void_), ast::ConversionKind::to_void);
}

ast::NodeId convert_int_expression(ast::Builder& builder, IntExpression from, ast::QualType to) {
  return scalar_conversion(builder, from, to, ast::ConversionKind::integral);
}

ast::NodeId scalar_truth_value(ast::Builder& builder, IntExpression from, ast::QualType bool_type) {
  // Both drafts §§6.3.1.2, 6.3.2.1. The shared Boolean conversion
  // tests the pointer itself for null, without an intermediate integer.
  return scalar_conversion(builder, from, bool_type, ast::ConversionKind::boolean);
}

}  // namespace ycxx::c23
