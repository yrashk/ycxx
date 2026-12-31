// The parser and sema (#41): the trees, records and diagnostics the per-item queries produce for
// the α subset, as function_ir (#24) will read them: implicit conversions explicit, value
// categories, parameters as the first locals, entities shared by redeclarations, constant
// initializers folded, and positions relative to the parent (ast.md §3.3–§3.6).
import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.pp;
import ycxx.items;
import ycxx.lex;
import ycxx.interp;
import ycxx.sema;
import ycxx.sema.binary_operator;
import ycxx.parse;
import ycxx.unit;

using namespace ycxx;
using ast::ConversionKind;
using ast::NodeId;
using sema::Builtin;
using unit::check;

struct Analysed {
  pp::Preprocessed pre;
  items::Items its;
  ast::Interners ins;
  sema::World w{ins};
  std::optional<parse::Program> p;

  explicit Analysed(std::string_view text) : pre(pp::preprocess(text)), its(items::split(pre.region, {})) {
    p.emplace(w, pre.region, its);
    p->analyze_all();
  }
  const ast::ItemSema& item(ast::u32 k) { return p->item_sema(k).value; }
  ast::DeclSema decl(ast::u32 k, ast::u32 ord = 0) { return ins.seqs.at(item(k).decls, ord); }
  const ast::BodySema& body(ast::u32 k) { return p->analyze_body(k).value; }
  std::vector<engine::Diagnostic> diags() { return p->diagnostics(); }
  template <class T>
  T get(NodeId n) { return ins.ast.get<T>(n); }
  template <class T>
  bool is(NodeId n) { return ins.ast.is<T>(n); }
  std::string spell(ast::QualType t) { return w.types.spell(t); }
  std::vector<ast::Child> children(ast::ChildList l) {
    auto s = ins.ast.children(l);
    return {s.begin(), s.end()};
  }
};

void prototype_parameters_are_not_body_locals() {
  Analysed a("struct Token {}; int f(int value) { "
             "using Plain = int (*)(Token prototype_only) noexcept; "
             "using Checked = int (*)(Token prototype_only) noexcept(sizeof(prototype_only) == sizeof(Token)); "
             "return value; }");
  check(a.diags().empty(), "both local function-prototype aliases are valid");
  const auto locals = a.body(1).locals;
  check(a.ins.seqs.size(locals) == 1 && a.ins.names.spelling(a.ins.seqs.at(locals, 0).name) == "value",
        "only the actual parameter belongs to the enclosing body");
}

void namespace_concept_linkage() {
  Analysed a("int unrelated;\n"
             "template<class T> concept Public = true;\n"
             "namespace { template<class T> concept Hidden = Public<T>; }\n");
  check(a.diags().empty(), "both namespace concepts are valid");
  const auto outer = a.its.top.at(1);
  const auto inner = a.its.items[a.its.top.at(2)].members.at(0);
  const auto visible = a.decl(outer);
  const auto hidden = a.decl(inner);
  check(visible.kind == ast::DeclKind::concept_ && visible.linkage == ast::Linkage::external,
        "an ordinary namespace concept has external linkage");
  check(hidden.kind == ast::DeclKind::concept_ && hidden.linkage == ast::Linkage::internal,
        "a concept in an unnamed namespace has internal linkage");
  const auto& record = a.w.entities.rec(hidden.entity);
  check(record.linkage == ast::Linkage::internal && record.first.item == a.p->id(inner) &&
            record.first.ord == ast::make_decl_ord(ast::DeclClass::syntactic, 0),
        "the internal concept identity uses its own defining declaration");
}

void conversions_and_locals() {
  Analysed a("int f(int a, long b) { return a + b; }");
  check(a.diags().empty(), "no diagnostics");
  ast::DeclSema f = a.decl(0);
  check(f.kind == ast::DeclKind::function && a.spell(f.type) == "int (int, long)", "f's record");
  check(a.ins.seqs.size(f.params) == 2 && a.ins.names.spelling(a.ins.seqs.at(f.params, 1).name) == "b", "params");
  const ast::BodySema& b = a.body(0);
  check(a.ins.seqs.size(b.locals) == 2 && (a.ins.seqs.at(b.locals, 0).flags & sema::local_flag::parameter),
        "the parameters are the first locals");
  auto block = a.get<ast::Compound>(b.tree);
  auto stmts = a.children(block.stmts);
  check(stmts.size() == 1 && stmts[0].at == 1, "one statement, after the '{'");
  auto ret = a.get<ast::Return>(stmts[0].id);
  // return a + b; : the sum is computed in long, then converted to int.
  auto to_int = a.get<ast::ImplicitConversion>(ret.value.id);
  check(to_int.conversion == ConversionKind::integral && a.w.types.is(to_int.info.type, Builtin::int_),
        "long -> int for the return");
  check(ret.value.at == 1, "the operand starts after 'return'");
  auto sum = a.get<ast::Binary>(to_int.operand.id);
  check(sum.op == ast::BinaryOp::add && a.w.types.is(sum.info.type, Builtin::long_) &&
            sum.info.category == ast::ValueCategory::prvalue,
        "the sum is a long prvalue");
  check(sum.lhs.at == 0 && sum.rhs.at == 2, "operands at their offsets in the sum");
  auto widen = a.get<ast::ImplicitConversion>(sum.lhs.id);
  check(widen.conversion == ConversionKind::integral && a.w.types.is(widen.info.type, Builtin::long_), "a widened");
  auto load = a.get<ast::ImplicitConversion>(widen.operand.id);
  check(load.conversion == ConversionKind::lvalue_to_rvalue, "a loaded");
  auto ref = a.get<ast::LocalRef>(load.operand.id);
  check(ref.local == 0 && ref.info.category == ast::ValueCategory::lvalue, "a is local 0, an lvalue");
  auto rload = a.get<ast::ImplicitConversion>(sum.rhs.id);
  check(rload.conversion == ConversionKind::lvalue_to_rvalue && a.get<ast::LocalRef>(rload.operand.id).local == 1,
        "b loaded, no conversion");
}

void redeclarations_and_linkage() {
  Analysed a(
      "extern \"C\" int puts(const char*);\n"
      "int g(int);\n"
      "int g(int x) { return puts(\"hi\") + x; }\n"
      "extern \"C\" { int putchar(int); }\n");
  check(a.diags().empty(), "no diagnostics");
  ast::DeclSema puts = a.decl(0);
  check((puts.flags & sema::decl_flag::lang_c) && a.w.entities.rec(puts.entity).lang == sema::LangLinkage::c,
        "puts has C language linkage");
  check(a.spell(puts.type) == "int (const char *)", "puts's type");
  check(a.decl(1).entity == a.decl(2).entity, "a redeclaration names the same entity");
  check(!(a.decl(1).flags & sema::decl_flag::definition) && (a.decl(2).flags & sema::decl_flag::definition),
        "only the second is a definition");
  // The linkage block's member is its own item, with the block's language linkage.
  ast::u32 member = static_cast<ast::u32>(a.its.items.size() - 1);
  check(a.w.entities.rec(a.decl(member).entity).lang == sema::LangLinkage::c, "putchar inside extern \"C\" { }");
  // The call: callee named by entity, argument converted from the array.
  auto ret = a.get<ast::Return>(a.children(a.get<ast::Compound>(a.body(2).tree).stmts)[0].id);
  auto sum = a.get<ast::Binary>(ret.value.id);
  auto call = a.get<ast::Call>(sum.lhs.id);
  check(call.function == puts.entity && a.is<ast::DeclRef>(call.callee.id), "puts called by entity");
  auto arg = a.get<ast::ImplicitConversion>(a.children(call.args)[0].id);
  check(arg.conversion == ConversionKind::array_to_pointer && a.spell(arg.info.type) == "const char *",
        "the string decays to const char*");
  auto lit = a.get<ast::Literal>(arg.operand.id);
  const sema::ValueRec& v = a.w.values.rec(lit.value);
  check(v.kind == sema::ValueKind::string && v.units == std::vector<std::uint32_t>{'h', 'i', 0}, "the string's units");
  check(lit.info.category == ast::ValueCategory::lvalue && a.spell(lit.info.type) == "const char[3]",
        "a string literal is an lvalue array");
}

void string_literal_elements_and_decay() {
  // [lex.string]: the qualified element type and bound belong to the literal, before decay.
  constexpr std::string_view source = R"cpp(
extern int inspect(const char*, const char*, const char*, const char*, const char16_t*);
int report() { return inspect("Q", "", "A\0B", "\x41" "\000" "B", u"A\0B"); }
)cpp";
  Analysed a(source);
  const bool clean = a.pre.diags.empty() && a.diags().empty();
  check(clean, "ordinary, empty, embedded-zero and UTF-16 strings pass to qualified pointers");
  if (!clean) return;

  const auto stmt = a.children(a.get<ast::Compound>(a.body(1).tree).stmts).front();
  const auto returned = a.get<ast::Return>(stmt.id);
  const auto args = a.children(a.get<ast::Call>(returned.value.id).args);
  const std::array expected_units{std::vector<ast::u32>{'Q', 0}, std::vector<ast::u32>{0},
                                  std::vector<ast::u32>{'A', 0, 'B', 0}, std::vector<ast::u32>{'A', 0, 'B', 0},
                                  std::vector<ast::u32>{'A', 0, 'B', 0}};
  check(args.size() == expected_units.size(), "keep all narrow and UTF-16 arguments");
  if (args.size() != expected_units.size()) return;

  const auto body_begin = std::ranges::find(a.pre.region.tokens, lex::Tk::l_brace, &lex::Tok::kind);
  const auto call_at = static_cast<ast::u32>(body_begin - a.pre.region.tokens.begin()) + stmt.at + returned.value.at;
  const std::array spellings{R"("Q")", R"("")", R"("A\0B")", R"("\x41")", R"(u"A\0B")"};
  std::vector<ast::ConstId> constants;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto element = ast::builtin(a.ins, i == 4 ? Builtin::char16_t_ : Builtin::char_, ast::Cv::const_);
    const auto decay = a.get<ast::ImplicitConversion>(args[i].id);
    const auto literal = a.get<ast::Literal>(decay.operand.id);
    const bool typed = a.ins.types.is<ast::TArray>(literal.info.type) && a.ins.values.is<ast::VString>(literal.value);
    const auto width = i == 3 ? 3u : 1u;
    check(typed && literal.info.category == ast::ValueCategory::lvalue &&
          decay.conversion == ConversionKind::array_to_pointer && decay.info.type == ast::pointer_to(a.ins, element) &&
          decay.operand.at == 0 && a.ins.ast.width(args[i].id) == width && a.ins.ast.width(decay.operand.id) == width &&
          a.pre.region.site(call_at + args[i].at + decay.operand.at).offset == source.find(spellings[i]), spellings[i]);
    if (!typed) continue;
    const auto array = a.ins.types.get<ast::TArray>(literal.info.type);
    const auto value = a.ins.values.get<ast::VString>(literal.value);
    check(array.elem == element && value.type == literal.info.type && array.bound != ast::ConstId::none &&
          ast::int_bits(a.ins, array.bound) == ast::Bits128{expected_units[i].size(), 0} &&
          std::ranges::equal(a.ins.seqs.elements(value.units), expected_units[i]),
          "retain the qualified array, exact bound and all decoded units");
    constants.push_back(literal.value);
  }
  check(constants.size() == args.size() && constants[2] == constants[3] && constants[2] != constants[4],
        "constant identity includes the element type and the full decoded sequence");
  if (constants.size() != args.size()) return;
  // #3968. N3096 §6.4.5 and [lex.string]. Sharing code units must
  // preserve the qualification of each language's array in one interner.
  const auto c = sema::make_string_literal(a.w.types, a.w.values, ast::builtin(a.ins, Builtin::char_), {'A', 0, 'B'});
  const auto cpp = a.ins.values.get<ast::VString>(constants[2]);
  check(c.type != cpp.type && c.value != constants[2] && a.ins.values.get<ast::VString>(c.value).units == cpp.units,
        "identical bytes in char[4] and const char[4] have distinct typed constants");
}

void qualified_array_expression_decay() {
  constexpr std::string_view source = R"cpp(
using Row = int[3];
using Matrix = Row[2];
extern const volatile Matrix grid;
extern const int unbounded[];
int inspect(const volatile int (*)[3], const volatile int*, const int*, const char*);
int probe(int row) { return inspect(grid, grid[row], unbounded, "ok"); }
)cpp";
  Analysed a(source);
  const bool clean = a.pre.diags.empty() && a.diags().empty();
  check(clean, "qualified arrays and an ordinary string pass to their element pointers");
  if (!clean) return;
  const auto stmt = a.children(a.get<ast::Compound>(a.body(a.its.top.back()).tree).stmts).front();
  const auto returned = a.get<ast::Return>(stmt.id).value;
  const auto args = a.children(a.get<ast::Call>(returned.id).args);
  check(args.size() == 4, "all four array arguments are present");
  if (args.size() != 4) return;

  const auto element = ast::builtin(a.ins, Builtin::int_, ast::Cv::const_volatile);
  const auto const_int = ast::builtin(a.ins, Builtin::int_, ast::Cv::const_);
  const auto const_char = ast::builtin(a.ins, Builtin::char_, ast::Cv::const_);
  const auto bound = ast::int_value(a.ins, a.w.target, Builtin::int_, 3);
  const auto row = ast::array_of(a.ins, a.w.target, element, bound);
  const std::array expected{row, element, const_int, const_char};
  const std::array spellings{"grid,", "grid[row]", "unbounded,", "\"ok\""};
  const auto brace = std::ranges::find(a.pre.region.tokens, lex::Tk::l_brace, &lex::Tok::kind);
  const auto call_at = static_cast<ast::u32>(brace - a.pre.region.tokens.begin()) + stmt.at + returned.at;
  for (std::size_t i = 0; i < args.size(); ++i) {
    check(a.is<ast::ImplicitConversion>(args[i].id), "the argument has an explicit decay");
    if (!a.is<ast::ImplicitConversion>(args[i].id)) continue;
    const auto decay = a.get<ast::ImplicitConversion>(args[i].id);
    check(decay.conversion == ConversionKind::array_to_pointer &&
          decay.info.category == ast::ValueCategory::prvalue && decay.operand.at == 0 &&
          a.ins.canonical(decay.info.type) == ast::pointer_to(a.ins, expected[i]) &&
          a.pre.region.site(call_at + args[i].at).offset == source.find(spellings[i]), spellings[i]);
    if (i == 1) {
      check(a.is<ast::Subscript>(decay.operand.id), "the row is selected by the C++ subscript node");
      if (!a.is<ast::Subscript>(decay.operand.id)) continue;
      const auto subscript = a.get<ast::Subscript>(decay.operand.id);
      check(a.ins.canonical(subscript.info.type) == row && subscript.info.category == ast::ValueCategory::lvalue &&
            subscript.base.at == 0 && subscript.index.at == 2 && a.is<ast::ImplicitConversion>(subscript.base.id),
            "row selection keeps its qualified array type and located operands");
      if (!a.is<ast::ImplicitConversion>(subscript.base.id)) continue;
      const auto outer = a.get<ast::ImplicitConversion>(subscript.base.id);
      check(outer.conversion == ConversionKind::array_to_pointer &&
            a.ins.canonical(outer.info.type) == ast::pointer_to(a.ins, row), "the outer array decays to a row pointer");
    }
  }
}

void declaration_annotations() {
  Analysed a(R"cpp(
enum class Role { linear = 2, consumes = 5 };
enum class Other { consumes = 5 };
struct Tag { int value; };
consteval int code(int x) { return x + 1; }
struct [[= Role::linear]] Owner;
struct [[deprecated]][[= Role::linear, = Tag{code(6)}]] Owner { int packed; };
[[deprecated]][[= Role::consumes, = Role::consumes]] int finish(Owner&&);
[[= Other::consumes]] int finish(int);
int finish [[=code(6)]] (Owner&&) { return 0; }
int invoke() { return finish(Owner{}); }
)cpp");
  const bool clean = a.pre.diags.empty() && a.diags().empty();
  check(clean, "declaration annotations accept parsed expressions and separate ordinary attributes");
  if (!clean) return;

  const auto role = a.decl(a.its.top.at(0));
  const auto other = a.decl(a.its.top.at(1));
  const auto tag = a.decl(a.its.top.at(2));
  const ast::u32 forward = a.its.top.at(4);
  const ast::u32 definition = a.its.top.at(5);
  const auto owner = a.decl(definition);
  check(a.decl(forward).entity == owner.entity, "class declaration and definition share an entity");
  const auto owner_annotations = a.p->declaration_annotations(owner.entity);
  check(owner_annotations.size() == 3, "class records retain both redeclarations and repeated constants");
  if (owner_annotations.size() == 3) {
    const auto& first = owner_annotations[0];
    const auto& second = owner_annotations[1];
    const auto& third = owner_annotations[2];
    check(first.type == role.type && first.value == second.value && first.item == a.p->id(forward) &&
              second.item == a.p->id(definition), "enum annotation occurrences carry their type and source item");
    check(third.type == tag.type && a.ins.values.is<ast::VAggregate>(third.value),
          "structural aggregate stays typed");
    for (const auto& annotation : owner_annotations) {
      const auto& item = a.its.items[a.p->index(annotation.item)];
      check(a.pre.region.tokens[item.begin + annotation.offset].kind == lex::Tk::equal,
            "annotation source token is the written equals");
    }
  }

  const ast::u32 first_finish = a.its.top.at(6);
  const ast::u32 int_finish = a.its.top.at(7);
  const ast::u32 defined_finish = a.its.top.at(8);
  const ast::u32 invoke = a.its.top.at(9);
  const auto ret = a.get<ast::Return>(a.children(a.get<ast::Compound>(a.body(invoke).tree).stmts)[0].id);
  const auto call = a.get<ast::Call>(ret.value.id);
  check(call.function == a.decl(first_finish).entity && call.function == a.decl(defined_finish).entity,
        "the selected overload shares the annotated declaration and definition");
  const auto finish = a.p->declaration_annotations(call.function);
  const auto different = a.p->declaration_annotations(a.decl(int_finish).entity);
  check(finish.size() == 3 && different.size() == 1, "annotations remain on their selected overload");
  if (finish.size() == 3 && different.size() == 1) {
    check(finish[0].type == role.type && different[0].type == other.type &&
              finish[0].value == different[0].value, "different enums may have equal underlying values");
    check(finish[0].item == finish[1].item && finish[0].offset < finish[1].offset,
          "equal constants on one declaration preserve distinct source positions");
    check(a.w.types.is(finish[2].type, Builtin::int_) && a.w.values.as_signed(finish[2].value) == 7,
          "a call in the payload is evaluated");
    check(a.ins.seqs.size(a.decl(first_finish).annotations) == 2 &&
              a.ins.seqs.size(a.decl(defined_finish).annotations) == 1,
          "each declaration exposes just its written occurrences");
  }
}

void destructor_specialization_declarations() {
  Analysed a(R"cpp(
template<class T> struct Cell { ~Cell() {} };
template<> Cell<int>::~Cell() {}
template<> inline Cell<char>::~Cell() {}
template<> Cell<long>::~Cell();
template<> Cell<long>::~Cell() {}
)cpp");
  const bool clean = a.pre.diags.empty() && a.diags().empty();
  check(clean, "explicit destructor declarations and definitions select their class member");
  if (!clean) return;

  using namespace sema::decl_flag;
  constexpr auto special_definition = specialization | definition | member | destructor;
  const auto noninline = a.decl(a.its.top.at(1));
  const auto inlined = a.decl(a.its.top.at(2));
  const auto declaration = a.decl(a.its.top.at(3));
  const auto defined = a.decl(a.its.top.at(4));
  const auto owner_argument = [&](const ast::DeclSema& d) -> std::optional<Builtin> {
    const auto& owner = a.w.entities.rec(a.w.entities.rec(d.entity).scope);
    if (owner.args.size() != 1 || owner.args.front().kind != ast::TemplateArgKind::type) return std::nullopt;
    return a.w.types.builtin_of(owner.args.front().type);
  };
  check(owner_argument(noninline) == Builtin::int_ && owner_argument(inlined) == Builtin::char_ &&
            owner_argument(defined) == Builtin::long_,
        "each destructor specialization belongs to the selected class instance");
  check(noninline.flags == special_definition, "the non-inline specialization keeps its written flags");
  check(inlined.flags == (special_definition | inline_), "a written inline specialization is inline");
  check(declaration.flags == (specialization | member | destructor) && defined.flags == special_definition &&
            declaration.entity == defined.entity,
        "a written specialization declaration and definition share an entity");
}

void qualified_template_annotation() {
  Analysed a(R"cpp(
namespace effects {
template<class...> struct Set {};
template<class> struct Contract {};
}
namespace fx = effects;
struct [[=1]] Read { unsigned flags : 3; };
[[=fx::Contract<fx::Set<Read>>{}]] int read();
)cpp");
  const bool clean = a.pre.diags.empty() && a.diags().empty();
  check(clean, "a namespace-qualified template annotation and an annotated bit-field class are valid");
  if (!clean) return;

  const auto fn = a.decl(a.its.top.back());
  const auto annotations = a.p->declaration_annotations(fn.entity);
  check(annotations.size() == 1, "one annotation is attached to the function");
  if (annotations.size() != 1) return;

  const auto& annotation = annotations.front();
  const bool aggregate = a.ins.values.is<ast::VAggregate>(annotation.value);
  check(aggregate && a.w.types.is_class(annotation.type), "the payload is a typed class constant");
  if (!aggregate || !a.w.types.is_class(annotation.type)) return;
  const auto klass = a.w.entities.rec(a.w.types.class_of(annotation.type));
  check(klass.templ != ast::EntityId::none && a.ins.names.spelling(klass.name) == "Contract" &&
            a.ins.values.get<ast::VAggregate>(annotation.value).type == annotation.type,
        "the annotated payload retains the concrete namespace class specialization");
}

void parenthesized_annotation_payloads() {
  Analysed a(R"cpp(
int unrelated;
struct Tag { int n; };
[[=Tag{7}, =(Tag{7}), =((Tag{7})),
  =true, =(true), =((true)),
  =7, =(7), =((7))]] void f();
)cpp");
  const bool clean = a.pre.diags.empty() && a.diags().empty();
  check(clean, "parenthesized annotation payloads are constant expressions");
  if (!clean) return;

  const auto annotations = a.p->declaration_annotations(a.decl(a.its.top.back()).entity);
  check(annotations.size() == 9, "all written annotation payloads are retained");
  if (annotations.size() != 9) return;

  const auto tag = a.decl(a.its.top.at(1)).type;
  const bool aggregate = a.ins.values.is<ast::VAggregate>(annotations[0].value);
  check(aggregate && a.ins.values.get<ast::VAggregate>(annotations[0].value).type == tag,
        "the aggregate constant carries the Tag type");

  const auto payloads = std::span{annotations};
  auto same_payload = [](std::span<const ast::DeclarationAnnotation> occurrences, ast::QualType type) {
    return std::ranges::all_of(occurrences, [&](const auto& occurrence) {
      return occurrence.type == type && occurrence.value == occurrences.front().value;
    });
  };
  check(same_payload(payloads.subspan(0, 3), tag), "parentheses preserve the aggregate annotation type and value");
  check(same_payload(payloads.subspan(3, 3), a.w.types.builtin(Builtin::bool_)),
        "parentheses preserve the boolean annotation type and value");
  check(same_payload(payloads.subspan(6, 3), a.w.types.builtin(Builtin::int_)),
        "parentheses preserve the integer annotation type and value");
}

void invalid_declaration_annotations() {
  using sema::Diag;
  struct Witness {
    std::string_view source;
    Diag diagnostic;
  };
  for (const Witness& witness : {
           Witness{"int runtime(); [[=runtime()]] void f();", Diag::not_constant},
           Witness{"[[=void()]] void f();", Diag::annotation_invalid_type},
           Witness{R"cpp([[="literal"]] void f();)cpp", Diag::annotation_invalid_type},
           Witness{"struct Tag { mutable int value; }; [[=Tag{3}]] void f();", Diag::annotation_invalid_type},
           Witness{"int [[=1]] f();", Diag::attributes_not_allowed},
           Witness{"static [[=1]] int f();", Diag::attributes_not_allowed},
           Witness{"int * [[=1]] f();", Diag::attributes_not_allowed},
           Witness{"consteval int f() { return 1; } [[=&f]] void g();", Diag::annotation_invalid_type},
           Witness{"constexpr int n=1; struct R { const int& r; }; [[=R{n}]] void f();", Diag::annotation_not_supported},
           Witness{"[[nodiscard, =3]] int f();", Diag::annotation_mixed_list},
           Witness{"[[=3, nodiscard]] int f();", Diag::annotation_mixed_list},
           Witness{"struct C { friend void f [[=1]] (); };", Diag::attributes_not_allowed},
           Witness{"[[=1]] struct Unattached {};", Diag::attributes_not_allowed},
       }) {
    auto diagnostics = Analysed(witness.source).diags();
    check(std::ranges::any_of(diagnostics, [&](const auto& d) { return d.id == sema::diag_id(witness.diagnostic); }),
          witness.source);
  }
}

void unsupported_bit_fields() {
  for (std::string_view source : {
           "struct F { unsigned a : 0; };",
           "struct F { unsigned a : -1; };",
           "struct F { unsigned a : 3.0; };",
           "int n; struct F { unsigned a : n; };",
           "struct F { unsigned : -1; };",
           "struct F { const unsigned : 1; };",
           "struct F { unsigned : 1 = 0; };",
           "union F { unsigned : 1; };",
           "struct F { unsigned (a) : 1; };",
           "struct F { volatile int a : 1; };",
           "using I = const int; struct F { I a : 1; };",
           "struct F { static int a : 1; };",
           "struct F { unsigned a : 1 = 1; };",
           "union F { unsigned a : 33; };",
           "union F { long a : 1; };",
           "typedef union { unsigned a : 1; } F;",
           "struct Outer { union { unsigned a : 1; } value; };",
           "struct B {}; struct F : B { unsigned a : 1; };",
           "template<class T> struct F { unsigned a : 1; };",
           "struct F { template<class T> unsigned a : 1; };",
           "struct __attribute__((packed)) F { unsigned a : 1; };"}) {
    check(!Analysed(source).diags().empty(), source);
  }
  check(Analysed("union F { unsigned a : 1; };").diags().empty(), "named union bit-field (#4850)");
  // #4856. [class.union.general], [basic.life], [expr.const].
  // A path to an inactive variant is distinct from a one-past pointer.
  const auto reason = [](const std::string& source, interp::Reason expected) {
    Analysed a(source);
    const auto diagnostics = a.diags();
    check(a.pre.diags.empty() && diagnostics.size() == 1 &&
          diagnostics.front().id == sema::diag_id(sema::Diag::not_constant) &&
          a.p->byte_offset(diagnostics.front().at) == source.rfind(" = ") + 3 &&
          diagnostics.front().args.size() == 1 &&
          diagnostics.front().args.front().raw == sema::reason_arg({expected, 0, {}}), source);
  };
  for (const std::string declaration : {"union F { int a; unsigned b; }; ",
                                        "union F { int a : 3; unsigned b : 3; }; "}) {
    const auto direct = declaration + "constexpr F f{-1}; ";
    const auto nested = declaration + "struct Box { int key; F value; }; constexpr Box box{7, {-1}}; ";
    check(Analysed(direct + "static_assert(f.a == -1);").diags().empty(), "active signed union member");
    check(Analysed(nested + "static_assert(box.value.a == -1);").diags().empty(), "nested active signed member");
    reason(direct + "constexpr unsigned n = f.b;", interp::Reason::inactive_union_member);
    reason(nested + "constexpr unsigned n = box.value.b;", interp::Reason::inactive_union_member);
  }
  const std::string aggregate = "struct S { int x; }; union U { int i; S s; }; constexpr U u{1}; ";
  reason(aggregate + "constexpr int n = u.s.x;", interp::Reason::inactive_union_member);
  check(!Analysed(aggregate + "static_assert(&u.s + 1 == &u.s);").diags().empty(),
        "an inactive aggregate cannot have zero stride");
  reason("constexpr int values[1] = {7}; constexpr int n = values[1];", interp::Reason::past_end_access);
  check(Analysed("struct F { unsigned a : 33; };").diags().empty(), "an over-width unsigned bit-field");
  check(Analysed("struct F { long a : 1; };").diags().empty(), "a long bit-field");
  check(Analysed("struct F { unsigned : 1, : 0; char c; };").diags().empty(), "unnamed bit-fields (#307)");
  check(Analysed("struct F { unsigned a : 3; unsigned b : 5; }; constexpr F f{3, 4}; static_assert(f.a == 3 && f.b == 4);").diags().empty(),
        "constexpr bit-field evaluation");
  check(Analysed(R"cpp(
struct Inner { int a : 3; unsigned b : 3; };
struct Outer { int x : 5; Inner in; };
constexpr int test_nested() {
  Outer o{15, {-1, 7u}};
  o.in.a = 7;   // 3-bit signed wraps to -1
  o.in.b = 11u; // 3-bit unsigned masks to 3
  return o.x * 100 + o.in.a * 10 + static_cast<int>(o.in.b);
}
static_assert(test_nested() == 1493);
constexpr int test_array() {
  Inner arr[2] = {{-1, 7u}, {3, 5u}};
  arr[1].a = 4;   // 3-bit signed wraps to -4
  arr[0].b = 9u;  // 3-bit unsigned masks to 1
  return arr[0].a * 100 + static_cast<int>(arr[0].b) * 10 + arr[1].a;
}
static_assert(test_array() == -94);
struct Mixed { int a : 3; int b; };
constexpr int test_mixed() {
  Mixed arr[2] = {{1, 2}, {3, 4}};
  return arr[0].a + arr[0].b + arr[1].a + arr[1].b;
}
static_assert(test_mixed() == 10);
struct Mixed2 { int b; int a : 3; };
constexpr int test_mixed2() {
  Mixed2 arr[1] = {{1, 2}};
  return arr[0].b + arr[0].a;
}
static_assert(test_mixed2() == 3);
constexpr int test_partial_zero() {
  Inner arr[2] = {{1}};
  return arr[0].a + static_cast<int>(arr[0].b) + arr[1].a + static_cast<int>(arr[1].b);
}
static_assert(test_partial_zero() == 1);
constexpr int test_cross_elem_read() {
  Inner arr[2] = {{-1, 7u}, {arr[0].a, 5u}};
  return arr[1].a * 10 + static_cast<int>(arr[1].b);
}
static_assert(test_cross_elem_read() == -5);
struct WithArr { int a : 3; int arr[2]; };
constexpr int test_with_arr() {
  WithArr w{1, {2, 3}};
  return w.a + w.arr[0] + w.arr[1];
}
static_assert(test_with_arr() == 6);
)cpp").diags().empty(),
        "constexpr nested, array, mixed, partial-zeroed, and cross-element bit-field evaluation");
  check(!Analysed(R"cpp(
struct Bf { int a : 3; };
constexpr int bad_null_bf() {
  Bf* p = nullptr;
  p->a = 1;
  return 0;
}
constexpr int v = bad_null_bf();
)cpp").diags().empty(),
        "constexpr null-pointer bit-field write is rejected");
  check(!Analysed(R"cpp(
struct Bf { int a : 3; };
constexpr int bad_past_end_bf() {
  Bf a[2] = {{1}, {2}};
  (&a[2])->a = 1;
  return 0;
}
constexpr int v = bad_past_end_bf();
)cpp").diags().empty(),
        "constexpr past-the-end bit-field write is rejected");
  check(Analysed(R"cpp(
struct BiHolder { _BitInt(16) m{}; int g() { return 2; } };
int test_bitint_locals(_BitInt(16) a) {
  _BitInt(16) b;
  b = {};
  _Complex double c{};
  unsigned _BitInt(37) d{};
  BiHolder h{};
  (void)a; (void)b; (void)c; (void)d;
  return h.g();
}
)cpp").diags().empty(),
        "_BitInt value-initialization and multiple _BitInt/_Complex locals in one function body");
  check(!Analysed("alignas(1ULL << 32) int too_aligned = 0;").diags().empty(),
        "alignas exceeding 2^29 is rejected instead of truncating to zero");
  for (std::string_view source : {
           "unsigned* test(F& f) { return &(f.a); }",
           "unsigned* test(F& f) { return &(f.a = 1); }",
           "unsigned* test(F& f) { return &(++f.a); }",
           "auto test(F& f) { return sizeof((0, f.a)); }",
           "unsigned& test(F& f) { return f.a; }",
           "int test(F& f) { const unsigned& r = f.a; return r; }",
           "unsigned test(volatile F& f) { return f.a; }",
           "void test(bool b, F& f) { (b ? f.a : f.b) = 1; }"}) {
    check(!Analysed("struct F { unsigned a : 3; unsigned b : 5; }; " + std::string(source)).diags().empty(), source);
  }
}

void builtin_type_specifiers() {
  // [dcl.type.general] and [dcl.type.simple]: the written order leaves the type unchanged.
  using ast::Cv;
  constexpr struct {
    std::string_view spelling;
    Builtin builtin;
    Cv cv = Cv::none;
  } valid[] = {
      {"unsigned int long long", Builtin::unsigned_long_long},
      {"long const unsigned long volatile int", Builtin::unsigned_long_long, Cv::const_volatile},
      {"int long long signed", Builtin::long_long},
      {"int long unsigned", Builtin::unsigned_long},
      {"signed long", Builtin::long_},
      {"int unsigned short", Builtin::unsigned_short},
      {"short int signed", Builtin::short_},
      {"unsigned", Builtin::unsigned_int},
      {"signed", Builtin::int_},
      {"double long", Builtin::long_double},
      {"long double", Builtin::long_double},
      {"float", Builtin::float_},
      {"double", Builtin::double_},
      {"void", Builtin::void_},
      {"char", Builtin::char_},
      {"char signed", Builtin::signed_char},
      {"unsigned char", Builtin::unsigned_char},
      {"bool", Builtin::bool_},
      {"wchar_t", Builtin::wchar_t_},
      {"char8_t", Builtin::char8_t_},
      {"char16_t", Builtin::char16_t_},
      {"char32_t", Builtin::char32_t_},
      {"signed __int128", Builtin::int128},
      {"__int128 unsigned", Builtin::unsigned_int128},
      {"_Float16", Builtin::float16},
  };
  for (const auto& [spelling, builtin, cv] : valid) {
    Analysed a(std::format("extern {}* value;", spelling));
    const bool valid_declaration = a.pre.diags.empty() && a.diags().empty();
    check(valid_declaration && a.decl(0).type == ast::pointer_to(a.ins, ast::builtin(a.ins, builtin, cv)), spelling);
  }

  Analysed extensions(R"cpp(
extern long _Complex double complex_value;
extern _BitInt(17) unsigned bit_value;
extern signed _BitInt(17) signed_bit_value;
static_assert(__is_same(decltype(complex_value), long double _Complex));
static_assert(__is_same(decltype(bit_value), unsigned _BitInt(17)));
static_assert(__is_same(decltype(signed_bit_value), _BitInt(17)));
)cpp");
  check(extensions.pre.diags.empty() && extensions.diags().empty(), "complex and bit-precise type extensions");

  for (std::string_view invalid : {"int const int", "unsigned unsigned int", "long long long", "long double long",
                                  "long long double", "unsigned signed int", "short long int", "float int",
                                  "unsigned char16_t", "char32_t long", "long __int128", "__int128 __int128"}) {
    Analysed a(std::format("extern {} broken;\nextern double long following;\n"
                           "static_assert(__is_same(decltype(following), long double));", invalid));
    const auto diagnostics = a.diags();
    check(diagnostics.size() == 1 && diagnostics.front().id == sema::diag_id(sema::Diag::conflicting_specifiers) &&
              a.p->byte_offset(diagnostics.front().at) == 0,
          invalid);
  }

  Analysed duplicate("extern int const const value;\nstatic_assert(__is_same(decltype(value), const int));");
  const auto diagnostics = duplicate.diags();
  check(diagnostics.size() == 1 && diagnostics.front().id == sema::diag_id(sema::Diag::duplicate_specifier) &&
            duplicate.p->byte_offset(diagnostics.front().at) == 17,
        "diagnose the second const and recover the qualified type");
}

void common_binary_operator_table() {
  using lex::Tk;
  using Precedence = sema::BinaryPrecedence;
  using CppOp = sema::Sema::BinOp;
  using ast::BinaryOp;
  using ast::OrderedOp;
  struct Operator {
    Tk token;
    Precedence precedence;
    CppOp cpp;
    std::variant<BinaryOp, OrderedOp> c;
  };
  constexpr std::array operators{
      Operator{Tk::star, Precedence::multiplicative, CppOp::mul, BinaryOp::mul},
      Operator{Tk::slash, Precedence::multiplicative, CppOp::div, BinaryOp::div},
      Operator{Tk::percent, Precedence::multiplicative, CppOp::rem, BinaryOp::rem},
      Operator{Tk::plus, Precedence::additive, CppOp::add, BinaryOp::add},
      Operator{Tk::minus, Precedence::additive, CppOp::sub, BinaryOp::sub},
      Operator{Tk::lessless, Precedence::shift, CppOp::shl, BinaryOp::shl},
      Operator{Tk::greatergreater, Precedence::shift, CppOp::shr, BinaryOp::shr},
      Operator{Tk::less, Precedence::relational, CppOp::lt, BinaryOp::lt},
      Operator{Tk::greater, Precedence::relational, CppOp::gt, BinaryOp::gt},
      Operator{Tk::lessequal, Precedence::relational, CppOp::le, BinaryOp::le},
      Operator{Tk::greaterequal, Precedence::relational, CppOp::ge, BinaryOp::ge},
      Operator{Tk::equalequal, Precedence::equality, CppOp::eq, BinaryOp::eq},
      Operator{Tk::exclaimequal, Precedence::equality, CppOp::ne, BinaryOp::ne},
      Operator{Tk::amp, Precedence::bitwise_and, CppOp::bit_and, BinaryOp::bit_and},
      Operator{Tk::caret, Precedence::bitwise_xor, CppOp::bit_xor, BinaryOp::bit_xor},
      Operator{Tk::pipe, Precedence::bitwise_or, CppOp::bit_or, BinaryOp::bit_or},
      Operator{Tk::ampamp, Precedence::logical_and, CppOp::logical_and, OrderedOp::logical_and},
      Operator{Tk::pipepipe, Precedence::logical_or, CppOp::logical_or, OrderedOp::logical_or},
  };
  for (const auto& [token, precedence, cpp, c] : operators) {
    const auto shared = sema::common_binary_operator(token);
    check(shared && shared->precedence == precedence && shared->cpp_op == cpp && shared->c_op == c,
          std::format("the common operator '{}' has the standard rank and both identities", lex::spelling(token)));
    // [expr.shift], [expr.log.and], [expr.log.or] require sequencing in C++.
    const auto op = sema::Sema::unsequenced_binary_op(cpp);
    const auto* expected = precedence == Precedence::shift ? nullptr : std::get_if<BinaryOp>(&c);
    check(expected ? op == *expected : op == std::nullopt,
          std::format("the unsequenced AST mapping for '{}'", lex::spelling(token)));
  }
  for (auto cpp : {CppOp::comma, CppOp::spaceship, CppOp::dot_star, CppOp::arrow_star})
    check(sema::Sema::unsequenced_binary_op(cpp) == std::nullopt,
          "comma, three-way comparison and member-pointer access need separate handling");

  constexpr std::array precedence{
      Precedence::logical_or, Precedence::logical_and, Precedence::bitwise_or, Precedence::bitwise_xor,
      Precedence::bitwise_and, Precedence::equality, Precedence::relational, Precedence::three_way,
      Precedence::shift, Precedence::additive, Precedence::multiplicative, Precedence::member_pointer,
  };
  check(std::ranges::adjacent_find(precedence, std::greater_equal{}) == precedence.end(),
        "the binary operator ranks increase from logical or through C++ member pointers");

  for (auto token : {Tk::periodstar, Tk::arrowstar, Tk::spaceship, Tk::comma, Tk::equal, Tk::plusequal,
                     Tk::r_paren, Tk::identifier})
    check(!sema::common_binary_operator(token),
          std::format("'{}' is outside the common binary operator table", lex::spelling(token)));
}

void binary_operator_precedence() {
  // [expr.mul] through [expr.log.or]: adjacent precedence levels and left association.
  Analysed ordinary(R"cpp(
static_assert(18 / 3 * 2 % 5 == 2);
static_assert(9 - 3 - 2 + 1 == 5);
static_assert((2 + 1 << 2) == 12);
static_assert((32 >> 2 >> 1) == 4);
static_assert(!(1 << 2 < 4));
static_assert(2 < 3 == 1);
static_assert(!(3 < 3) && 3 <= 3 && !(3 > 3) && 3 >= 3);
static_assert(3 > 2 && 2 != 3);
static_assert((2 & 3 == 2) == 0);
static_assert((2 ^ 3 & 1) == 3);
static_assert((1 | 1 ^ 1) == 1);
static_assert(!(2 | 0 && 0));
static_assert(1 || 0 && 0);
static_assert(__is_same(decltype(1 < 2), bool));
static_assert(__is_same(decltype(1 && 2), bool));
)cpp");
  check(ordinary.pre.diags.empty() && ordinary.diags().empty(), "standard C++ binary operator precedence and types");

  Analysed cxx_only(R"cpp(
struct Entry { int number; };
constexpr Entry entry{3};
constexpr int Entry::*member = &Entry::number;
static_assert(__is_same(decltype(entry.*member * 2), int));
static_assert(__is_same(decltype((&entry)->*member + 2), int));

struct Rank { int value; };
constexpr int operator<=>(Rank left, Rank right) { return left.value - right.value; }
static_assert(Rank{1} <=> Rank{2} < 0);

template<int N> struct Count {};
template<class T> struct Wrap {};
using Nested = Wrap<Wrap<Count<(16 >> 2)>>>;
static_assert(__is_same(Nested, Wrap<Wrap<Count<4>>>));
static_assert((2 bitand 3) == 2 and (2 xor 3) == 1 and (0 or 1));
)cpp");
  check(cxx_only.pre.diags.empty() && cxx_only.diags().empty(),
        "member pointers, spaceship, template closers and alternative spellings");

  Analysed nonmember_operand("struct Entry { int number; }; int bad(Entry entry) { return entry .* 1; }");
  check(nonmember_operand.pre.diags.empty() && nonmember_operand.diags().size() == 1,
        "a C++ member-pointer operator rejects an integer right operand");
}

void gnu_pointer_qualifiers() {
  Analysed a(R"cpp(
#define HEADER_RESTRICT __restrict
int read_value(const int* HEADER_RESTRICT value);
#undef HEADER_RESTRICT

using Reader = int (*)(const int* __restrict__);
static_assert(__is_same(decltype(&read_value), Reader));

extern int* __restrict const volatile qualified;
static_assert(__is_const(decltype(qualified)));
static_assert(__is_volatile(decltype(qualified)));

extern int* __restrict__ * const __restrict nested;
void unnamed(void* __restrict);

int restrict = 1;
int use(const int* __restrict input) {
  const int* __restrict__ copy = input;
  return *copy + restrict;
}
)cpp");
  check(a.pre.diags.empty() && a.diags().empty(), "GNU pointer qualifiers through preprocessing and parsing");

  for (std::string_view invalid : {"int __restrict scalar;", "int* trailing __restrict;", "int __restrict__;"})
    check(!Analysed(invalid).diags().empty(), invalid);

  auto function = Analysed("extern int (* __restrict__ function_ptr)();").diags();
  check(function.size() == 1 && function.front().id == sema::diag_id(sema::Diag::restrict_function_pointer),
        "the qualifier cannot apply directly to a pointer to function");
  auto duplicate = Analysed("extern int* __restrict __restrict__ pointer;").diags();
  check(duplicate.size() == 1 && duplicate.front().id == sema::diag_id(sema::Diag::duplicate_specifier),
        "the two spellings count as one qualifier");
}

void constants() {
  Analysed a(
      "const int N = 2 + 3;\n"
      "int arr[N];\n"
      "long big = 1L << 40;\n"
      "const char* s = \"ab\";\n"
      "unsigned u = -1;\n"
      "int z;\n");
  check(a.diags().empty(), "no diagnostics");
  auto value = [&](ast::u32 k) {
    auto d = a.get<ast::Declarator>(a.children(a.get<ast::DeclGroup>(a.item(k).tree).declarators)[0].id);
    return d.value;
  };
  check(a.w.values.rec(value(0)).bits == 5, "N = 5");
  check(a.spell(a.decl(1).type) == "int[5]", "the bound is N");
  check(a.w.values.rec(value(2)).bits == (1ull << 40), "1L << 40");
  const sema::ValueRec& s = a.w.values.rec(value(3));
  check(s.kind == sema::ValueKind::address && a.w.values.rec(s.base).kind == sema::ValueKind::string,
        "s points to a string literal object");
  check(a.w.values.rec(value(4)).bits == 0xffffffffu, "-1 converted to unsigned");
  check(value(5) == sema::ConstId::none, "zero-initialized");
  check(a.decl(0).linkage == ast::Linkage::internal && a.decl(2).linkage == ast::Linkage::external,
        "a const variable has internal linkage");
}

void assignment_operators() {
  using lex::Tk;
  using AsgOp = sema::Sema::AsgOp;
  using ast::AssignOp;
  struct Case {
    Tk token;
    AsgOp sema;
    AssignOp ast;
  };
  constexpr Case cases[] = {
      {Tk::equal, AsgOp::assign, AssignOp::assign},
      {Tk::starequal, AsgOp::mul, AssignOp::mul},
      {Tk::slashequal, AsgOp::div, AssignOp::div},
      {Tk::percentequal, AsgOp::rem, AssignOp::rem},
      {Tk::plusequal, AsgOp::add, AssignOp::add},
      {Tk::minusequal, AsgOp::sub, AssignOp::sub},
      {Tk::lesslessequal, AsgOp::shl, AssignOp::shl},
      {Tk::greatergreaterequal, AsgOp::shr, AssignOp::shr},
      {Tk::ampequal, AsgOp::bit_and, AssignOp::bit_and},
      {Tk::caretequal, AsgOp::bit_xor, AssignOp::bit_xor},
      {Tk::pipeequal, AsgOp::bit_or, AssignOp::bit_or},
  };

  // [expr.assign] defines the written operators. Their nonassigning forms remain separate.
  std::string source = "void f(int left, int right) { ";
  for (const auto& test : cases) {
    const auto spelling = lex::spelling(test.token);
    check(sema::assignment_operator(test.token) == test.sema, spelling);
    check(sema::Sema::assignment_node_operator(test.sema) == test.ast, spelling);
    source += std::format("left {} right; ", spelling);
  }
  source += '}';
  for (std::size_t i = 0; i < lex::tk_count; ++i) {
    const auto token = static_cast<Tk>(i);
    if (!std::ranges::contains(cases, token, &Case::token))
      check(!sema::assignment_operator(token), lex::name(token));
  }

  Analysed a(source);
  const bool valid = a.pre.diags.empty() && a.diags().empty() && a.its.top.size() == 1;
  check(valid, "C++ accepts every written assignment operator");
  if (!valid) return;
  const auto stmts = a.children(a.get<ast::Compound>(a.body(0).tree).stmts);
  check(stmts.size() == std::size(cases), "one statement per assignment operator");
  if (stmts.size() != std::size(cases)) return;
  for (std::size_t i = 0; i < std::size(cases); ++i) {
    const auto spelling = lex::spelling(cases[i].token);
    const bool expression_statement = a.is<ast::ExprStmt>(stmts[i].id);
    check(expression_statement, spelling);
    if (!expression_statement) continue;
    const auto expr = a.get<ast::ExprStmt>(stmts[i].id).expr.id;
    check(a.is<ast::Assign>(expr) && a.get<ast::Assign>(expr).op == cases[i].ast, spelling);
  }
}

void assignments() {
  Analysed a("void f() { char c = 1; c += 1; c <<= 2; c = 3; }");
  check(a.diags().empty(), "no diagnostics");
  auto stmts = a.children(a.get<ast::Compound>(a.body(0).tree).stmts);
  auto add = a.get<ast::Assign>(a.get<ast::ExprStmt>(stmts[1].id).expr.id);
  check(add.op == ast::AssignOp::add && a.w.types.is(add.computation, Builtin::int_) &&
            a.w.types.is(add.info.type, Builtin::char_) && add.info.category == ast::ValueCategory::lvalue,
        "c += 1 is computed in int and is an lvalue of type char");
  auto shl = a.get<ast::Assign>(a.get<ast::ExprStmt>(stmts[2].id).expr.id);
  check(a.w.types.is(shl.computation, Builtin::int_), "c <<= 2 is computed in the promoted type");
  auto set = a.get<ast::Assign>(a.get<ast::ExprStmt>(stmts[3].id).expr.id);
  check(a.get<ast::ImplicitConversion>(set.rhs.id).conversion == ConversionKind::integral, "3 converted to char");
  auto decl = a.get<ast::DeclStmt>(stmts[0].id);
  auto var = a.get<ast::LocalVar>(a.children(decl.decls)[0].id);
  check(var.local == 0 && a.ins.seqs.at(a.body(0).locals, 0).decl == a.children(decl.decls)[0].id,
        "the local's record names its declaration");
}

void diagnostics() {
  Analysed a("int main() {\n  return x;\n}\nvoid h() { return 1; }\n");
  auto ds = a.diags();
  check(ds.size() == 2, "two diagnostics");
  check(ds[0].id == sema::diag_id(sema::Diag::undeclared) && ds[0].at.offset == 6,
        "undeclared x, located item-relative: 'int main ( ) { return' are offsets 0-5");
  check(a.ins.names.spelling(ast::NameId(ast::u32(ds[0].args[0].raw))) == "x", "the name is the argument");
  check(ds[1].id == sema::diag_id(sema::Diag::return_value_in_void), "return 1 in a void function");
  check(a.p->byte_offset(ds[0].at) == 22, "rendered to the byte offset of x");
  // Beyond the subset: one diagnostic for the class (elaborated base-specifier not supported),
  // none for its members, and no crash while its declared names get placeholder records.
  Analysed c("template <class B> struct S : struct B { int x; }; int y = 1;");
  check(c.diags().size() == 1 && c.diags()[0].id == sema::diag_id(sema::Diag::not_supported), "unsupported base: one diagnostic");
  // Base-specifier pack expansion (#1645) succeeds with zero diagnostics.
  Analysed bp("struct A { int a; }; struct B { int b; }; template <class... Bs> struct S : Bs... { int x; }; S<> s0; S<A, B> s2;");
  check(bp.diags().empty(), "base pack: no diagnostics");
  // A struct's member missing its `;` is one diagnostic, in the member's item.
  Analysed d("struct S { int x }; int y = 1;");
  check(d.diags().size() == 1 && d.diags()[0].id == sema::diag_id(sema::Diag::expected_token), "struct: one diagnostic");
}

void control_flow() {
  Analysed a("int f(int n) { int s = 0; for (int i = 0; i < n; ++i) { if (i) continue; s += i; } "
             "while (n) { n--; break; } do s++; while (s < 3); return s > 0 ? s : -s; }");
  check(a.diags().empty(), "no diagnostics");
  auto stmts = a.children(a.get<ast::Compound>(a.body(0).tree).stmts);
  check(stmts.size() == 5, "five statements");
  auto loop = a.get<ast::For>(stmts[1].id);
  check(a.is<ast::DeclStmt>(loop.init.id) && a.is<ast::Binary>(loop.condition.id) && a.is<ast::Unary>(loop.increment.id),
        "for: declaration, condition, increment");
  auto w = a.get<ast::While>(stmts[2].id);
  check(a.get<ast::ImplicitConversion>(w.condition.id).conversion == ConversionKind::boolean,
        "while (n): n converted to bool");
  check(a.is<ast::Do>(stmts[3].id), "do statement");
  auto cond = a.get<ast::Conditional>(a.get<ast::Return>(stmts[4].id).value.id);
  check(a.w.types.is(cond.info.type, Builtin::int_) && cond.info.category == ast::ValueCategory::prvalue,
        "s > 0 ? s : -s is an int prvalue");
  check(a.ins.seqs.size(a.body(0).locals) == 3, "n, s and i");
}

void checked_scalar_conversions() {
  Analysed a(R"cpp(
struct NarrowField { unsigned bits : 3; };
int promote_field(const NarrowField& field) { return +field.bits; }
bool pointer_truth(const int* value) { return value; }
struct ConstantMember { static const int value = 271; };
int read_member() { return ConstantMember::value; }
bool wide_signed_truth(long value) { return value; }
enum Lane : unsigned long { wide_lane = 1UL << 40 };
static_assert(wide_lane + 1 == (1UL << 40) + 1);
)cpp");
  check(a.diags().empty(), "bit-field promotion, pointer truth, non-odr-use and enum folding");
  auto returned = [&](ast::u32 top) {
    const auto compound = a.get<ast::Compound>(a.body(a.its.top.at(top)).tree);
    return a.get<ast::Return>(a.children(compound.stmts).at(0).id).value;
  };
  const auto result = returned(1);
  const auto plus = a.get<ast::Unary>(result.id);
  const auto promotion = a.get<ast::ImplicitConversion>(plus.operand.id);
  const auto read = a.get<ast::ImplicitConversion>(promotion.operand.id);
  const auto member = a.get<ast::Member>(read.operand.id);
  check(result.at == 1 && plus.operand.at == 1 && promotion.operand.at == 0 && read.operand.at == 0,
        "implicit scalar conversions preserve the operand's relative token position");
  check(plus.op == ast::UnaryOp::plus && promotion.conversion == ConversionKind::integral &&
            a.w.types.is(promotion.info.type, Builtin::int_) && promotion.info.bit_width == 0 &&
            promotion.info.category == ast::ValueCategory::prvalue,
        "[conv.prom] the unsigned three-bit field promotes to int and loses its bit-field width");
  check(read.conversion == ConversionKind::lvalue_to_rvalue && a.w.types.is(read.info.type, Builtin::unsigned_int) &&
            read.info.bit_width == 3 && read.info.category == ast::ValueCategory::prvalue &&
            member.info.bit_width == 3 && member.info.category == ast::ValueCategory::lvalue,
        "[conv.lval] the read retains the field width for the ensuing promotion");
  const auto truth = a.get<ast::ImplicitConversion>(returned(2).id);
  const auto pointer = a.get<ast::ImplicitConversion>(truth.operand.id);
  check(truth.conversion == ConversionKind::boolean && truth.info.category == ast::ValueCategory::prvalue &&
            a.w.types.is(truth.info.type, Builtin::bool_) && truth.operand.at == 0 &&
            pointer.conversion == ConversionKind::lvalue_to_rvalue && a.spell(pointer.info.type) == "const int *" &&
            pointer.operand.at == 0 && a.get<ast::LocalRef>(pointer.operand.id).local == 0,
        "[conv.bool] pointer truth consumes the loaded pointer and has type bool");
  const auto folded = a.get<ast::Literal>(returned(4).id);
  check(a.w.types.is(folded.info.type, Builtin::int_) && folded.info.category == ast::ValueCategory::prvalue &&
            ast::int_bits(a.ins, folded.value) == ast::Bits128{271, 0},
        "[conv.lval] a non-odr-use has the constant value of the static member");
  const auto signed_truth = a.get<ast::ImplicitConversion>(returned(5).id);
  const auto signed_read = a.get<ast::ImplicitConversion>(signed_truth.operand.id);
  check(signed_truth.conversion == ConversionKind::boolean && a.w.types.is(signed_truth.info.type, Builtin::bool_) &&
            signed_read.conversion == ConversionKind::lvalue_to_rvalue &&
            a.w.types.is(signed_read.info.type, Builtin::long_),
        "[conv.bool] signed long truth has a full-width operand");
}

// Constant evaluation (#87): the diagnostics a program gets, by kind, in order.
std::vector<sema::Diag> kinds(std::string_view text) {
  Analysed a(text);
  std::vector<sema::Diag> r;
  for (const engine::Diagnostic& d : a.diags()) r.push_back(*sema::sema_diag_of(d.id));
  return r;
}

void constant_evaluation() {
  using enum sema::Diag;
  using V = std::vector<sema::Diag>;
  check(kinds("constexpr int f(int n) { return n <= 1 ? 1 : n * f(n - 1); }\nstatic_assert(f(5) == 120);").empty(),
        "constexpr recursion in a static_assert");
  check(kinds("static_assert(1 + 1 == 3, \"no\");") == V{static_assert_failed_message}, "a failed static_assert");
  // From the review of #87's first commit.
  check(kinds("constexpr int f() { volatile int x = 1; return x; }\nstatic_assert(f() == 1);") == V{not_constant},
        "a volatile read is not constant");
  check(kinds("const volatile int x = 1;\nstatic_assert(x == 1);") == V{not_constant},
        "a const volatile variable is not usable in constant expressions");
  check(kinds("int f(int n) { if consteval { return 1; } else { return n; } }").empty(), "if consteval with else");
  check(kinds("int f(int n) { if consteval { return 1; } else return n; }") == V{expected_token},
        "the statement after else must be compound ([stmt.if]/4)");
  check(kinds("consteval void cv() {}\nint main() { cv(); return 0; }").empty(),
        "an immediate invocation of a void consteval function");
  {
    // From the verification of the review fixes: the void invocation leaves no call behind.
    Analysed a("int g;\nconsteval void cv() { if !consteval { g = 1; } }\nint main() { cv(); return g; }");
    check(a.diags().empty(), "a void immediate invocation");
    auto stmts = a.children(a.get<ast::Compound>(a.body(2).tree).stmts);
    auto e = a.get<ast::ExprStmt>(stmts[0].id).expr.id;
    check(!a.is<ast::Call>(e), "the invocation is replaced, so cv's body does not run at run time");
  }
  check(kinds("int f() { int m = 1; constexpr int x = true ? 1 : m; constexpr int y = false && m; return x + y; }").empty(),
        "a local that is not usable, named but not evaluated");
  check(kinds("int f() { int m = 1; constexpr int x = m; return x; }") == V{not_constant},
        "a local that is not usable, evaluated");
  check(kinds("int f() { int m = 1; constexpr int x = (m = 2); return x; }") == V{not_constant},
        "a local that is not usable, modified");
  check(kinds("int g() { return 1; }\nconstexpr int (*fp)() = g;\nstatic_assert(&g != nullptr);\n"
              "static_assert(fp == &g);").empty(),
        "function addresses are constants");
  check(kinds("static_assert(true, u8\"x\");") == V{unevaluated_string}, "a message with an encoding prefix");
  check(kinds("static_assert(true, 2);") == V{expected_string_literal}, "a message that is not a string");
  check(kinds("constinit int f();") == V{constinit_function}, "constinit on a function");
  check(kinds("bool b = nullptr == nullptr;\nstatic_assert(nullptr == nullptr);").empty(), "nullptr == nullptr");
}

void handler_kinds() {
  Analysed a("void f() { try {} catch (int) {} catch (...) {} }");
  check(a.diags().empty(), "typed and catch-all handlers are valid");
  auto statements = a.children(a.get<ast::Compound>(a.body(0).tree).stmts);
  const auto handlers = a.children(a.get<ast::TryBlock>(statements[0].id).handlers);
  check(handlers.size() == 2 && handlers[0].id != handlers[1].id, "ordered handlers have distinct nodes");
  auto typed = a.get<ast::Handler>(handlers[0].id);
  auto catch_all = a.get<ast::Handler>(handlers[1].id);
  check(typed.kind == ast::HandlerKind::typed && a.w.types.is(typed.type, Builtin::int_), "unnamed typed handler");
  check(catch_all.kind == ast::HandlerKind::catch_all && a.w.types.is(catch_all.type, Builtin::void_),
        "catch-all handler with a stable type placeholder");
}

void constructor_function_try_block() {
  Analysed a("struct Object { int value; Object(int); }; "
             "Object::Object(int initial) try : value(initial) {} catch (...) { (void)initial; }");
  const bool clean = a.diags().empty();
  check(clean, "a constructor function-try-block retains its parameter in the handler");
  if (!clean) return;
  const auto root = a.body(a.its.top.at(1)).tree;
  const auto statements = a.children(a.get<ast::Compound>(root).stmts);
  const bool wrapped = statements.size() == 1 && a.is<ast::TryBlock>(statements.front().id);
  check(wrapped, "a constructor function-try-block has one protected region");
  if (!wrapped) return;
  const auto trial = a.get<ast::TryBlock>(statements.front().id);
  const auto protected_statements = a.children(a.get<ast::Compound>(trial.body.id).stmts);
  check(trial.constructor_or_destructor && protected_statements.size() == 2 &&
            a.is<ast::MemberInit>(protected_statements.front().id) && a.is<ast::Compound>(protected_statements.back().id),
        "the member initializer precedes the compound statement inside the protected region");
}

void coroutine_function_try_block() {
  // [dcl.fct.def.coroutine]/5: the function-body, its handlers included, is the replacement
  // body's own statement, so a handler runs with the promise and the parameter copies alive.
  Analysed a("namespace std { "
             "template <class R, class... A> struct coroutine_traits { using promise_type = typename R::promise_type; }; "
             "template <class P> struct coroutine_handle { static coroutine_handle from_promise(P&) noexcept { return {}; } "
             "static coroutine_handle from_address(void*) noexcept { return {}; } }; "
             "struct suspend_never { bool await_ready() const noexcept { return true; } "
             "template <class H> void await_suspend(H) const noexcept {} void await_resume() const noexcept {} }; } "
             "struct Task { struct promise_type { Task get_return_object() { return {}; } "
             "std::suspend_never initial_suspend() noexcept { return {}; } "
             "std::suspend_never final_suspend() noexcept { return {}; } "
             "void return_void() {} void unhandled_exception() {} }; }; "
             "Task run(int value) try { co_return; } catch (...) { (void)value; }");
  const bool clean = a.diags().empty();
  check(clean, "a coroutine with a function-try-block is valid");
  if (!clean) return;
  const auto root = a.body(a.its.top.back()).tree;
  const bool coroutine = a.is<ast::CoroutineBody>(root);
  check(coroutine, "the coroutine's replacement body is the root");
  if (!coroutine) return;
  const auto parts = a.children(a.get<ast::CoroutineBody>(root).parts);
  const auto body = parts.at(std::to_underlying(ast::CoroutinePart::body)).id;
  const auto statements = a.children(a.get<ast::Compound>(body).stmts);
  check(statements.size() == 1 && a.is<ast::TryBlock>(statements.front().id) &&
            !a.get<ast::TryBlock>(statements.front().id).constructor_or_destructor,
        "the function-try-block, handlers included, is the coroutine's function-body");
}

void class_trivial_copyability() {
  using enum sema::CopyOperation;
  using Operations = std::array<sema::CopyOperation, 4>;
  struct Witness {
    std::string_view label;
    std::string_view source;
    ast::u32 top_level_class;
    std::optional<bool> expected;
    // Copy construction, move construction, copy assignment, move assignment.
    std::optional<Operations> operations = std::nullopt;
  };
  const Witness witnesses[] = {
      {"plain class", "struct Value { int payload; };", 0, true,
       Operations{eligible_trivial, eligible_trivial, eligible_trivial, eligible_trivial}},
      {"user-provided ordinary constructor", "struct Value { Value() {} int payload; };", 0, true},
      {"default member initializer", "struct Value { int payload = 17; };", 0, true},
      {"scalar union", "union Value { unsigned bits; int code; };", 0, true},
      {"member pointer field", "struct Owner; struct Value { int Owner::*payload; };", 1, true},
      {"lvalue-reference field", "struct Value { int& payload; };", 0, true,
       Operations{eligible_trivial, eligible_trivial, ineligible, ineligible}},
      {"rvalue-reference field", "struct Value { int&& payload; };", 0, true,
       Operations{ineligible, eligible_trivial, ineligible, ineligible}},
      {"only copy assignment is eligible", "struct Value { Value(const Value&) = delete; int payload; };", 0, true,
       Operations{ineligible, ineligible, eligible_trivial, ineligible}},
      {"first-declaration defaulted copy constructor",
       "struct Value { Value(const Value&) = default; int payload; };",
       0, true, Operations{eligible_trivial, ineligible, eligible_trivial, ineligible}},
      {"first-declaration defaulted copy assignment is the sole eligible operation",
       "struct Value { Value(const Value&) = delete; Value& operator=(const Value&) = default; int payload; };",
       0, true, Operations{ineligible, ineligible, eligible_trivial, ineligible}},
      {"const scalar array leaves no eligible operation",
       "struct Value { Value(const Value&) = delete; const int payload[2]; };",
       0, false, Operations{ineligible, ineligible, ineligible, ineligible}},
      {"unrelated assignment", "struct Value { Value& operator=(int); };", 0, true,
       Operations{eligible_trivial, eligible_trivial, eligible_trivial, eligible_trivial}},
      // Deleted copies suppress implicit moves. [class.prop]/1 still requires one eligible operation.
      {"no eligible operation",
       "struct Value { Value(const Value&) = delete; Value& operator=(const Value&) = delete; };", 0, false,
       Operations{ineligible, ineligible, ineligible, ineligible}},
      {"user-provided copy constructor", "struct Value { Value(const Value&) {} };", 0, false,
       Operations{eligible_nontrivial, ineligible, eligible_trivial, ineligible}},
      {"user-provided move constructor", "struct Value { Value(Value&&) {} };", 0, false,
       Operations{ineligible, eligible_nontrivial, ineligible, ineligible}},
      {"user-provided destructor", "struct Value { ~Value() {} };", 0, false},
      // Subobjects of class type give their selected operations' facts (#1934).
      {"class-valued field", "struct Child { int payload; }; struct Value { Child child; };", 1, true,
       Operations{eligible_trivial, eligible_trivial, eligible_trivial, eligible_trivial}},
      {"base class", "struct Base { int payload; }; struct Value : Base {};", 1, true,
       Operations{eligible_trivial, eligible_trivial, eligible_trivial, eligible_trivial}},
      {"field with a user-provided copy constructor",
       "struct Child { Child(const Child&); }; struct Value { Child child[2]; };", 1, false,
       Operations{eligible_nontrivial, eligible_nontrivial, eligible_trivial, eligible_trivial}},
      {"field with a deleted move constructor", "struct Child { Child(Child&&) = delete; }; struct Value { Child child; };",
       1, false, Operations{ineligible, ineligible, ineligible, ineligible}},
      {"field with a private copy constructor",
       "class Child { Child(const Child&); }; struct Value { Child child; };", 1, true,
       Operations{ineligible, ineligible, eligible_trivial, eligible_trivial}},
      {"virtual function", "struct Value { int payload; virtual void f(); };", 0, false,
       Operations{eligible_nontrivial, eligible_nontrivial, eligible_nontrivial, eligible_nontrivial}},
      // Overload resolution selects the template's specialization for the move (#2079).
      {"move fallback to a copy a constructor template beats",
       "struct Child { Child(const Child&) = default; template <class T> Child(T&&); }; struct Value { Child child; };",
       1, false, Operations{eligible_trivial, eligible_nontrivial, eligible_trivial, eligible_trivial}},
      // Constrained and overloaded special members are resolved by eligibility (#2077, [special]/6,
      // [class.prop]/1).
      {"constrained move with user-provided destructor",
       "template <bool B> struct Handle { Handle(const Handle&) = delete; Handle& operator=(const Handle&) = delete; "
       "Handle(Handle&&) requires B = default; Handle& operator=(Handle&&) requires B = default; ~Handle() {} }; "
       "struct Value : Handle<true> {};",
       1, false},
      {"field with constrained move and user-provided destructor",
       "template <bool B> struct Handle { Handle(const Handle&) = delete; Handle& operator=(const Handle&) = delete; "
       "Handle(Handle&&) requires B = default; Handle& operator=(Handle&&) requires B = default; ~Handle() {} }; "
       "struct Value { Handle<true> h; Value(Value&&) = default; Value& operator=(Value&&) = default; };",
       1, false},
      {"constrained move with trivial destructor is trivially copyable",
       "template <bool B> struct Handle { Handle(const Handle&) = delete; "
       "Handle(Handle&&) requires B = default; ~Handle() = default; }; "
       "struct Value { Handle<true> h; };",
       1, true},
      {"eligible trivial constrained destructor is trivially copyable",
       "template <bool B> struct Handle { ~Handle() requires B = default; ~Handle() requires (!B) {} }; "
       "struct Value { Handle<true> h; };",
       1, true},
      {"eligible nontrivial constrained move constructor is not trivially copyable",
       "template <bool B> struct Sub { Sub(const Sub&) = default; Sub& operator=(const Sub&) = default; "
       "Sub(Sub&&) requires B {} Sub(Sub&&) requires (!B) = delete; ~Sub() = default; }; "
       "struct Outer { Sub<true> s; };",
       1, false},
      {"eligible nontrivial constrained move assignment is not trivially copyable",
       "template <bool B> struct Sub { Sub(const Sub&) = default; Sub& operator=(const Sub&) = default; "
       "Sub& operator=(Sub&&) requires B { return *this; } Sub& operator=(Sub&&) requires (!B) = delete; ~Sub() = default; }; "
       "struct Outer { Sub<true> s; };",
       1, false},
  };
  {
    // GCC's facts select no template for an implicit move (#2079).
    Analysed a("struct Child { Child(const Child&) = default; template <class T> Child(T&&); }; struct Value { Child child; };");
    const auto& record = a.p->classes().rec(a.decl(a.its.top.at(1)).entity);
    check(record.trivially_copyable(ast::Compatibility::gcc) == true, "GCC's facts select no template");
    check(record.move_template_nontrivial, "the move is nontrivial only by the template");
  }
  for (const Witness& witness : witnesses) {
    Analysed a(witness.source);
    const auto label = std::string(witness.label);
    const bool clean = a.pre.diags.empty() && a.diags().empty();
    check(clean, label + " has no diagnostics");
    if (!clean) continue;
    const auto entity = a.decl(a.its.top.at(witness.top_level_class)).entity;
    const bool defined = a.p->classes().find(entity) != nullptr;
    check(defined, label + " has a class record");
    if (!defined) continue;
    const auto& record = a.p->classes().rec(entity);
    check(record.trivially_copyable(ast::Compatibility::spec) == witness.expected, label + " trivial copyability");
    if (witness.operations) {
      const auto& ops = record.trivial_copyability;
      const Operations actual{ops.copy_constructor, ops.move_constructor, ops.copy_assignment, ops.move_assignment};
      check(actual == *witness.operations, label + " copy and move operations");
    }
  }

  Analysed forward("struct Forward;");
  const bool clean = forward.pre.diags.empty() && forward.diags().empty();
  check(clean, "forward class has no diagnostics");
  if (clean) {
    check(forward.p->classes().find(forward.decl(0).entity) == nullptr, "forward class has no definition record");
  }

  Analysed feature(R"cpp(
#if __has_builtin(__is_trivially_copyable)
#error __is_trivially_copyable advertised before the evaluator is available
#endif
int probe;
)cpp");
  check(feature.pre.diags.empty() && feature.diags().empty(), "__has_builtin(__is_trivially_copyable) remains zero");
}

// A group's Program (#947) reads the explicit and partial specializations that can specialize
// what it asks about, not every one before it (#1704): with `<iostream>` each main-file group
// had analysed all of the headers' specializations at its first question.
void group_reads_only_related_specializations() {
  const std::string_view text = R"cpp(
template <class T> struct Other {};
template <> struct Other<int> { int other; };
template <class T> struct Other<T*> { int pointer; };
template <class T> struct Used {};
template <> struct Used<int> { int used; };
template <class T> struct Used<T*> { int pointer; };
namespace a { template <class T, int N> struct Buffer { T data_[N]; }; }
namespace c { Used<int> u{}; Used<char*> q{}; int f() { a::Buffer<int, 2> x{}; return u.used + q.pointer + x.data_[0]; } }
)cpp";
  struct Group {
    pp::Preprocessed pre;
    items::Items its;
    ast::Interners ins;
    sema::World w{ins};
    std::optional<parse::Program> p;
    ast::u32 first = 0, end = 0;
    Group(std::string_view text, std::size_t top) : pre(pp::preprocess(text)), its(items::split(pre.region, {})) {
      p.emplace(w, pre.region, its);
      if (top >= its.top.size()) return;
      first = end = its.top[top];
      while (!its.items[end].members.empty()) end = its.items[end].members.back();
      p->analyze_group(first, ++end);
    }
    bool read(std::size_t top) const { return p->analysed_item(its.top[top]) != nullptr; }
  };
  Group buffer(text, 6);
  check(buffer.its.top.size() == 8 && buffer.end > buffer.first, "eight top-level items");
  if (buffer.its.top.size() != 8) return;
  check(buffer.p->diagnostics(buffer.first, buffer.end).empty(), "the class template is valid");
  check(!buffer.read(1) && !buffer.read(2) && !buffer.read(4) && !buffer.read(5),
        "naming its own parameter in a class template reads no specialization");
  Group user(text, 7);
  check(!user.read(1) && !user.read(2), "a group does not read another template's specializations");
  check(user.read(4) && user.read(5), "it reads those of the templates it uses");
  check(user.p->diagnostics(user.first, user.end).empty(),
        "the group's own items are valid: the explicit and partial specializations are used");
}

// #1595: constant use of undefined variable template specializations reports Reason::not_usable
// (not Reason::ill_formed) on reads, and succeeds on valid constant address expressions.
void undefined_variable_template_constant_use() {
  auto check_not_usable = [](std::string_view code, std::string_view label) {
    Analysed a(code);
    const auto ds = a.diags();
    check(a.pre.diags.empty() && ds.size() == 1, std::string(label) + ": one diagnostic");
    if (ds.size() == 1) {
      check(ds[0].id == sema::diag_id(sema::Diag::not_constant), std::string(label) + ": Diag::not_constant");
      check(ds[0].args.size() == 1 && ds[0].args[0].raw == sema::reason_arg({interp::Reason::not_usable, 0, {}}),
            std::string(label) + ": Reason::not_usable (not ill_formed)");
    }
  };
  check_not_usable("template <class T> extern const int w; static_assert(w<int> == 8);",
                   "undefined namespace variable template");
  check_not_usable("struct N { template <class T> static const int m; }; static_assert(N::m<int> == 8);",
                   "undefined static data member template");
  check_not_usable("template <class U> struct S { template <class T> static const U m; }; static_assert(S<char>::m<int> == 8);",
                   "undefined class-template static data member template");
  check_not_usable("template <class T> extern const int w; template <class T> extern const int w<T*>; static_assert(w<int*> == 8);",
                   "undefined partial variable template specialization");

  // Ambiguous partial specialization: reports ambiguous_partial without an internal IR error
  // or spurious secondary not_usable diagnostics across repeated queries.
  {
    Analysed ambig(R"cpp(
template <class T, class U> extern const int w;
template <class T> constexpr int w<T, int> = 1;
template <class U> constexpr int w<int, U> = 2;
struct B {
  static_assert(w<int, int> == 1);
  static_assert(w<int, int> == 2);
};
)cpp");
    const auto ds = ambig.diags();
    check(ambig.pre.diags.empty() && ds.size() == 1 && ds[0].id == sema::diag_id(sema::Diag::ambiguous_partial),
          "ambiguous partial variable template specialization: single ambiguous_partial diagnostic across repeated queries");
  }

  // Valid constant address uses, complete-class member body (including last-member template read),
  // dependent member types on partial specializations, and later-defined partial specialization.
  {
    Analysed ok(R"cpp(
template <class T> extern const int w;
static_assert(&w<int> != nullptr);
constexpr const int* pw = &w<int>;
template <const int* P> struct H { static constexpr const int* value = P; };
static_assert(H<&w<int>>::value == pw);

template <class T> extern const T arr[4];
static_assert(&arr<int>[2] - &arr<int>[0] == 2);

struct N {
  static constexpr void ok() { static_assert(&m<int> != nullptr); }
  template <class T> static const int m;
};
static_assert(&N::m<int> != nullptr);

struct Outer {
  static constexpr void ok() { static_assert(later_tmpl<int> == 1); }
  template <class T> static constexpr int later_tmpl = 1;
};

template <class U> struct S { template <class T> static const U m; };
static_assert(&S<char>::m<int> != nullptr);

template <class T> struct Box { using type = const T; };
template <class T> extern typename Box<T>::type boxed;
static_assert(&boxed<int> != nullptr);

template <class T> struct PtrBox { using type = const T*; };
template <class T> extern const int dp;
template <class T> extern typename PtrBox<T>::type dp<T*>;
static_assert(__is_same(decltype(dp<int*>), const int*));
constexpr const int** dp_addr = &dp<int*>;

template <class T> extern const int wp;
template <class T> extern const int wp<T*>;
constexpr const int* p = &wp<int*>;
template <class T> constexpr int wp<T*> = 7;
static_assert(*p == 7);
)cpp");
    check(ok.pre.diags.empty() && ok.diags().empty(), "valid undefined variable template constant addresses");
  }
}

void conditional_lifetime_extension() {
  Analysed a(R"cpp(
struct T {
  int v;
  T(int x) : v(x) {}
  ~T() { v = -1; }
};
int subobj(bool c) {
  const int& r = c ? T(1).v : T(2).v;
  return r;
}
int xval(bool c) {
  const T& r = c ? static_cast<T&&>(T(1)) : static_cast<T&&>(T(2));
  return r.v;
}
)cpp");
  check(a.pre.diags.empty() && a.diags().empty(), "conditional lifetime extension source analyzes cleanly");
  auto check_both_arms_extended = [&](ast::u32 top_index, std::string_view label) {
    const auto stmts = a.children(a.get<ast::Compound>(a.body(a.its.top.at(top_index)).tree).stmts);
    const auto decl = a.get<ast::DeclStmt>(stmts[0].id);
    const auto init = a.get<ast::LocalVar>(a.children(decl.decls)[0].id).init.id;
    const auto cond = a.get<ast::Conditional>(init);
    auto unwrap_materialize = [&](ast::NodeId id) -> std::optional<ast::Materialize> {
      while (true) {
        if (a.is<ast::Materialize>(id)) return a.get<ast::Materialize>(id);
        if (a.is<ast::Member>(id)) id = a.get<ast::Member>(id).object.id;
        else if (a.is<ast::ImplicitConversion>(id)) id = a.get<ast::ImplicitConversion>(id).operand.id;
        else if (a.is<ast::Paren>(id)) id = a.get<ast::Paren>(id).operand.id;
        else return std::nullopt;
      }
    };
    const auto then_m = unwrap_materialize(cond.then_.id);
    const auto else_m = unwrap_materialize(cond.else_.id);
    check(then_m && then_m->extended == 1 && else_m && else_m->extended == 1,
          std::string(label) + ": both conditional arms mark Materialize as extended");
  };
  check_both_arms_extended(1, "conditional member subobject");
  check_both_arms_extended(2, "conditional static_cast xvalue");
}

void aggregate_reference_lifetime_extension() {
  Analysed a(R"cpp(
struct T {
  int v;
  T(int x) : v(x) {}
  ~T() { v = -1; }
};
struct RefBox { const int& r; };
struct Outer { RefBox b; };
int sink(RefBox rb);
int direct_agg(bool c) {
  RefBox rb{ c ? T(1).v : T(2).v };
  return rb.r;
}
int copylist_agg(bool c) {
  RefBox rb = { c ? T(1).v : T(2).v };
  return rb.r;
}
int desig_agg(bool c) {
  RefBox rb{ .r = c ? T(1).v : T(2).v };
  return rb.r;
}
int nested_braced(bool c) {
  Outer o{ { c ? T(1).v : T(2).v } };
  return o.b.r;
}
int nested_elided(bool c) {
  Outer o{ c ? T(1).v : T(2).v };
  return o.b.r;
}
int ref_to_agg(bool c) {
  const RefBox& rr = RefBox{ c ? T(1).v : T(2).v };
  return rr.r;
}
int call_arg_non_extending() {
  return sink(RefBox{ T(42).v });
}
)cpp");
  check(a.pre.diags.empty() && a.diags().empty(), "aggregate reference lifetime source analyzes cleanly");
  auto unwrap_materialize = [&](ast::NodeId id) -> std::optional<ast::Materialize> {
    while (true) {
      if (a.is<ast::Materialize>(id)) return a.get<ast::Materialize>(id);
      if (a.is<ast::Member>(id)) id = a.get<ast::Member>(id).object.id;
      else if (a.is<ast::ImplicitConversion>(id)) id = a.get<ast::ImplicitConversion>(id).operand.id;
      else if (a.is<ast::Paren>(id)) id = a.get<ast::Paren>(id).operand.id;
      else return std::nullopt;
    }
  };
  auto unwrap_agg_field = [&](ast::NodeId id) -> ast::NodeId {
    while (true) {
      if (a.is<ast::Materialize>(id)) id = a.get<ast::Materialize>(id).operand.id;
      else if (a.is<ast::InitList>(id)) id = a.children(a.get<ast::InitList>(id).elems)[0].id;
      else return id;
    }
  };
  auto check_agg_cond_extended = [&](ast::u32 top_index, std::string_view label) {
    const auto stmts = a.children(a.get<ast::Compound>(a.body(a.its.top.at(top_index)).tree).stmts);
    const auto decl = a.get<ast::DeclStmt>(stmts[0].id);
    const auto init = a.get<ast::LocalVar>(a.children(decl.decls)[0].id).init.id;
    const auto cond = a.get<ast::Conditional>(unwrap_agg_field(init));
    const auto then_m = unwrap_materialize(cond.then_.id);
    const auto else_m = unwrap_materialize(cond.else_.id);
    check(then_m && then_m->extended == 1 && else_m && else_m->extended == 1,
          std::string(label) + ": both conditional arms mark Materialize as extended");
  };
  check_agg_cond_extended(4, "direct aggregate ref member");
  check_agg_cond_extended(5, "copy-list aggregate ref member");
  check_agg_cond_extended(6, "designated aggregate ref member");
  check_agg_cond_extended(7, "nested braced aggregate ref member");
  check_agg_cond_extended(8, "nested brace-elided aggregate ref member");
  check_agg_cond_extended(9, "reference to braced aggregate temporary");

  // Non-extending function argument must keep Materialize::extended == 0.
  const auto stmts = a.children(a.get<ast::Compound>(a.body(a.its.top.at(10)).tree).stmts);
  const auto call = a.get<ast::Call>(a.get<ast::Return>(stmts[0].id).value.id);
  const auto arg0 = a.children(call.args)[0].id;
  const auto mat = unwrap_materialize(unwrap_agg_field(arg0));
  check(mat && mat->extended == 0, "non-extending call argument keeps Materialize::extended == 0");

  // Direct-init from braced aggregate prvalues ([dcl.init.general]/16.6.1, [class.temporary]/6.1)
  // and in-class static inline copy-init extend reference-member temporaries, while genuine
  // parenthesized aggregate initialization ([class.temporary]/6.11) does not.
  Analysed direct(R"cpp(
struct T {
  int v;
  T(int x) : v(x) {}
  ~T() { v = -1; }
};
struct RefBox { const int& r; };
template <class U> struct RefBoxT { const U& r; };
struct P2 { int a; int b; };
int direct_paren_prval() {
  RefBox rb(RefBox{ T(42).v });
  return rb.r;
}
int direct_paren_ctad() {
  RefBoxT rb(RefBoxT<int>{ T(42).v });
  return rb.r;
}
RefBox ns_direct_paren(RefBox{ T(42).v });
struct StaticHolder {
  static inline RefBox g = RefBox{ T(42).v };
};
int paren_agg_non_extending() {
  P2 p(T(42).v, 1);
  return p.a + p.b;
}
)cpp");
  check(direct.pre.diags.empty() && direct.diags().empty(), "direct-init aggregate lifetime source analyzes cleanly");
  auto unwrap_direct_mat = [&](ast::NodeId id) -> std::optional<ast::Materialize> {
    while (true) {
      if (direct.is<ast::Materialize>(id)) return direct.get<ast::Materialize>(id);
      if (direct.is<ast::InitList>(id)) id = direct.children(direct.get<ast::InitList>(id).elems)[0].id;
      else if (direct.is<ast::Member>(id)) id = direct.get<ast::Member>(id).object.id;
      else if (direct.is<ast::ImplicitConversion>(id)) id = direct.get<ast::ImplicitConversion>(id).operand.id;
      else if (direct.is<ast::Paren>(id)) id = direct.get<ast::Paren>(id).operand.id;
      else return std::nullopt;
    }
  };
  auto local_init_of = [&](ast::u32 top_index) -> ast::NodeId {
    const auto body_stmts = direct.children(direct.get<ast::Compound>(direct.body(direct.its.top.at(top_index)).tree).stmts);
    const auto decl = direct.get<ast::DeclStmt>(body_stmts[0].id);
    return direct.get<ast::LocalVar>(direct.children(decl.decls)[0].id).init.id;
  };
  const auto direct_m = unwrap_direct_mat(local_init_of(4));
  check(direct_m && direct_m->extended == 1, "local direct-init from braced aggregate prvalue marks Materialize extended");
  const auto ctad_m = unwrap_direct_mat(local_init_of(5));
  check(ctad_m && ctad_m->extended == 1, "local CTAD direct-init from braced aggregate prvalue marks Materialize extended");
  const auto ns_decl = direct.get<ast::Declarator>(
      direct.children(direct.get<ast::DeclGroup>(direct.item(direct.its.top.at(6)).tree).declarators)[0].id);
  const auto ns_m = unwrap_direct_mat(ns_decl.init.id);
  check(ns_m && ns_m->extended == 1, "namespace-scope direct-init from braced aggregate prvalue marks Materialize extended");
  const auto holder_member = direct.its.items[direct.its.top.at(7)].members.at(0);
  const auto static_decl = direct.get<ast::Declarator>(
      direct.children(direct.get<ast::DeclGroup>(direct.item(holder_member).tree).declarators)[0].id);
  const auto static_m = unwrap_direct_mat(static_decl.init.id);
  check(static_m && static_m->extended == 1, "in-class static inline copy-init from braced aggregate prvalue marks Materialize extended");
  const auto paren_m = unwrap_direct_mat(local_init_of(8));
  check(paren_m && paren_m->extended == 0, "parenthesized aggregate initialization keeps Materialize::extended == 0");

  // Non-template defaulted friend comparison keeps source-order ADL visibility.
  Analysed nt(R"cpp(
struct Sub { int x; };
struct NonTempl {
  Sub s;
  friend bool operator==(const NonTempl&, const NonTempl&) = default;
};
bool operator==(const Sub& a, const Sub& b) { return a.x == b.x; }
template <class T> concept eq_c = requires(const T& a, const T& b) { a == b; };
static_assert(!eq_c<NonTempl>);
)cpp");
  check(nt.pre.diags.empty() && nt.diags().empty(), "non-template defaulted friend keeps source-order ADL visibility");
}

int main() {
  constant_evaluation();
  class_trivial_copyability();
  conversions_and_locals();
  prototype_parameters_are_not_body_locals();
  redeclarations_and_linkage();
  namespace_concept_linkage();
  string_literal_elements_and_decay();
  qualified_array_expression_decay();
  destructor_specialization_declarations();
  declaration_annotations();
  qualified_template_annotation();
  parenthesized_annotation_payloads();
  invalid_declaration_annotations();
  unsupported_bit_fields();
  builtin_type_specifiers();
  common_binary_operator_table();
  binary_operator_precedence();
  gnu_pointer_qualifiers();
  constants();
  assignment_operators();
  assignments();
  diagnostics();
  control_flow();
  checked_scalar_conversions();
  handler_kinds();
  constructor_function_try_block();
  coroutine_function_try_block();
  group_reads_only_related_specializations();
  undefined_variable_template_constant_use();
  conditional_lifetime_extension();
  aggregate_reference_lifetime_extension();
  return unit::result("unit.sema");
}
