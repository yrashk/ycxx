// Feed shared preprocessing token fixtures directly to the C body analyzer and common IR generator.
import std;
import ycxx.ast;
import ycxx.c23.direct_int_call;
import ycxx.c23.direct_prototype;
import ycxx.c23.int_expression;
import ycxx.c23.int_return_body;
import ycxx.ir;
import ycxx.irgen;
import ycxx.lex;
import ycxx.pp;
import ycxx.unit;

using namespace ycxx;
using c23::IntReturnBodyProblem;
using c23::analyze_int_return_body;
using unit::check;

namespace {

struct Facts : irgen::TypeFacts {
  using TypeFacts::TypeFacts;
  bool is_constexpr(ast::EntityId) const { return false; }
  bool is_main(ast::EntityId) const { return false; }
  std::optional<std::uint32_t> ellipsis_after(ast::EntityId) const { return std::nullopt; }
  ast::ConstId string_address(ast::ConstId) const { return ast::ConstId::none; }
};

ast::u32 body_begin(const pp::Region& region) {
  auto brace = std::ranges::find(region.tokens, lex::Tk::l_brace, &lex::Tok::kind);
  return ast::u32(brace - region.tokens.begin());
}

ast::u32 body_end(const pp::Region& region) {
  // The unit inputs end after the body, with a real preprocessor EOF token immediately after.
  return ast::u32(region.tokens.size() - 1);
}

template <class Problem>
bool has_problem(const c23::IntReturnBodyError& error, Problem expected) {
  const auto* problem = std::get_if<Problem>(&error.problem);
  return problem && *problem == expected;
}

}  // namespace

int main() {
  ast::Interners in;
  const auto& target = ast::x86_64_linux;
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto fn_type = ast::function_type(in, int_type, {}, {.linkage = ast::LangLinkage::c});
  const c23::DirectPrototype prototype{fn_type, {}, 0};
  std::pmr::monotonic_buffer_resource arena;
  auto lookup = [](ast::NameId) -> const ast::DeclSema* { return nullptr; };
  auto analyze = [&](const pp::Region& region) {
    return analyze_int_return_body(in, target, prototype, region, body_begin(region), body_end(region), &arena, lookup);
  };

  const std::string_view source = "int answer(void) {\n  return 0x2a;\n}";
  const auto pp_direct = pp::preprocess(source, "direct.c");
  check(pp_direct.diags.empty(), "preprocess the literal return body");
  const auto begin = body_begin(pp_direct.region);
  const auto direct = analyze(pp_direct.region);
  check(direct.has_value(), "analyze the real preprocessed region");
  if (!direct) return unit::result("c23.int_return_body");

  const auto cxx_type = ast::function_type(in, int_type, {});
  const auto wrong_linkage = analyze_int_return_body(in, target, {cxx_type, {}, 0}, pp_direct.region, begin,
                                                     body_end(pp_direct.region), &arena, lookup);
  check(!wrong_linkage && has_problem(wrong_linkage.error(), IntReturnBodyProblem::unsupported_function_type) &&
        wrong_linkage.error().token == begin, "the C body boundary requires a C function type");
  const auto no_body = pp::preprocess("int answer(void);", "declaration.c");
  const auto missing = analyze(no_body.region);
  check(!missing && has_problem(missing.error(), IntReturnBodyProblem::expected_compound_statement) &&
        missing.error().token == body_end(no_body.region), "a missing body points to the preprocessor EOF token");

  const auto value = ast::int_value(in, target, int_type, 42);
  const ast::Red root(in.ast, direct->tree, begin);
  check(root.is<ast::Compound>() && root.offset() == begin && root.width() == 5, "compound token range");
  check(root.find(begin + 1, [&](const ast::Red& cursor) {
    check(cursor.is<ast::Return>() && cursor.width() == 3 &&
          pp_direct.region.locs[cursor.offset()].offset == source.find("return"), "return statement range and source byte");
  }), "find the return statement by its token");
  check(root.find(begin + 2, [&](const ast::Red& cursor) {
    check(cursor.is<ast::Literal>() && cursor.width() == 1 &&
          pp_direct.region.locs[cursor.offset()].offset == source.find("0x2a"), "literal range and source byte");
    if (cursor.is<ast::Literal>()) {
      const auto literal = cursor.get<ast::Literal>();
      check(literal.info.type == int_type && literal.info.category == ast::ValueCategory::prvalue &&
            literal.value == value, "integer constant becomes the existing typed prvalue");
    }
  }), "find the literal by its token");

  const auto pp_moved = pp::preprocess("extern int before;\n\nint answer(void) {return 0b10'1010;}", "moved.c");
  const auto moved = analyze(pp_moved.region);
  const auto moved_begin = body_begin(pp_moved.region);
  check(moved && *moved == *direct && begin != moved_begin, "the relocated equivalent body shares its semantic value");
  const auto pp_macro = pp::preprocess("#define ANSWER 052\nint answer(void) { return ANSWER; }", "expanded.c");
  const auto expanded = analyze(pp_macro.region);
  check(expanded && *expanded == *direct && pp_macro.region.locs[body_begin(pp_macro.region) + 2].expansion != 0,
        "macro-expanded integer preserves the literal value and its preprocessing attribution");

  Facts facts(in, target);
  const ast::EntityId entity{1};
  const ast::ItemId item{1};
  const ast::DeclSema decl{entity, fn_type, ast::DeclKind::function, ast::Linkage::external, ast::Storage::none,
                           ast::Access::none, 0, in.intern_seq(std::span<const ast::NodeId>{}), ast::NodeId::none,
                           ast::ConstId::none, ast::NodeId::none, in.intern_seq(std::span<const ast::ParamSema>{}),
                           in.intern_seq(std::span<const ast::TemplateParamSema>{})};
  auto generate = [&](ast::BodySema body, ast::u32 start) {
    return irgen::function_ir(in, irgen::FunctionInput{entity, decl, body, item, start}, facts);
  };
  const auto generated = generate(*direct, begin);
  check(generated.has_value(), "generate common L1 IR from the C body");
  if (generated) {
    const auto& instructions = generated->body;
    check(ir::verify(instructions).has_value(), "the generated L1 IR verifies");
    check(instructions.blocks.size() == 1 && instructions.nodes.size() == 2 &&
          instructions.nodes[0].op == ir::Op::const_ && instructions.nodes[1].op == ir::Op::ret &&
          instructions.imms_of(ir::NodeId{0}).size() == 1 &&
          instructions.imms_of(ir::NodeId{0})[0] == std::to_underlying(value),
          "L1 has one integer constant followed by a return");
    if (instructions.nodes.size() == 2) {
      const auto results = instructions.results_of(ir::NodeId{0});
      const auto operands = instructions.operands_of(ir::NodeId{1});
      check(results.size() == 1 && operands.size() == 2 && operands[1] == *results.begin(),
            "the return operand is the integer constant's result");
    }
    check(generated->debug.loc.size() == 2 && generated->debug.loc[0] == ast::Loc{item, begin + 2} &&
          generated->debug.loc[1] == ast::Loc{item, begin + 1}, "L1 debug offsets identify the literal and return");
    if (moved) {
      const auto relocated = generate(*moved, moved_begin);
      check(relocated && relocated->body == instructions && !relocated->debug.loc.empty() &&
            relocated->debug.loc[0] == ast::Loc{item, moved_begin + 2},
            "moving the body changes its debug offsets without changing its L1 IR");
    }
  }

  // #3763, N3096 §§6.2.4, 6.5.2.5. Storage is unconditional, evaluation is not.
  const auto branches = pp::preprocess(
      "int f(void) { int n; n = 0; return n ? (int){37 / n} : (int){}; }", "compound-branch.c");
  const auto branch_body = analyze(branches.region);
  check(branches.diags.empty() && branch_body, "two conditional operands reserve distinct slots in the outer block");
  if (branch_body) {
    const auto lowered = generate(*branch_body, body_begin(branches.region));
    check(lowered && ir::verify(lowered->body).has_value(), "the guarded initializer lowers to verified L1");
    if (lowered) {
      const auto& body = lowered->body;
      const auto entry = body.terminator(ir::BlockId{0});
      const auto edges = body.succs_of(entry);
      const auto count = [&](ir::BlockId block, ir::Op op) {
        return std::ranges::count(body.nodes_of(block), op, [&](ir::NodeId n) { return body.node(n).op; });
      };
      check(body.node(entry).op == ir::Op::cond_br && edges.size() == 2 &&
            count(ir::BlockId{0}, ir::Op::alloc) == 3 && count(ir::BlockId{0}, ir::Op::store) == 1 &&
            count(edges[0].target, ir::Op::store) == 1 && count(edges[1].target, ir::Op::store) == 1,
            "reserve both slots at entry and initialize only in the selected branch");
    }
  }

  // #3763. An early exit still ends every block-entry lifetime.
  for (int count : {250, 260}) {
    std::string text = "int f(void) { int n = 0;";
    for (int i = 0; i < 255; ++i) text += "if (n) return 1;";
    for (int i = 0; i < count; ++i) text += "n += (int){1};";
    text += "return n; }";
    const auto input = pp::preprocess(text, "literal-exits.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && (count == 250 ? body.has_value() :
          !body && has_problem(body.error(), IntReturnBodyProblem::body_too_large) &&
          body.error().token == body_end(input.region) - 1), "bound exit cleanup expansion for hidden objects");
  }

  // #4904. Each sibling pays for its own early exits. Neither can
  // borrow the complete cleanup budget a second time.
  for (int count : {128, 129}) {
    std::string block = "{";
    for (int i = 0; i < 255; ++i) block += "if (n) return 1;";
    for (int i = 0; i < count; ++i) block += "n += (int){1};";
    block += "}";
    const auto text = "int f(void) { int n = 0;" + block + block + "return n; }";
    const auto input = pp::preprocess(text, "nested-literal-exits.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && (count == 128 ? body.has_value() :
          !body && has_problem(body.error(), IntReturnBodyProblem::body_too_large)),
          "sibling literal cleanup costs accumulate across the body");
  }

  const auto pp_arithmetic = pp::preprocess("int answer(void) { return (2+3)*4; }", "arithmetic.c");
  const auto arithmetic = analyze(pp_arithmetic.region);
  check(arithmetic.has_value(), "analyze a grouped integer return using the shared body emitter");
  if (arithmetic) {
    const auto block = in.ast.get<ast::Compound>(arithmetic->tree);
    const auto stmt = in.ast.children(block.stmts).front();
    const auto returned = in.ast.get<ast::Return>(stmt.id).value;
    const auto product = in.ast.get<ast::Binary>(returned.id);
    const auto paren = in.ast.get<ast::Paren>(product.lhs.id);
    const auto add = in.ast.get<ast::Binary>(paren.operand.id);
    const auto right = body_begin(pp_arithmetic.region) + stmt.at + returned.at + product.rhs.at;
    check(product.op == ast::BinaryOp::mul && add.op == ast::BinaryOp::add && stmt.at == 1 && returned.at == 1 &&
          pp_arithmetic.region.spelling(pp_arithmetic.region.tokens[right]) == "4",
          "keep grouped arithmetic and the last operand's position under return");
    const auto lowered = generate(*arithmetic, body_begin(pp_arithmetic.region));
    check(lowered && ir::verify(lowered->body).has_value(), "the grouped return lowers to valid common L1");
    if (lowered) {
      const auto& nodes = lowered->body.nodes;
      const auto add_at = std::ranges::find(nodes, ir::Op::add, &ir::Node::op);
      const auto mul_at = std::ranges::find(nodes, ir::Op::mul, &ir::Node::op);
      check(add_at < mul_at && mul_at != nodes.end() && nodes.back().op == ir::Op::ret,
            "common L1 adds the grouped operands before multiplying and returning");
    }
  }

  constexpr std::string_view local_source =
      "int answer(void) { int first = 'A'; int second = first; return second; }";
  const auto pp_locals = pp::preprocess(local_source, "locals.c");
  const auto local_body = analyze(pp_locals.region);
  check(pp_locals.diags.empty() && local_body, "analyze two initialized automatic int objects");
  if (local_body) {
    const auto locals = in.seqs.elements(local_body->locals);
    const auto block = in.ast.get<ast::Compound>(local_body->tree);
    const auto children = in.ast.children(block.stmts);
    auto declarations = [&](std::size_t at) -> std::span<const ast::Child> {
      if (at >= children.size() || !in.ast.is<ast::DeclStmt>(children[at].id)) return {};
      return in.ast.children(in.ast.get<ast::DeclStmt>(children[at].id).decls);
    };
    const auto first_decls = declarations(0);
    const auto second_decls = declarations(1);
    check(locals.size() == 2 && children.size() == 3 && first_decls.size() == 1 && second_decls.size() == 1,
          "keep two shared declaration statements before the body return");
    if (locals.size() == 2 && children.size() == 3 && first_decls.size() == 1 && second_decls.size() == 1) {
      const auto first = in.ast.get<ast::LocalVar>(first_decls[0].id);
      const auto second = in.ast.get<ast::LocalVar>(second_decls[0].id);
      const auto ret = in.ast.get<ast::Return>(children[2].id);
      check(in.ast.width(first_decls[0].id) == 5 && in.ast.width(second_decls[0].id) == 5,
            "each single declaration spans the specifier through the semicolon");
      check(first.local == 0 && second.local == 1 && locals[0].decl == first_decls[0].id &&
            locals[1].decl == second_decls[0].id && locals[0].entity == ast::EntityId::none &&
            locals[1].entity == ast::EntityId::none && locals[0].flags == 0 && locals[1].flags == 0,
            "each automatic local records its declaring AST node and its own frame slot");
      check(in.ast.is<ast::Literal>(first.init.id), "the character initializer is a shared integer literal");
      if (in.ast.is<ast::Literal>(first.init.id)) {
        const auto initializer = in.ast.get<ast::Literal>(first.init.id);
        const auto token = body_begin(pp_locals.region) + children[0].at + first_decls[0].at + first.init.at;
        check(initializer.info.type == int_type && initializer.value == ast::int_value(in, target, int_type, 65) &&
              pp_locals.region.locs[token].offset == local_source.find("'A'"),
              "the character initializer has canonical int type, value and source byte");
      }
      for (std::size_t i = 0; i < 2; ++i) {
        const auto expr = i == 0 ? second.init : ret.value;
        const auto conversion = in.ast.get<ast::ImplicitConversion>(expr.id);
        const auto ref = in.ast.get<ast::LocalRef>(conversion.operand.id);
        const auto declaration_offset = i == 0 ? second_decls[0].at : 0;
        const auto token = body_begin(pp_locals.region) + children[i + 1].at + declaration_offset + expr.at;
        const auto spelling = i == 0 ? "first;" : "second;";
        check(ref.local == i && conversion.conversion == ast::ConversionKind::lvalue_to_rvalue &&
              pp_locals.region.locs[token].offset == local_source.find(spelling),
              "initializer and return read the corresponding earlier object at its written token");
      }
    }
    const auto lowered = generate(*local_body, body_begin(pp_locals.region));
    check(lowered && ir::verify(lowered->body).has_value(), "initialized locals lower to verified common L1");
    if (lowered) {
      const auto& ir_body = lowered->body;
      std::vector<ir::NodeId> stores, loads;
      for (ast::u32 i = 0; i < ir_body.nodes.size(); ++i) {
        if (ir_body.nodes[i].op == ir::Op::store) stores.push_back(ir::NodeId(i));
        if (ir_body.nodes[i].op == ir::Op::load) loads.push_back(ir::NodeId(i));
      }
      check(stores.size() == 2 && loads.size() == 2, "each local has an initializer store and a subsequent read");
      if (stores.size() == 2 && loads.size() == 2) {
        const auto copy = ir_body.operands_of(stores[1]);
        const auto returned = ir_body.operands_of(ir::NodeId(ir_body.nodes.size() - 1));
        check(stores[0] < loads[0] && loads[0] < stores[1] && stores[1] < loads[1] &&
              copy.size() == 3 && copy.back() == ir_body.results_of(loads[0]).back() &&
              returned.size() == 2 && returned.back() == ir_body.results_of(loads[1]).back(),
              "L1 sequences the first store, its read, the second store and the returned read");
      }
    }
  }

  // N3096 §§6.3.1.3, 6.5.16, 6.5.16.1. Narrow at the inner
  // assignment, widen its result and return the outer store's input.
  {
    constexpr std::string_view text = "int f(void) { int n=0; unsigned char b=0; return n = b = 511; }";
    const auto input = pp::preprocess(text, "assignment-value.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto start = body_begin(input.region);
      const auto stmt = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts).back();
      const auto returned = in.ast.get<ast::Return>(stmt.id).value;
      const auto outer = in.ast.get<ast::ScalarAssign>(returned.id);
      const auto widen = in.ast.get<ast::ImplicitConversion>(outer.rhs.id);
      const auto inner = in.ast.get<ast::ScalarAssign>(widen.operand.id);
      const auto narrow = in.ast.get<ast::ImplicitConversion>(inner.rhs.id);
      const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
      const auto at = start + stmt.at + returned.at;
      check(in.ast.width(returned.id) == 5 && in.ast.width(widen.operand.id) == 3 &&
            outer.lhs.at == 0 && inner.lhs.at == 0 && outer.rhs.at == 2 && inner.rhs.at == 2 &&
            input.region.site(at + outer.rhs.at).offset == text.find("b = 511") &&
            input.region.site(at + outer.rhs.at + inner.rhs.at).offset == text.find("511"),
            "right association and converted operands preserve their written token positions");
      check(outer.info.category == ast::ValueCategory::prvalue && outer.info.type == int_type &&
            inner.info.category == ast::ValueCategory::prvalue && inner.info.type == byte &&
            narrow.conversion == ast::ConversionKind::integral && narrow.info.type == byte &&
            widen.conversion == ast::ConversionKind::integral && widen.info.type == int_type &&
            in.ast.get<ast::LocalRef>(outer.lhs.id).local == 0 && in.ast.get<ast::LocalRef>(inner.lhs.id).local == 1,
            "the outer assignment sees the converted byte value");
      const auto lowered = generate(*body, start);
      check(lowered && ir::verify(lowered->body).has_value(), text);
      if (lowered) {
        const auto& graph = lowered->body;
        std::vector<ir::NodeId> stores;
        for (auto id : graph.nodes_of(ir::BlockId{0}))
          if (graph.node(id).op == ir::Op::store) stores.push_back(id);
        check(stores.size() == 4 && std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) == 0,
              "two initializers and two assignments require no reload");
        if (stores.size() == 4) {
          const auto small = graph.operands_of(stores[2]);
          const auto large = graph.operands_of(stores[3]);
          const auto converted = ir::NodeId(graph.value(large.back()).def);
          const auto ret = graph.terminator(ir::BlockId{0});
          check(small[1] == graph.operands_of(stores[1])[1] && large[1] == graph.operands_of(stores[0])[1] &&
                graph.value(small.back()).type == ir::Ty::of(byte) && graph.node(converted).op == ir::Op::iconv &&
                graph.operands_of(converted).front() == small.back() &&
                graph.node(ret).op == ir::Op::ret && graph.operands_of(ret).back() == large.back(),
                "the stored byte feeds the extension and the stored int feeds the return directly");
        }
      }
    }
  }

  // N3096 §§6.5.2.1, 6.5.3.2 and 6.5.16.1. Each designator
  // yields one address. The converted RHS is both stored and returned.
  for (const auto lhs : {"*p", "(*p)", "p[0]", "0[p]", "(p[0])", "*(p + 0)"}) {
    const auto text = std::format("int f(void) {{ int v, *p = &v; return {} = 4294967337ULL; }}", lhs);
    const auto input = pp::preprocess(text, "indirect-value.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto start = body_begin(input.region);
    const auto stmt = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts).back();
    const auto returned = in.ast.get<ast::Return>(stmt.id).value;
    check(in.ast.is<ast::ScalarAssign>(returned.id), text);
    if (!in.ast.is<ast::ScalarAssign>(returned.id)) continue;
    const auto store = in.ast.get<ast::ScalarAssign>(returned.id);
    const auto at = start + stmt.at + returned.at;
    const auto narrowed = in.ast.get<ast::ImplicitConversion>(store.rhs.id);
    check(store.info.category == ast::ValueCategory::prvalue && store.info.type == int_type &&
          store.lhs.at == 0 && store.rhs.at == in.ast.width(store.lhs.id) + 1 &&
          input.region.site(at).offset == text.find(lhs, text.find("return")) &&
          input.region.site(at + store.rhs.at).offset == text.find("4294967337") &&
          narrowed.conversion == ast::ConversionKind::integral && narrowed.info.type == int_type, text);
    auto designator = store.lhs.id;
    if (in.ast.is<ast::Paren>(designator)) designator = in.ast.get<ast::Paren>(designator).operand.id;
    check(in.ast.is<ast::Unary>(designator) && in.ast.get<ast::Unary>(designator).op == ast::UnaryOp::deref &&
          in.ast.get<ast::Unary>(designator).info.category == ast::ValueCategory::lvalue, text);
    const auto lowered = generate(*body, start);
    check(lowered && ir::verify(lowered->body), text);
    if (!lowered) continue;
    const auto& graph = lowered->body;
    const auto last = std::ranges::find_last(graph.nodes, ir::Op::store, &ir::Node::op);
    check(std::ranges::count(graph.nodes, ir::Op::store, &ir::Node::op) == 2 &&
          std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) == 1, text);
    if (last.empty()) continue;
    const auto stored = graph.operands_of(ir::NodeId(last.begin() - graph.nodes.begin())).back();
    check(graph.value(stored).type == ir::Ty::of(int_type) &&
          graph.operands_of(graph.terminator(ir::BlockId{0})).back() == stored,
          "the assignment result needs no second access to the pointee");
  }

  // N3096 §§6.5.13–14. Only one outgoing edge evaluates the assignment.
  for (const bool conjunction : {false, true}) {
    const auto text = std::format("int f(void) {{ int n=0; return n {} (n=1); }}", conjunction ? "&&" : "||");
    const auto input = pp::preprocess(text, "assignment-guard.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body).has_value(), text);
    if (!lowered) continue;
    const auto& graph = lowered->body;
    const auto edges = graph.succs_of(graph.terminator(ir::BlockId{0}));
    const auto stores = [&](ir::BlockId block) {
      return std::ranges::count(graph.nodes_of(block), ir::Op::store, [&](auto node) { return graph.node(node).op; });
    };
    check(edges.size() == 2 && stores(ir::BlockId{0}) == 1 && stores(edges[conjunction ? 0 : 1].target) == 1 &&
          stores(edges[conjunction ? 1 : 0].target) == 0, "short-circuiting skips the RHS store");
  }

  // N3096 §6.5/3. Distinct slots let us inspect unsequenced sibling
  // accesses without depending on the result of undefined behavior.
  {
    constexpr std::string_view text = "int f(void) { int x=0, y=2; return (x=1) + y; }";
    const auto input = pp::preprocess(text, "assignment-siblings.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body).has_value(), text);
      if (lowered) {
        const auto& nodes = lowered->body.nodes;
        const auto first = std::ranges::find(nodes, ir::Op::useq__begin, &ir::Node::op);
        const auto next = std::ranges::find(nodes, ir::Op::useq__next, &ir::Node::op);
        const auto last = std::ranges::find(nodes, ir::Op::useq__end, &ir::Node::op);
        check(first < next && next < last && last != nodes.end() &&
              std::ranges::count(first, next, ir::Op::store, &ir::Node::op) == 1 &&
              std::ranges::count(next, last, ir::Op::load, &ir::Node::op) == 1,
              "the assignment and sibling read occupy separate unsequenced operands");
      }
    }
  }

  // N3096 §§6.2.1, 6.7.10 and 6.8.2. The previous declarator already
  // names an initialized object, including within a loop iteration.
  auto check_declarators = [&] {
    constexpr std::string_view text =
        "int f(void) { unsigned int n = 1, out = 0; while (n) { "
        "unsigned long base = 4294967296UL, next = base + 3UL; out = next; n = 0; } return out; }";
    const auto input = pp::preprocess(text, "declarators.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) return;
    const auto start = body_begin(input.region);
    const auto slots = in.seqs.elements(body->locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(slots.size() == 4 && stmts.size() == 3, "two declarations introduce four separate objects");
    if (slots.size() != 4 || stmts.size() != 3) return;
    const auto loop = in.ast.get<ast::While>(stmts[1].id);
    const auto parts = in.ast.children(in.ast.get<ast::Compound>(loop.body.id).stmts);
    check(parts.size() == 3 && in.ast.is<ast::DeclStmt>(parts.front().id), "one declaration precedes two stores");
    if (parts.size() != 3 || !in.ast.is<ast::DeclStmt>(parts.front().id)) return;
    const auto decls = in.ast.children(in.ast.get<ast::DeclStmt>(parts.front().id).decls);
    const auto begin = start + stmts[1].at + loop.body.at + parts.front().at;
    const auto offset = [&](ast::u32 at) { return input.region.locs[begin + at].offset; };
    const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
    check(decls.size() == 2 && slots[2].type == wide && slots[3].type == wide,
          "carry both type specifiers across the comma");
    if (decls.size() != 2) return;
    const auto first = in.ast.get<ast::LocalVar>(decls[0].id);
    const auto second = in.ast.get<ast::LocalVar>(decls[1].id);
    check(first.local == 2 && slots[2].decl == decls[0].id && offset(decls[0].at) == text.find("unsigned long") &&
          offset(decls[0].at + first.init.at) == text.find("4294967296") &&
          offset(decls[0].at + in.ast.width(decls[0].id) - 1) == text.find(", next"),
          "the first declarator includes the specifiers and comma");
    check(second.local == 3 && slots[3].decl == decls[1].id && offset(decls[1].at) == text.find("next") &&
          offset(decls[1].at + second.init.at) == text.find("base +") &&
          offset(decls[1].at + in.ast.width(decls[1].id) - 1) == text.find("; out"),
          "the second declarator starts at its own name and ends at the semicolon");
    const auto sum = in.ast.get<ast::Binary>(second.init.id);
    const auto read = in.ast.get<ast::ImplicitConversion>(sum.lhs.id);
    check(sum.info.type == wide && sum.op == ast::BinaryOp::add &&
          read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          in.ast.get<ast::LocalRef>(read.operand.id).local == first.local,
          "read the preceding wide object before adding in its type");

    const auto lowered = generate(*body, start);
    check(lowered && ir::verify(lowered->body).has_value(), "verify L1 for loop-local declarators");
    if (!lowered) return;
    const auto& graph = lowered->body;
    const auto entry = graph.succs_of(graph.terminator(ir::BlockId{0}));
    check(entry.size() == 1, "initialize outer objects before the loop head");
    if (entry.size() != 1) return;
    const auto branches = graph.succs_of(graph.terminator(entry.front().target));
    check(branches.size() == 2, "enter the compound only on a true condition");
    if (branches.size() != 2) return;
    // Beginning the next object's lifetime can advance the memory state
    // between a store and a read. Compare slot addresses in block order.
    std::vector<ir::NodeId> accesses;
    for (const auto node : graph.nodes_of(branches.front().target)) {
      const auto op = graph.node(node).op;
      if (op == ir::Op::load || op == ir::Op::store) accesses.push_back(node);
    }
    constexpr std::array expected{ir::Op::store, ir::Op::load, ir::Op::store, ir::Op::load,
                                  ir::Op::store, ir::Op::store};
    const bool ordered = std::ranges::equal(accesses, expected, {}, [&](auto node) { return graph.node(node).op; });
    check(ordered, "each initializer precedes its read and both precede the two assignments");
    if (!ordered) return;
    const auto base = graph.operands_of(accesses[0])[1];
    const auto next = graph.operands_of(accesses[2])[1];
    check(base != next && graph.operands_of(accesses[1]).back() == base &&
          graph.operands_of(accesses[3]).back() == next, "each read uses the just-initialized slot");
  };
  check_declarators();

  // N3096 §6.7.10/11. No initializer, explicit 0 and empty braces have
  // different syntax and initial state. Never read an indeterminate value.
  {
    constexpr std::string_view text =
        "int f(void) { int x, z = 0, e = {}, *raw, *p = {}, a[2], b[2] = {}; "
        "unsigned char c; x = 7; c = x; raw = &x; a[0] = c; return a[0] + *raw; }";
    const auto input = pp::preprocess(text, "automatic.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto locals = in.seqs.elements(body->locals);
      constexpr std::array absent{true, false, false, true, false, true, false, true};
      check(locals.size() == absent.size(), "each declarator introduces a distinct automatic object");
      if (locals.size() == absent.size()) {
        for (std::size_t i = 0; i < locals.size(); ++i) {
          const auto var = in.ast.get<ast::LocalVar>(locals[i].decl);
          check(var.local == i && (var.init == ast::Child{}) == absent[i] &&
                bool(locals[i].flags & ast::local_flag::indeterminate) == absent[i],
                std::format("local {} marks exactly the omitted initializers", i));
        }
        const auto init = [&](std::size_t i) { return in.ast.get<ast::LocalVar>(locals[i].decl).init; };
        check(in.ast.width(locals[0].decl) == 3 && in.ast.width(locals[3].decl) == 3 &&
              in.ast.width(locals[5].decl) == 5, "uninitialized declarators retain their separator");
        check(init(1).at == 2 && in.ast.is<ast::Literal>(init(1).id) &&
              in.ast.get<ast::Literal>(init(1).id).value == ast::int_value(in, target, int_type, 0),
              "an explicitly written zero remains an integer literal");
        for (const auto i : {2, 4}) {
          const auto braces = init(i);
          check(braces.at == (i == 2 ? 2u : 3u) && in.ast.is<ast::ValueInit>(braces.id) &&
                in.ast.width(braces.id) == 2 && in.ast.get<ast::ValueInit>(braces.id).info.type == locals[i].type,
                "empty braces zero-initialize an integer or null-initialize a pointer in its own type");
        }
        check(in.ast.is<ast::InitList>(init(6).id) && in.ast.get<ast::InitList>(init(6).id).elems.size == 2,
              "an empty array initializer still covers the whole bound");
      }
    }
  }

  // N3096 §6.7.10. Scalar braces neither introduce an array
  // dimension nor change the position of a surviving expression.
  {
    constexpr std::string_view text =
        "int f(void) { int n=3; int a[] = {[2]={n++,}, [0]={}, {9},}; "
        "int *p[] = {{&n,}, {}}; return *p[0] + a[2]; }";
    const auto input = pp::preprocess(text, "braced-elements.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto slots = in.seqs.elements(body->locals);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      check(slots.size() == 3 && stmts.size() == 4, text);
      if (slots.size() == 3 && stmts.size() == 4) {
        const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
        const auto cells = in.ast.children(in.ast.get<ast::InitList>(init.id).elems);
        const auto base = body_begin(input.region) + stmts[1].at + init.at;
        check(cells.size() == 3 && in.ast.is<ast::ValueInit>(cells[0].id) && in.ast.width(cells[0].id) == 2 &&
              in.ast.get<ast::ValueInit>(cells[0].id).info.type == int_type &&
              input.region.site(base + cells[0].at).offset == text.find("{}") &&
              in.ast.get<ast::Literal>(cells[1].id).value == ast::int_value(in, target, int_type, 9) &&
              input.region.site(base + cells[1].at).offset == text.find('9') &&
              in.ast.get<ast::Unary>(cells[2].id).op == ast::UnaryOp::post_inc &&
              input.region.site(base + cells[2].at).offset == text.find("n++"), text);
        const auto pointers = in.ast.get<ast::LocalVar>(slots[2].decl).init;
        const auto entries = in.ast.children(in.ast.get<ast::InitList>(pointers.id).elems);
        const auto pointer = ast::pointer_to(in, int_type);
        check(entries.size() == 2 && in.ast.get<ast::Unary>(entries[0].id).op == ast::UnaryOp::address_of &&
              in.ast.get<ast::Unary>(entries[0].id).info.type == pointer &&
              in.ast.get<ast::ValueInit>(entries[1].id).info.type == pointer, text);
      }
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body), text);
    }
  }

  // N3096 and N3220 §6.2.1: the parameter and earlier locals remain in scope
  // as the block grows. Each pair of declarations reads the same earlier slot.
  auto check_many_locals = [&] {
    constexpr ast::u32 count = 1024;
    std::string text = "int many(int v0) {\n";
    for (ast::u32 i = 1; i <= count; ++i) text += std::format("int v{} = v{};\n", i, i / 2);
    text += std::format("return v{};\n}}", count);
    const auto input = pp::preprocess(text, "many-locals.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, "parse the named parameter of many");
    if (!parsed) return;
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(body.has_value(), "analyze a large block of initialized locals");
    if (!body) return;
    const auto locals = in.seqs.elements(body->locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    const auto reads = [&](ast::NodeId id, ast::u32 slot) {
      if (!in.ast.is<ast::ImplicitConversion>(id)) return false;
      const auto read = in.ast.get<ast::ImplicitConversion>(id);
      return read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
             in.ast.is<ast::LocalRef>(read.operand.id) && in.ast.get<ast::LocalRef>(read.operand.id).local == slot;
    };
    check(locals.size() == count + 1 && stmts.size() == count + 1, "retain every slot and statement");
    if (locals.size() != count + 1 || stmts.size() != count + 1) return;
    for (ast::u32 i = 1; i <= count; ++i) {
      const auto local = in.ast.get<ast::LocalVar>(locals[i].decl);
      check(local.local == i && reads(local.init.id, i / 2),
            std::format("v{} occupies slot {} and reads slot {}", i, i, i / 2));
    }
    check(reads(in.ast.get<ast::Return>(stmts.back().id).value.id, count), "return reads the final slot");
  };
  check_many_locals();

  // Exercise the draft-node budget without preprocessing millions of tokens.
  // A prefix and the EOF token are outside the counted body, both braces inside.
  {
    constexpr ast::u32 limit = ast::max_node_index / 8;
    constexpr ast::u32 start = 3;
    pp::Region input;
    input.tokens.resize(start + limit + 2, lex::Tok{lex::Tk::semi});
    input.tokens[start].kind = lex::Tk::l_brace;
    input.tokens[start + 1].kind = lex::Tk::kw_return;
    input.tokens[start + limit].kind = lex::Tk::r_brace;
    input.tokens.back().kind = lex::Tk::eof;
    const auto oversized = analyze(input);
    check(!oversized && has_problem(oversized.error(), IntReturnBodyProblem::body_too_large) &&
              oversized.error().token == start + limit,
          "one token over the budget reports the first excess token before parsing statements");

    input.tokens.pop_back();
    input.tokens.back().kind = lex::Tk::eof;
    input.tokens[start + limit - 1].kind = lex::Tk::r_brace;
    const auto at_limit = analyze(input);
    check(!at_limit && has_problem(at_limit.error(), IntReturnBodyProblem::missing_return_value) &&
              at_limit.error().token == start + 2,
          "exactly the token budget reaches the empty return diagnostic");
  }

  auto check_typed_return = [&](std::string_view expression, ast::Builtin result, ir::Op op, bool nsw,
                                std::optional<ast::Builtin> count = std::nullopt) {
    const auto input = pp::preprocess(std::format("int answer(void) {{ return {}; }}", expression), "typed.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, expression);
    if (!body) return;
    const auto locals = in.ast.get<ast::Compound>(body->tree);
    const auto statement = in.ast.children(locals.stmts).front();
    const auto ret = in.ast.get<ast::Return>(statement.id);
    const auto type = ast::builtin(in, result);
    check(in.ast.is<ast::ImplicitConversion>(ret.value.id), "the int return has its own conversion node");
    if (in.ast.is<ast::ImplicitConversion>(ret.value.id)) {
      const auto c = in.ast.get<ast::ImplicitConversion>(ret.value.id);
      check(c.conversion == ast::ConversionKind::integral && c.info.type == int_type &&
            c.operand.at == 0 && in.ast.width(c.operand.id) == in.ast.width(ret.value.id) &&
            in.ast.is<ast::Binary>(c.operand.id) && in.ast.get<ast::Binary>(c.operand.id).info.type == type,
            "return conversion preserves the typed expression and its source span");
    }

    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body).has_value(), "typed integer return lowers to verified L1");
    if (!lowered) return;
    const auto& body_ir = lowered->body;
    const auto operation = std::ranges::find(body_ir.nodes, op, &ir::Node::op);
    if (operation == body_ir.nodes.end()) {
      check(false, "expected typed operation in L1");
      return;
    }
    const auto op_id = ir::NodeId(operation - body_ir.nodes.begin());
    const auto operands = body_ir.operands_of(op_id);
    const auto operation_value = body_ir.results_of(op_id).front();
    const auto rhs = count ? ast::builtin(in, *count) : type;
    check(operands.size() == 2 && body_ir.value(operands[0]).type == ir::Ty::of(type) &&
          body_ir.value(operands[1]).type == ir::Ty::of(rhs) && body_ir.value(operation_value).type == ir::Ty::of(type) &&
          ((operation->flags & ir::bit(ir::Flag::nsw)) != 0) == nsw &&
          ((operation->flags & ir::bit(ir::Flag::nonnegative_lhs)) != 0) == (op == ir::Op::shl && nsw),
          "L1 retains independently promoted shift counts and the signed left shift preconditions");
    const auto returned = body_ir.operands_of(ir::NodeId(body_ir.nodes.size() - 1));
    if (returned.size() == 2) {
      const auto& value = body_ir.value(returned[1]);
      const auto conversion = ir::NodeId(value.def);
      check(body_ir.nodes.back().op == ir::Op::ret && !value.param && value.type == ir::Ty::of(int_type) &&
            body_ir.nodes[value.def].op == ir::Op::iconv &&
            body_ir.operands_of(conversion).size() == 1 &&
            body_ir.operands_of(conversion).front() == operation_value,
            "the L1 return consumes the assignment-style conversion to int");
    } else {
      check(false, "expected a state and converted return value");
    }
  };
  check_typed_return("4294967295U + 1U", ast::Builtin::unsigned_int, ir::Op::add, false);
  check_typed_return("1L + 2U", ast::Builtin::long_, ir::Op::add, true);
  check_typed_return("1LL * 2UL", ast::Builtin::unsigned_long_long, ir::Op::mul, false);

  // N3096 §6.5.7. Only signed left shift needs the nonnegative operand check.
  check_typed_return("1L << 2U", ast::Builtin::long_, ir::Op::shl, true, ast::Builtin::unsigned_int);
  check_typed_return("1U << 3ULL", ast::Builtin::unsigned_int, ir::Op::shl, false, ast::Builtin::unsigned_long_long);
  check_typed_return("8L >> 2U", ast::Builtin::long_, ir::Op::ashr, false, ast::Builtin::unsigned_int);
  check_typed_return("8U >> 2LL", ast::Builtin::unsigned_int, ir::Op::lshr, false, ast::Builtin::long_long);

  struct ComparisonCase {
    std::string_view expression;
    ast::Builtin common_type;
    ir::Pred predicate;
  };
  using enum ast::Builtin;
  constexpr std::array comparisons{
      ComparisonCase{"1 < 2", int_, ir::Pred::slt},
      ComparisonCase{"1 < 2U", unsigned_int, ir::Pred::ult},
      ComparisonCase{"1LL >= 2UL", unsigned_long_long, ir::Pred::uge},
      ComparisonCase{"1U <= 2L", long_, ir::Pred::sle},
      ComparisonCase{"2 > 3U", unsigned_int, ir::Pred::ugt},
      ComparisonCase{"2 == 3U", unsigned_int, ir::Pred::eq},
      ComparisonCase{"2 != 3L", long_, ir::Pred::ne},
  };
  for (const auto& [expression, common_type, predicate] : comparisons) {
    const auto input = pp::preprocess(std::format("int answer(void) {{ return {}; }}", expression), "predicate.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, expression);
    if (!body) continue;
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body).has_value(), "integer comparison lowers to verified L1");
    if (!lowered) continue;
    const auto& ir_body = lowered->body;
    const auto compare = std::ranges::find(ir_body.nodes, ir::Op::icmp, &ir::Node::op);
    check(compare != ir_body.nodes.end(), "emits the shared integer compare");
    if (compare == ir_body.nodes.end()) continue;
    const auto compare_id = ir::NodeId(compare - ir_body.nodes.begin());
    const auto operands = ir_body.operands_of(compare_id);
    const auto immediate = ir_body.imms_of(compare_id);
    const auto result = ir_body.results_of(compare_id).front();
    const auto common = ir::Ty::of(ast::builtin(in, common_type));
    check(operands.size() == 2 && ir_body.value(operands[0]).type == common &&
          ir_body.value(operands[1]).type == common &&
          ir_body.value(result).type == ir::Ty::of(ast::builtin(in, bool_)) && immediate.size() == 1 &&
          immediate.front() == std::to_underlying(predicate), "predicate and both operands reflect their common integer type");
    const auto returned = ir_body.operands_of(ir_body.terminator(ir::BlockId{0}));
    check(returned.size() == 2, "the return carries state and the normalized int result");
    if (returned.size() != 2) continue;
    const auto& value = ir_body.value(returned.back());
    const auto conversion = ir::NodeId(value.def);
    const auto from = ir_body.operands_of(conversion);
    check(!value.param && value.type == ir::Ty::of(int_type) && ir_body.node(conversion).op == ir::Op::iconv &&
          from.size() == 1 && from.front() == result, "the int result is formed from the bool result of the comparison");
  }

  constexpr std::string_view operand_source = "int answer(void) { int y = 5; return 2U + (y); }";
  const auto operand_input = pp::preprocess(operand_source, "operand.c");
  const auto operand_body = analyze(operand_input.region);
  check(operand_input.diags.empty() && operand_body, "load an initialized int object in mixed-sign arithmetic");
  if (operand_body) {
    const auto start = body_begin(operand_input.region);
    const auto block = in.ast.get<ast::Compound>(operand_body->tree);
    const auto stmt = in.ast.children(block.stmts).back();
    const auto returned = in.ast.get<ast::Return>(stmt.id).value;
    const auto result_conversion = in.ast.get<ast::ImplicitConversion>(returned.id);
    const auto add = in.ast.get<ast::Binary>(result_conversion.operand.id);
    const auto operand_conversion = in.ast.get<ast::ImplicitConversion>(add.rhs.id);
    const auto read = in.ast.get<ast::ImplicitConversion>(operand_conversion.operand.id);
    const auto paren = in.ast.get<ast::Paren>(read.operand.id);
    const auto name_at = start + stmt.at + returned.at + add.rhs.at + paren.operand.at;
    check(result_conversion.conversion == ast::ConversionKind::integral &&
          result_conversion.info.type == int_type && add.op == ast::BinaryOp::add &&
          add.info.type == ast::builtin(in, ast::Builtin::unsigned_int) &&
          operand_conversion.conversion == ast::ConversionKind::integral &&
          read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          paren.info.category == ast::ValueCategory::lvalue &&
          in.ast.get<ast::LocalRef>(paren.operand.id).local == 0 && in.ast.width(add.rhs.id) == 3 &&
          operand_input.region.locs[name_at].offset == operand_source.find("y)"),
          "preserve the parenthesized lvalue and its identifier token before the read and conversion");

    const auto lowered = generate(*operand_body, start);
    check(lowered && ir::verify(lowered->body).has_value(), "a local arithmetic return lowers to verified shared L1");
    if (lowered) {
      const auto& ir_body = lowered->body;
      auto operation = [&](ir::Op op) {
        return std::ranges::find(ir_body.nodes, op, &ir::Node::op);
      };
      const auto load = operation(ir::Op::load);
      const auto convert = operation(ir::Op::iconv);
      const auto addition = operation(ir::Op::add);
      check(operation(ir::Op::store) < load && load < convert && convert < addition &&
            addition != ir_body.nodes.end() && !(addition->flags & ir::bit(ir::Flag::nsw)),
            "initialize and read the object before converting and adding as unsigned");
      if (load < convert && convert < addition && addition != ir_body.nodes.end()) {
        const auto load_id = ir::NodeId(load - ir_body.nodes.begin());
        const auto convert_id = ir::NodeId(convert - ir_body.nodes.begin());
        const auto add_id = ir::NodeId(addition - ir_body.nodes.begin());
        const auto convert_args = ir_body.operands_of(convert_id);
        const auto add_args = ir_body.operands_of(add_id);
        check(convert_args.size() == 1 && add_args.size() == 2 &&
              convert_args.front() == ir_body.results_of(load_id).back() &&
              add_args.back() == ir_body.results_of(convert_id).front(),
              "converted load result is an actual operand of the shared addition");
      }
    }
  }

  constexpr std::string_view conditional_source =
      "int answer(void) { int n = 2; if ((n)) return 7; return 11; }";
  const auto conditional_input = pp::preprocess(conditional_source, "conditional.c");
  const auto conditional_body = analyze(conditional_input.region);
  check(conditional_input.diags.empty() && conditional_body, "an initialized local can control a conditional return");
  if (conditional_body) {
    const auto start = body_begin(conditional_input.region);
    const auto block = in.ast.get<ast::Compound>(conditional_body->tree);
    const auto statements = in.ast.children(block.stmts);
    const auto bool_type = ast::builtin(in, ast::Builtin::bool_);
    check(statements.size() == 3 && in.ast.is<ast::If>(statements[1].id), "keep the conditional and final return distinct");
    if (statements.size() == 3 && in.ast.is<ast::If>(statements[1].id)) {
      const auto if_node = in.ast.get<ast::If>(statements[1].id);
      const auto test = in.ast.get<ast::ImplicitConversion>(if_node.condition.id);
      const auto load = in.ast.get<ast::ImplicitConversion>(test.operand.id);
      const auto paren = in.ast.get<ast::Paren>(load.operand.id);
      const auto found_at = start + statements[1].at;
      const auto& locs = conditional_input.region.locs;
      check(if_node.init.id == ast::NodeId::none && if_node.else_.id == ast::NodeId::none &&
            in.ast.width(statements[1].id) == 9 &&
            test.conversion == ast::ConversionKind::boolean && test.info.type == bool_type &&
            load.conversion == ast::ConversionKind::lvalue_to_rvalue && load.info.type == int_type &&
            paren.info.category == ast::ValueCategory::lvalue &&
            locs[found_at + if_node.condition.at + paren.operand.at].offset == conditional_source.find("n))") &&
            locs[found_at + if_node.then_.at].offset == conditional_source.find("return 7") &&
            locs[start + statements[2].at].offset == conditional_source.find("return 11"),
            "the shared If converts the read to truth and preserves both return sites");
    }
    const auto lowered = generate(*conditional_body, start);
    check(lowered && ir::verify(lowered->body).has_value(), "the conditional return lowers to verified shared L1");
    if (lowered) {
      const auto& ir_body = lowered->body;
      const auto branch = ir_body.terminator(ir::BlockId{0});
      const auto test = ir_body.operands_of(branch);
      const auto edges = ir_body.succs_of(branch);
      check(ir_body.node(branch).op == ir::Op::cond_br && test.size() == 1 && edges.size() == 2,
            "the entry branches on one truth value with a selected and a fallthrough edge");
      if (test.size() == 1 && edges.size() == 2) {
        const auto& value = ir_body.value(test.front());
        const auto truth = ir::NodeId(value.def);
        const auto operand = ir_body.operands_of(truth);
        check(!value.param && value.type == ir::Ty::of(bool_type) && ir_body.node(truth).op == ir::Op::tobool &&
              operand.size() == 1 && ir_body.value(operand.front()).type == ir::Ty::of(int_type) &&
              ir_body.node(ir::NodeId(ir_body.value(operand.front()).def)).op == ir::Op::load,
              "the branch consumes conversion of the complete loaded int to bool");
        for (std::size_t i = 0; i < edges.size(); ++i) {
          const auto ret = ir_body.terminator(edges[i].target);
          const auto result = ir_body.operands_of(ret);
          check(ir_body.node(ret).op == ir::Op::ret && result.size() == 2, "the edge reaches its own return");
          if (result.size() != 2) continue;
          const auto literal = ir::NodeId(ir_body.value(result.back()).def);
          const auto immediate = ir_body.imms_of(literal);
          const auto expected = ast::int_value(in, target, int_type, i == 0 ? 7 : 11);
          check(ir_body.node(literal).op == ir::Op::const_ && immediate.size() == 1 &&
                immediate.front() == std::to_underlying(expected),
                "each return uses the value from its selected source path");
        }
      }
    }
  }

  // N3096 §§6.8.4.1, 6.8.6.4 and 6.9.1/12. Both paths return
  // directly. No extra return statement is needed at the closing brace.
  {
    constexpr std::string_view text = "int f(void) { if (1) return 7; else return 11; }";
    const auto input = pp::preprocess(text, "complete-if.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto start = body_begin(input.region);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      check(stmts.size() == 1 && in.ast.is<ast::If>(stmts.front().id), text);
      if (stmts.size() == 1 && in.ast.is<ast::If>(stmts.front().id)) {
        const auto branch = in.ast.get<ast::If>(stmts.front().id);
        const auto at = start + stmts.front().at;
        check(in.ast.is<ast::Return>(branch.then_.id) && in.ast.is<ast::Return>(branch.else_.id) &&
              input.region.locs[at + branch.then_.at].offset == text.find("return 7") &&
              input.region.locs[at + branch.else_.at].offset == text.find("return 11"), text);
      }
      const auto lowered = generate(*body, start);
      check(lowered && ir::verify(lowered->body).has_value(), "verify a final if with two returning arms");
    }
  }

  constexpr std::string_view loop_source = "int f(void) { int n = 5; while (n) n = n - 1; return n; }";
  const auto loop_input = pp::preprocess(loop_source, "while.c");
  const auto loop_body = analyze(loop_input.region);
  check(loop_input.diags.empty() && loop_body, "analyze a single while with a discarded assignment");
  if (loop_body) {
    const auto start = body_begin(loop_input.region);
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(loop_body->tree).stmts);
    check(statements.size() == 3 && in.ast.is<ast::While>(statements[1].id),
          "the declaration, While and final return are distinct statements");
    if (statements.size() == 3 && in.ast.is<ast::While>(statements[1].id)) {
      const auto loop = in.ast.get<ast::While>(statements[1].id);
      const auto truth = in.ast.get<ast::ImplicitConversion>(loop.condition.id);
      const auto expr = in.ast.get<ast::ExprStmt>(loop.body.id);
      const auto ignored = in.ast.get<ast::ImplicitConversion>(expr.expr.id);
      const auto assign = in.ast.get<ast::ScalarAssign>(ignored.operand.id);
      const auto lhs = in.ast.get<ast::LocalRef>(assign.lhs.id);
      const auto rhs = in.ast.get<ast::Binary>(assign.rhs.id);
      const auto lhs_read = in.ast.get<ast::ImplicitConversion>(rhs.lhs.id);
      const auto anchor = start + statements[1].at;
      const auto& locs = loop_input.region.locs;
      check(truth.conversion == ast::ConversionKind::boolean && ignored.conversion == ast::ConversionKind::to_void &&
            ast::is_void(in, ignored.info.type) && ignored.operand.at == 0 &&
            assign.info.category == ast::ValueCategory::prvalue && assign.info.type == int_type &&
            assign.lhs.at == 0 && assign.rhs.at == 2 && in.ast.width(ignored.operand.id) == 5 &&
            lhs.local == 0 && lhs.info.category == ast::ValueCategory::lvalue && rhs.op == ast::BinaryOp::sub &&
            lhs_read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            in.ast.get<ast::LocalRef>(lhs_read.operand.id).local == lhs.local &&
            locs[anchor].offset == loop_source.find("while") &&
            locs[anchor + loop.condition.at].offset == loop_source.find("n)") &&
            locs[anchor + loop.body.at].offset == loop_source.find("n = n") &&
            locs[anchor + loop.body.at + assign.rhs.at].offset == loop_source.find("n - 1"),
            "reuse the original slot, discard the assigned value, and keep the condition, target and RHS locations");
    }
    const auto lowered = generate(*loop_body, start);
    check(lowered && ir::verify(lowered->body).has_value(), "the loop and assignment lower to verified shared L1");
    if (lowered) {
      const auto& ir_body = lowered->body;
      // Source relocation changes only the debug anchor, including
      // the store itself. The assignment tree and L1 stay identical.
      const auto shifted = pp::preprocess(std::format("extern int before; {}", loop_source), "relocated.c");
      const auto shifted_start = body_begin(shifted.region);
      const auto shifted_body = analyze(shifted.region);
      check(shifted.diags.empty() && shifted_body && shifted_body->tree == loop_body->tree && shifted_start != start,
            "a moved scalar assignment interns to the same body");
      if (shifted_body) {
        const auto moved_ir = generate(*shifted_body, shifted_start);
        check(moved_ir && moved_ir->body == ir_body, "scalar assignment relocation preserves L1");
        if (moved_ir) {
          const auto store = std::ranges::find_last(ir_body.nodes, ir::Op::store, &ir::Node::op);
          const auto index = std::size_t(store.begin() - ir_body.nodes.begin());
          check(!store.empty() && index < lowered->debug.loc.size() && index < moved_ir->debug.loc.size() &&
                lowered->debug.loc[index] == ast::Loc{item, start + 10} &&
                moved_ir->debug.loc[index] == ast::Loc{item, shifted_start + 10},
                "the loop store follows the written target when the source moves");
        }
      }
      const auto entry_edges = ir_body.succs_of(ir_body.terminator(ir::BlockId{0}));
      check(entry_edges.size() == 1, "enter through the condition block");
      if (entry_edges.size() == 1) {
        const auto head = entry_edges.front().target;
        const auto branch = ir_body.terminator(head);
        const auto edges = ir_body.succs_of(branch);
        check(ir_body.node(branch).op == ir::Op::cond_br && edges.size() == 2 &&
              std::ranges::any_of(ir_body.nodes_of(head), [&](ir::NodeId n) { return ir_body.node(n).op == ir::Op::load; }),
              "the loop condition reads the current local and selects the body or exit");
        if (edges.size() == 2) {
          const auto body = edges.front().target;
          const auto body_nodes = ir_body.nodes_of(body);
          const auto count = [&](ir::Op op) {
            return std::ranges::count(body_nodes, op, [&](ir::NodeId n) { return ir_body.node(n).op; });
          };
          const auto back = ir_body.succs_of(ir_body.terminator(body));
          check(count(ir::Op::load) == 1 && count(ir::Op::store) == 1 &&
                back.size() == 1 && back.front().target == head,
                "one old-value read and one store run per iteration before re-entering the condition");
        }
      }
    }
  }

  // N3096 §§6.5.16.1, 6.8.2, 6.8.5.1. Read the full condition before
  // narrowing, and observe each completed assignment in the next statement.
  auto check_typed_loop = [&] {
    constexpr std::string_view text =
        "int f(unsigned long n, unsigned int low) { while (n) { low = n; n = low; n = 0; } return low; }";
    const auto input = pp::preprocess(text, "typed-while.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, text);
    if (!parsed) return;
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(body.has_value(), text);
    if (!body) return;
    const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto narrow = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto locals = in.seqs.elements(body->locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(locals.size() == 2 && stmts.size() == 2 && in.ast.is<ast::While>(stmts.front().id), text);
    if (locals.size() != 2 || stmts.size() != 2 || !in.ast.is<ast::While>(stmts.front().id)) return;
    const auto loop = in.ast.get<ast::While>(stmts.front().id);
    const auto truth = in.ast.get<ast::ImplicitConversion>(loop.condition.id);
    const auto read = in.ast.get<ast::ImplicitConversion>(truth.operand.id);
    check(truth.conversion == ast::ConversionKind::boolean && read.info.type == wide &&
          read.conversion == ast::ConversionKind::lvalue_to_rvalue && in.ast.is<ast::Compound>(loop.body.id),
          "the guard tests every bit of the wide parameter before entering the compound");
    if (!in.ast.is<ast::Compound>(loop.body.id)) return;
    const auto parts = in.ast.children(in.ast.get<ast::Compound>(loop.body.id).stmts);
    const auto base = start + stmts.front().at + loop.body.at;
    const auto offset = [&](ast::u32 at) { return input.region.locs[base + at].offset; };
    check(parts.size() == 3 && offset(0) == text.rfind('{') &&
          offset(in.ast.width(loop.body.id) - 1) == text.find('}') &&
          input.region.locs[start + stmts.back().at].offset == text.find("return"),
          "the compound includes both braces and ends before the final return");
    if (parts.size() != 3) return;
    constexpr std::array<std::string_view, 3> written{"low = n;", "n = low;", "n = 0;"};
    const std::array destinations{narrow, wide, wide};
    for (std::size_t i = 0; i < parts.size(); ++i) {
      const auto expr = in.ast.get<ast::ExprStmt>(parts[i].id).expr;
      const auto ignored = in.ast.get<ast::ImplicitConversion>(expr.id);
      const auto store = in.ast.get<ast::ScalarAssign>(ignored.operand.id);
      const auto lhs = in.ast.get<ast::LocalRef>(store.lhs.id);
      const auto value = in.ast.get<ast::ImplicitConversion>(store.rhs.id);
      const auto at = parts[i].at + expr.at + ignored.operand.at;
      const auto pos = text.find(written[i]);
      check(ignored.conversion == ast::ConversionKind::to_void && lhs.local == (i == 0 ? 1u : 0u) &&
            store.info.category == ast::ValueCategory::prvalue && store.info.type == destinations[i] &&
            lhs.info.type == destinations[i] && value.conversion == ast::ConversionKind::integral &&
            value.info.type == destinations[i] && offset(at + store.lhs.at) == pos &&
            offset(at + store.rhs.at) == pos + written[i].find("= ") + 2 &&
            offset(parts[i].at + in.ast.width(parts[i].id) - 1) == pos + written[i].size() - 1, written[i]);
    }

    auto declaration = decl;
    declaration.type = parsed->function_type;
    const std::array parameters{
        ast::ParamSema{ast::EntityId::none, wide, locals[0].name, ast::NodeId::none, 0},
        ast::ParamSema{ast::EntityId::none, narrow, locals[1].name, ast::NodeId::none, 0},
    };
    declaration.params = in.intern_seq(std::span<const ast::ParamSema>(parameters));
    const auto lowered = irgen::function_ir(in, irgen::FunctionInput{entity, declaration, *body, item, start}, facts);
    check(lowered && ir::verify(lowered->body).has_value(), "verify L1 for the typed compound loop");
    if (!lowered) return;
    const auto& graph = lowered->body;
    const auto entry = graph.succs_of(graph.terminator(ir::BlockId{0}));
    check(entry.size() == 1, "enter the typed loop through the guard");
    if (entry.size() != 1) return;
    const auto head = entry.front().target;
    const auto branch = graph.terminator(head);
    const auto edges = graph.succs_of(branch);
    check(edges.size() == 2 && graph.node(branch).op == ir::Op::cond_br, "branch on the current parameter");
    if (edges.size() != 2) return;
    const auto test = ir::NodeId(graph.value(graph.operands_of(branch).front()).def);
    check(graph.node(test).op == ir::Op::tobool && graph.value(graph.operands_of(test).front()).type == ir::Ty::of(wide),
          "L1 retains high bits at the guard");
    std::vector<ir::NodeId> reads, stores;
    for (auto node : graph.nodes_of(edges.front().target)) {
      if (graph.node(node).op == ir::Op::load) reads.push_back(node);
      if (graph.node(node).op == ir::Op::store) stores.push_back(node);
    }
    check(reads.size() == 2 && stores.size() == 3, "each written read and store reaches the loop block");
    if (reads.size() != 2 || stores.size() != 3) return;
    const auto reload = graph.operands_of(reads[1]);
    check(reload.front() == graph.results_of(stores[0]).front() && reload.back() == graph.operands_of(stores[0])[1] &&
          reads[1] < stores[1] &&
          graph.operands_of(stores[2]).front() == graph.results_of(stores[1]).front() &&
          graph.operands_of(stores[2])[1] == graph.operands_of(stores[1])[1],
          "reload the narrowed slot after its store, then sequence both writes to the wide slot");
  };
  check_typed_loop();

  // N3096 §§6.8.4.1 and 6.8.6.4. Only the false edge of each guard
  // reaches the next statement. Keep the final unconditional return.
  {
    constexpr std::string_view text =
        "int f(void) { int n = 2; if (n == 1) return 3; if (n == 2) return 5; return 7; }";
    const auto input = pp::preprocess(text, "guards.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto start = body_begin(input.region);
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      check(stmts.size() == 4 && in.ast.is<ast::If>(stmts[1].id) && in.ast.is<ast::If>(stmts[2].id) &&
            in.ast.is<ast::Return>(stmts[3].id) &&
            input.region.locs[start + stmts[2].at].offset == text.rfind("if") &&
            input.region.locs[start + stmts[3].at].offset == text.rfind("return"),
            "retain both guard statements and the final return at their own source positions");
      const auto lowered = generate(*body, start);
      check(lowered && ir::verify(lowered->body).has_value(), "two guards lower to verified L1");
      if (lowered) {
        const auto& graph = lowered->body;
        auto block = ir::BlockId{0};
        for (int guard = 0; guard < 2; ++guard) {
          const auto branch = graph.terminator(block);
          const auto edges = graph.succs_of(branch);
          check(graph.node(branch).op == ir::Op::cond_br && edges.size() == 2,
                "each guard branches to a return or the following statement");
          if (edges.size() != 2) break;
          check(graph.node(graph.terminator(edges[0].target)).op == ir::Op::ret, "a true guard returns");
          block = edges[1].target;
        }
        check(graph.node(graph.terminator(block)).op == ir::Op::ret, "two false guards reach the trailing return");
      }
    }
  }

  // The pointer parameter has a value in its original slot and the written indirection
  // designates an int object (N3096 §6.5.3.2/4, N3220 §6.5.4.2/4).
  struct PointerCase {
    std::string_view spelling;
    ast::Cv pointee;
    ast::Cv pointer;
  };
  constexpr std::array pointers{
      PointerCase{"int *", ast::Cv::none, ast::Cv::none},
      PointerCase{"const int *", ast::Cv::const_, ast::Cv::none},
      PointerCase{"const int *const ", ast::Cv::const_, ast::Cv::const_},
  };
  for (const auto& [spelling, pointee_cv, pointer_cv] : pointers) {
    const auto text = std::format("int read(int ignored, {}value) {{ return *value; }}", spelling);
    const auto input = pp::preprocess(text, "pointer-body.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, "read the pointer parameter's prototype");
    if (!parsed) continue;
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(body.has_value(), text);
    if (!body) continue;
    const auto pointee = ast::with_cv(int_type, pointee_cv);
    const auto pointer = ast::pointer_to(in, pointee, pointer_cv);
    const auto locals = in.seqs.elements(body->locals);
    check(locals.size() == 2 && locals[0].type == int_type && locals[1].type == pointer,
          "the int and pointer occupy their original parameter slots with object qualifiers");
    if (locals.size() != 2) continue;
    const auto block = in.ast.get<ast::Compound>(body->tree);
    const auto statement = in.ast.children(block.stmts).front();
    const auto ret = in.ast.get<ast::Return>(statement.id).value;
    const auto read = in.ast.get<ast::ImplicitConversion>(ret.id);
    const auto dereference = in.ast.get<ast::Unary>(read.operand.id);
    const auto pointer_read = in.ast.get<ast::ImplicitConversion>(dereference.operand.id);
    const auto reference = in.ast.get<ast::LocalRef>(pointer_read.operand.id);
    const auto star_at = start + statement.at + ret.at;
    const auto name_at = star_at + dereference.operand.at;
    check(read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.info.type == int_type &&
          read.info.category == ast::ValueCategory::prvalue && read.operand.at == 0 &&
          dereference.op == ast::UnaryOp::deref && dereference.info.type == pointee &&
          dereference.info.category == ast::ValueCategory::lvalue && dereference.operand.at == 1 &&
          pointer_read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          pointer_read.info.type == ast::without_cv(pointer) && pointer_read.operand.at == 0 &&
          reference.local == 1 && reference.info.type == pointer &&
          reference.info.category == ast::ValueCategory::lvalue && in.ast.width(ret.id) == 2 &&
          input.region.locs[star_at].offset == text.find("*value;") &&
          input.region.locs[name_at].offset == text.find("*value;") + 1,
          "read the pointer, keep the qualified dereference lvalue, and read unqualified int at the return");
    auto declaration = decl;
    declaration.type = parsed->function_type;
    const std::array parameters{
        ast::ParamSema{ast::EntityId::none, locals[0].type, locals[0].name, ast::NodeId::none, 0},
        ast::ParamSema{ast::EntityId::none, locals[1].type, locals[1].name, ast::NodeId::none, 0},
    };
    declaration.params = in.intern_seq(std::span<const ast::ParamSema>(parameters));
    const auto lowered = irgen::function_ir(in, irgen::FunctionInput{entity, declaration, *body, item, start}, facts);
    check(lowered && ir::verify(lowered->body).has_value(), "the pointer read lowers to verified common L1");
    if (!lowered) continue;
    const auto& ir_body = lowered->body;
    std::vector<ir::NodeId> loads;
    for (ast::u32 i = 0; i < ir_body.nodes.size(); ++i)
      if (ir_body.nodes[i].op == ir::Op::load) loads.push_back(ir::NodeId(i));
    check(loads.size() == 2, "read the parameter pointer and then its pointee");
    if (loads.size() != 2) continue;
    const auto returned = ir_body.operands_of(ir_body.terminator(ir::BlockId{0}));
    const auto address = ir_body.results_of(loads[0]).back();
    const auto value = ir_body.results_of(loads[1]).back();
    check(ir_body.operands_of(loads[1]).back() == address && returned.size() == 2 && returned.back() == value &&
          ir_body.value(value).type == ir::Ty::of(int_type),
          "L1 reads through the loaded address and returns the resulting int");
  }

  // N3096 §6.5.3.3. C negation yields int.
  auto check_pointer_negation = [&] {
    constexpr std::string_view text = "int answer(int ignored, const int *const p) { return (!(p)); }";
    const auto input = pp::preprocess(text, "pointer-negation.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, "parse qualified pointer formals");
    if (!parsed) return;
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(body.has_value(), "a pointer operand is valid for C logical negation");
    if (!body) return;

    const auto statements = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(statements.size() == 1 && in.ast.is<ast::Return>(statements.front().id), "one return statement");
    if (statements.size() != 1 || !in.ast.is<ast::Return>(statements.front().id)) return;
    const auto returned = in.ast.get<ast::Return>(statements.front().id).value;
    check(in.ast.is<ast::Paren>(returned.id), "retain the group around the negation result");
    if (!in.ast.is<ast::Paren>(returned.id)) return;
    const auto expression = in.ast.get<ast::Paren>(returned.id);
    check(expression.info.type == int_type && expression.operand.at == 1 && in.ast.width(returned.id) == 6 &&
          in.ast.is<ast::ImplicitConversion>(expression.operand.id),
          "the grouped negation already has C int type before the return");
    if (!in.ast.is<ast::ImplicitConversion>(expression.operand.id)) return;
    const auto result = in.ast.get<ast::ImplicitConversion>(expression.operand.id);
    check(result.info.type == int_type && result.info.category == ast::ValueCategory::prvalue &&
          result.conversion == ast::ConversionKind::integral && result.operand.at == 0 &&
          in.ast.is<ast::Unary>(result.operand.id), "convert the truth operation to an int at the written !");
    if (!in.ast.is<ast::Unary>(result.operand.id)) return;
    const auto negated = in.ast.get<ast::Unary>(result.operand.id);
    const auto truth = in.ast.get<ast::ImplicitConversion>(negated.operand.id);
    const auto read = in.ast.get<ast::ImplicitConversion>(truth.operand.id);
    const auto grouped = in.ast.get<ast::Paren>(read.operand.id);
    const auto pointer = ast::pointer_to(in, ast::with_cv(int_type, ast::Cv::const_), ast::Cv::const_);
    const auto ref = in.ast.get<ast::LocalRef>(grouped.operand.id);
    const auto bang = start + statements.front().at + returned.at + expression.operand.at;
    const auto group = bang + negated.operand.at + truth.operand.at + read.operand.at;
    const auto bool_type = ast::builtin(in, ast::Builtin::bool_);
    check(negated.op == ast::UnaryOp::not_ && negated.info.type == bool_type &&
          truth.conversion == ast::ConversionKind::boolean && truth.info.type == bool_type &&
          read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
          read.info.type == ast::without_cv(pointer) && grouped.info.type == pointer &&
          ref.local == 1 && ref.info.type == pointer && ref.info.category == ast::ValueCategory::lvalue &&
          in.ast.width(expression.operand.id) == 4 && input.region.locs[bang].offset == text.find('!') &&
          input.region.locs[group].offset == text.find("(p)") &&
          input.region.locs[group + grouped.operand.at].offset == text.find("(p)") + 1,
          "read the full pointer in its written group and preserve the qualified parameter slot and source spans");
  };
  check_pointer_negation();

  // N3096 §§6.7.10/11, 6.5.13/4. In both cases the declaration leaves p
  // indeterminate. Either store before the first read or skip it entirely.
  for (const bool assigned : {true, false}) {
    const auto text = assigned ? "int f(int *q) { int *p; p = q; return !p; }"
                               : "int f(int *q) { int *p; return 0 && !p; }";
    const auto input = pp::preprocess(text, "pointer-first-store.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, text);
    if (!parsed) continue;
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(body.has_value(), text);
    if (!body) continue;
    const auto locals = in.seqs.elements(body->locals);
    check(locals.size() == 2 && locals[1].type == ast::pointer_to(in, int_type) &&
          (locals[1].flags & ast::local_flag::indeterminate) &&
          in.ast.get<ast::LocalVar>(locals[1].decl).init == ast::Child{}, text);
    if (locals.size() != 2) continue;
    auto declaration = decl;
    declaration.type = parsed->function_type;
    const std::array parameters{ast::ParamSema{ast::EntityId::none, locals[0].type, locals[0].name,
                                               ast::NodeId::none, 0}};
    declaration.params = in.intern_seq(std::span<const ast::ParamSema>(parameters));
    const auto lowered = irgen::function_ir(in, irgen::FunctionInput{entity, declaration, *body, item, start}, facts);
    check(lowered && ir::verify(lowered->body), text);
    if (!lowered) continue;
    const auto& graph = lowered->body;
    const auto entry = ir::BlockId{0};
    std::vector<ir::NodeId> slots, stores, loads;
    for (auto id : graph.nodes_of(entry)) {
      if (graph.node(id).op == ir::Op::alloc) slots.push_back(id);
      if (graph.node(id).op == ir::Op::store) stores.push_back(id);
      if (graph.node(id).op == ir::Op::load) loads.push_back(id);
    }
    check(slots.size() == 2 && graph.imms_of(slots.back())[2] == std::to_underlying(ir::Init::indeterminate),
          "the pointer slot receives no implicit zero fill");
    if (slots.size() != 2) continue;
    const auto q = graph.results_of(slots.front()).back();
    const auto p = graph.results_of(slots.back()).back();
    if (assigned) {
      check(stores.size() == 2 && loads.size() == 2 && graph.operands_of(stores[0])[1] == q &&
            graph.operands_of(loads[0]).back() == q && graph.operands_of(stores[1])[1] == p &&
            graph.operands_of(stores[1]).back() == graph.results_of(loads[0]).back() &&
            graph.operands_of(loads[1]).back() == p &&
            graph.operands_of(loads[1]).front() == graph.results_of(stores[1]).front(),
            "the read for !p follows the store of q to p in the state chain");
    } else {
      const auto edges = graph.succs_of(graph.terminator(entry));
      check(stores.size() == 1 && graph.operands_of(stores.front())[1] == q && loads.empty() &&
            edges.size() == 2 && std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) == 1 &&
            std::ranges::any_of(graph.nodes_of(edges.front().target), [&](auto id) {
              return graph.node(id).op == ir::Op::load && graph.operands_of(id).back() == p;
            }), "only the untaken true edge of 0 && !p contains a read of p");
    }
  }

  // N3096 §§6.5.2.4, 6.5.3.2, 6.5.9 and 6.5.16.2. Only the
  // pointer changes. The dereference uses its previous value.
  for (const auto relation : {ast::BinaryOp::ne, ast::BinaryOp::eq}) {
    const bool unequal = relation == ast::BinaryOp::ne;
    const auto text = std::format(
        "int sum({}int *first, {}int *last) {{ int total = 0; while (first {} last) total += *first++; return total; }}",
        unequal ? "const " : "", unequal ? "" : "const ", unequal ? "!=" : "==");
    const auto input = pp::preprocess(text, "sum.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, text);
    if (!parsed) continue;
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(body.has_value(), text);
    if (!body) continue;
    const auto locals = in.seqs.elements(body->locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(locals.size() == 3 && stmts.size() == 3 && in.ast.is<ast::While>(stmts[1].id), text);
    if (locals.size() != 3 || stmts.size() != 3 || !in.ast.is<ast::While>(stmts[1].id)) continue;
    const auto loop = in.ast.get<ast::While>(stmts[1].id);
    const auto truth = in.ast.get<ast::ImplicitConversion>(loop.condition.id);
    const auto result = in.ast.get<ast::ImplicitConversion>(truth.operand.id);
    const auto comparison = in.ast.get<ast::Binary>(result.operand.id);
    check(truth.conversion == ast::ConversionKind::boolean && result.conversion == ast::ConversionKind::integral &&
          result.info.type == int_type && comparison.op == relation &&
          comparison.info.type == ast::builtin(in, ast::Builtin::bool_),
          "pointer equality produces C int before the loop tests its truth");
    const auto expr = in.ast.get<ast::ExprStmt>(loop.body.id).expr;
    const auto ignored = in.ast.get<ast::ImplicitConversion>(expr.id);
    const auto add = in.ast.get<ast::ScalarAssign>(ignored.operand.id);
    const auto read = in.ast.get<ast::ImplicitConversion>(add.rhs.id);
    const auto deref = in.ast.get<ast::Unary>(read.operand.id);
    const auto increment = in.ast.get<ast::Unary>(deref.operand.id);
    const auto first = in.ast.get<ast::LocalRef>(increment.operand.id);
    const auto pointee = unequal ? ast::with_cv(int_type, ast::Cv::const_) : int_type;
    const auto star = start + stmts[1].at + loop.body.at + expr.at + ignored.operand.at + add.rhs.at;
    check(ignored.conversion == ast::ConversionKind::to_void && add.op == ast::AssignOp::add &&
          add.computation == int_type && in.ast.get<ast::LocalRef>(add.lhs.id).local == 2 &&
          read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.info.type == int_type &&
          deref.op == ast::UnaryOp::deref && deref.info.type == pointee && deref.info.category == ast::ValueCategory::lvalue,
          "read one unqualified element value for the discarded compound assignment");
    check(increment.op == ast::UnaryOp::post_inc && increment.info.type == ast::pointer_to(in, pointee) &&
          increment.info.category == ast::ValueCategory::prvalue && first.local == 0 &&
          first.info.category == ast::ValueCategory::lvalue && in.ast.width(add.rhs.id) == 3 &&
          input.region.locs[star].offset == text.find("*first++") &&
          input.region.locs[star + deref.operand.at].offset == text.find("first++"),
          "post-increment binds inside indirection and designates the original pointer slot");

    auto declaration = decl;
    declaration.type = parsed->function_type;
    const std::array parameters{
        ast::ParamSema{ast::EntityId::none, locals[0].type, locals[0].name, ast::NodeId::none, 0},
        ast::ParamSema{ast::EntityId::none, locals[1].type, locals[1].name, ast::NodeId::none, 0},
    };
    declaration.params = in.intern_seq(std::span<const ast::ParamSema>(parameters));
    const auto lowered = irgen::function_ir(in, irgen::FunctionInput{entity, declaration, *body, item, start}, facts);
    check(lowered && ir::verify(lowered->body).has_value(), "verify L1 for a pointer-walking loop");
    if (!lowered) continue;
    const auto& graph = lowered->body;
    const auto entry = graph.succs_of(graph.terminator(ir::BlockId{0}));
    check(entry.size() == 1, "enter through the pointer comparison");
    if (entry.size() != 1) continue;
    const auto edges = graph.succs_of(graph.terminator(entry.front().target));
    check(edges.size() == 2, "the pointer comparison controls the loop body");
    if (edges.size() != 2) continue;
    std::vector<ir::NodeId> loads, stores, advances, sums;
    for (auto node : graph.nodes_of(edges.front().target)) {
      if (graph.node(node).op == ir::Op::load) loads.push_back(node);
      if (graph.node(node).op == ir::Op::store) stores.push_back(node);
      if (graph.node(node).op == ir::Op::ptr_add) advances.push_back(node);
      if (graph.node(node).op == ir::Op::add) sums.push_back(node);
    }
    const bool shape = loads.size() == 3 && stores.size() == 2 && advances.size() == 1 && sums.size() == 1;
    check(shape, "read pointer, element and accumulator, advance the pointer and accumulate once");
    if (!shape) continue;
    // The accumulator and element loads can appear in either order. Follow
    // their uses and the destinations of both stores instead of node order.
    const auto stored = [&](ir::ValueId address, ir::ValueId value) {
      return std::ranges::any_of(stores, [&](ir::NodeId store) {
        const auto args = graph.operands_of(store);
        return args[1] == address && args.back() == value;
      });
    };
    const auto old = graph.operands_of(advances.front()).front();
    const auto advanced = graph.results_of(advances.front()).front();
    check(graph.value(old).type == ir::Ty::of(locals[0].type) &&
          std::ranges::any_of(loads, [&](ir::NodeId load) {
            return graph.results_of(load).back() == old && stored(graph.operands_of(load).back(), advanced);
          }), "L1 stores the ptr_add of the old pointer back to its slot");
    const auto operands = graph.operands_of(sums.front());
    const auto sum = graph.results_of(sums.front()).front();
    const auto contributes = [&](ir::NodeId load) {
      return std::ranges::contains(operands, graph.results_of(load).back());
    };
    check(std::ranges::any_of(loads, [&](ir::NodeId load) {
            return graph.operands_of(load).back() == old && contributes(load);
          }) && std::ranges::any_of(loads, [&](ir::NodeId load) {
            const auto slot = graph.operands_of(load).back();
            return slot != old && contributes(load) && stored(slot, sum);
          }), "L1 adds the element loaded through the old pointer to the accumulator and stores the sum");
  }

  // N3096 §§6.3.1.8, 6.5.16.2. Retain the operation and its computation type
  // independently of the destination type, even for a discarded result.
  for (const auto& [token, op] : std::array{
           std::pair{"+=", ast::AssignOp::add}, std::pair{"-=", ast::AssignOp::sub},
           std::pair{"*=", ast::AssignOp::mul}, std::pair{"/=", ast::AssignOp::div},
           std::pair{"%=", ast::AssignOp::rem}, std::pair{"&=", ast::AssignOp::bit_and},
           std::pair{"^=", ast::AssignOp::bit_xor}, std::pair{"|=", ast::AssignOp::bit_or},
           std::pair{"<<=", ast::AssignOp::shl}, std::pair{">>=", ast::AssignOp::shr}}) {
    const auto text = std::format("int f(void) {{ int n=2; n {0} 1UL; return n {0} 1UL; }}", token);
    const auto input = pp::preprocess(text, "compound.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, "integer compound assignment with a wider right operand");
    if (body) {
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      const auto expr = in.ast.get<ast::ExprStmt>(stmts[1].id);
      const auto discarded = in.ast.get<ast::ImplicitConversion>(expr.expr.id);
      const auto returned = in.ast.get<ast::Return>(stmts.back().id).value;
      const auto update = in.ast.get<ast::ScalarAssign>(discarded.operand.id);
      const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
      const bool shift = op == ast::AssignOp::shl || op == ast::AssignOp::shr;
      check(discarded.conversion == ast::ConversionKind::to_void && discarded.operand.id == returned.id &&
            update.op == op && update.info.category == ast::ValueCategory::prvalue &&
            update.info.type == int_type && update.computation == (shift ? int_type : wide) &&
            in.ast.get<ast::Literal>(update.rhs.id).info.type == wide &&
            update.lhs.at == 0 && update.rhs.at == 2 && in.ast.width(returned.id) == 3, text);
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body), text);
    }
  }

  // N3096 §§6.3.1.1, 6.5.7 and 6.5.16.2. The outer addition consumes
  // the converted result of the inner shift, including conversion to bool.
  for (const auto& [name, kind] : std::array{
           std::pair{"unsigned char", ast::Builtin::unsigned_char}, std::pair{"bool", ast::Builtin::bool_}}) {
    const auto text = std::format("int f(void) {{ int n=2; {} b=1; unsigned char k=8; return n += b <<= k; }}", name);
    const auto input = pp::preprocess(text, "compound-chain.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto stmt = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts).back();
    const auto outer = in.ast.get<ast::ScalarAssign>(in.ast.get<ast::Return>(stmt.id).value.id);
    const auto widen = in.ast.get<ast::ImplicitConversion>(outer.rhs.id);
    const auto inner = in.ast.get<ast::ScalarAssign>(widen.operand.id);
    const auto count = in.ast.get<ast::ImplicitConversion>(inner.rhs.id);
    const auto small = ast::builtin(in, kind);
    check(outer.op == ast::AssignOp::add && widen.info.type == int_type &&
          inner.op == ast::AssignOp::shl && inner.info.type == small && inner.computation == int_type &&
          count.info.type == int_type && count.conversion == ast::ConversionKind::integral, text);
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body), text);
    if (!lowered) continue;
    const auto& graph = lowered->body;
    std::vector<ir::NodeId> stores;
    for (auto node : graph.nodes_of(ir::BlockId{0}))
      if (graph.node(node).op == ir::Op::store) stores.push_back(node);
    check(stores.size() == 5 && std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) == 3, text);
    if (stores.size() != 5) continue;
    const auto stored = graph.operands_of(stores[3]).back();
    const auto result = graph.operands_of(stores[4]).back();
    const auto sum = ir::NodeId(graph.value(result).def);
    const auto extension = ir::NodeId(graph.value(graph.operands_of(sum).back()).def);
    check(graph.value(stored).type == ir::Ty::of(small) &&
          graph.node(ir::NodeId(graph.value(stored).def)).op ==
              (kind == ast::Builtin::bool_ ? ir::Op::tobool : ir::Op::iconv) &&
          graph.node(sum).op == ir::Op::add && graph.operands_of(extension).front() == stored &&
          graph.operands_of(graph.terminator(ir::BlockId{0})).back() == result, text);
  }

  // Both operands write distinct objects. Read and update the same indexed
  // element once, after evaluating its index exactly once.
  {
    constexpr auto text = "int f(void) { int a[] = {3}; int i=0, j=2; return a[i++] += j++; }";
    const auto input = pp::preprocess(text, "compound-effects.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body), text);
      if (lowered) {
        const auto& graph = lowered->body;
        const auto& nodes = graph.nodes;
        const auto begin_group = std::ranges::find(nodes, ir::Op::useq__begin, &ir::Node::op);
        const auto next = std::ranges::find(nodes, ir::Op::useq__next, &ir::Node::op);
        const auto end = std::ranges::find(nodes, ir::Op::useq__end, &ir::Node::op);
        const auto last = std::ranges::find_last(nodes, ir::Op::store, &ir::Node::op).begin();
        check(begin_group < next && next < end && end < last && last != nodes.end() &&
              std::ranges::count(begin_group, next, ir::Op::load, &ir::Node::op) == 2 &&
              std::ranges::count(next, end, ir::Op::load, &ir::Node::op) == 1 &&
              std::ranges::count(begin_group, next, ir::Op::store, &ir::Node::op) == 1 &&
              std::ranges::count(next, end, ir::Op::store, &ir::Node::op) == 1 &&
              std::ranges::count(end, nodes.end(), ir::Op::store, &ir::Node::op) == 1, text);
        if (begin_group < next && next < end && end < last && last != nodes.end()) {
          const auto load = std::ranges::find_last(begin_group, next, ir::Op::load, &ir::Node::op).begin();
          const auto stored = graph.operands_of(ir::NodeId(last - nodes.begin()));
          check(load != next && graph.operands_of(ir::NodeId(load - nodes.begin())).back() == stored[1] &&
                graph.operands_of(graph.terminator(ir::BlockId{0})).back() == stored.back(), text);
        }
      }
    }
  }

  for (const auto text : {"int f(void) { int n=4; int *p=&n; p += 1; return *(p -= 1U); }",
                          "int f(void) { int n=4; int *p=&n; p -= 0; return *(p += 0U); }"}) {
    const auto input = pp::preprocess(text, "compound-pointer.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body), text);
    if (!lowered) continue;
    const auto& graph = lowered->body;
    int offsets = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op != ir::Op::ptr_add) continue;
      const auto scale = graph.imms_of(node);
      check(scale.size() == 1 && scale.front() == std::to_underlying(int_type), text);
      ++offsets;
    }
    check(offsets == 2, text);
  }

  for (const auto& [pointer, operand, problem, token] : std::array{
           std::tuple{"const int *const p", "*p++", IntReturnBodyProblem::unmodifiable_pointer_increment, "++"},
           std::tuple{"int p", "*p++", IntReturnBodyProblem::indirection_requires_pointer, "*p++"}}) {
    const auto text = std::format("int f({}) {{ int n = 1; while (n) n += {}; return n; }}", pointer, operand);
    const auto input = pp::preprocess(text, "bad-increment.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, text);
    if (!parsed) continue;
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(!body && has_problem(body.error(), problem) && body.error().token < input.region.locs.size() &&
          input.region.locs[body.error().token].offset == text.find(token, text.find("+=")), text);
  }

  // N3096 §6.8.4.1. The else belongs to the nearest unmatched if.
  // Braces around the inner selection instead leave the outer if unmatched.
  for (const bool braced : {false, true}) {
    const auto text = std::format("int f(void) {{ int n=1; if (n) {}if (n < 2) n=3;{} else {{ n=4; n+=1; }} return n; }}",
                                  braced ? "{ " : "", braced ? " }" : "");
    const auto input = pp::preprocess(text, "dangling.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(stmts.size() == 3 && in.ast.is<ast::If>(stmts[1].id), text);
    if (stmts.size() != 3 || !in.ast.is<ast::If>(stmts[1].id)) continue;
    const auto outer = in.ast.get<ast::If>(stmts[1].id);
    const auto outer_at = body_begin(input.region) + stmts[1].at;
    auto nested = outer.then_;
    auto inner_at = outer_at + nested.at;
    if (braced) {
      const auto items = in.ast.children(in.ast.get<ast::Compound>(nested.id).stmts);
      check(items.size() == 1, "the braces contain only the inner selection");
      if (items.size() != 1) continue;
      nested = items.front();
      inner_at += nested.at;
    }
    const auto inner = in.ast.get<ast::If>(nested.id);
    const auto alternative = braced ? outer.else_ : inner.else_;
    const auto at = (braced ? outer_at : inner_at) + alternative.at;
    check((braced ? inner.else_ : outer.else_).id == ast::NodeId::none &&
          in.ast.is<ast::Compound>(alternative.id) && input.region.locs[at].offset == text.rfind('{'),
          "only the nearest eligible if owns the else block, at its written brace");
    if (!in.ast.is<ast::Compound>(alternative.id)) continue;
    const auto assignments = in.ast.children(in.ast.get<ast::Compound>(alternative.id).stmts);
    check(assignments.size() == 2 && input.region.locs[at + assignments[0].at].offset == text.find("n=4") &&
          input.region.locs[at + assignments[1].at].offset == text.find("n+=1"),
          "the alternative preserves both assignment sites in source order");
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body).has_value(), "verify both nested selection shapes in common L1");
  }

  // N3096 §§6.5.2.1 and 6.5.13. i is one past the last element.
  // Evaluating the right operand on the false path would access outside a.
  {
    const auto input = pp::preprocess(
        "int f(void) { int a[] = {7}; int i = 1; if (i < 1 && a[i] == 7) return 1; return 0; }", "guarded.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, "a short-circuit guard protects the subscript");
    if (body) {
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body).has_value(), "verify the guarded read in shared L1");
      if (lowered) {
        const auto& graph = lowered->body;
        const auto loads = [&](ir::BlockId block) {
          return std::ranges::count(graph.nodes_of(block), ir::Op::load,
                                    [&](ir::NodeId node) { return graph.node(node).op; });
        };
        const auto entry = ir::BlockId{0};
        const auto edges = graph.succs_of(graph.terminator(entry));
        check(edges.size() == 2 && loads(entry) == 1 && loads(edges.front().target) == 2 &&
              loads(edges.back().target) == 0,
              "only the true edge reloads the index and reads the array element");
      }
    }
  }

  for (const auto text : {"int f(void) { if (1) { return 7; } return 11; }",
                          "int f(void) { if (1) if (2) return 7; return 11; }",
                          "int f(void) { if (1) return 7; else return 11; return 13; }",
                          "int f(void) { if (1) { return 7; } else { return 11; } }",
                          "int f(void) { if (0) return 7; else if (1) return 11; else return 13; }",
                          "int f(void) { if (1) if (0) return 7; else return 11; else return 13; }",
                          "int f(void) { switch (0) { default: if (1) return 7; else return 11; } }",
                          "int f(void) { while (0) {} return 0; }",
                          "int f(void) { while (0) ; return 0; }",
                          "int f(void) { if (1) return 7; else ; return 0; }",
                          "int f(void) { do ; while (0); for (; 0;) ; return 0; }",
                          "int f(void) { for (;;) { while (1) break; return 7; } }",
                          "int f(void) { for (;;) { switch (1) { case 1: break; } return 7; } }",
                          "int f(void) { switch (0) { case 0: while (1) break; break; } return 0; }",
                          "int f(void) { for (;;) { if (0) continue; return 7; } }",
                          "int f(void) { int n=0; while (n) { while (n) n=0; } return n; }"}) {
    const auto input = pp::preprocess(text, "nested.c");
    check(input.diags.empty() && analyze(input.region), text);
  }

  // N3096 §§6.8.4.2, 6.8.6.4. Every switch entry, including the
  // unmatched path, reaches a return without a following statement.
  for (const auto text : {
           "int f(void) { switch (3) { case 1 + 2: return 7; default: return 9; } }",
           "int f(void) { switch (2) { default: return 9; case 1: case 2: return 7; } }",
           "int f(void) { switch (0) { case 1: default: return 7; } }"}) {
    const auto input = pp::preprocess(text, "terminal-switch.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body).has_value(), text);
  }

  // N3096 §6.9.1. A caller may discard the result when the closing
  // brace is reached. The source tree needs no synthetic return statement.
  for (const auto result : {int_type, ast::pointer_to(in, int_type)}) {
    const auto text = result == int_type ? "int f(void) {}" : "int *f(void) {}";
    const auto input = pp::preprocess(text, "empty-function.c");
    const auto start = body_begin(input.region);
    auto declaration = decl;
    declaration.type = ast::function_type(in, result, {}, {.linkage = ast::LangLinkage::c});
    const c23::DirectPrototype signature{declaration.type, {}, 0};
    const auto body = analyze_int_return_body(in, target, signature, input.region, start, body_end(input.region),
                                              &arena, lookup);
    check(input.diags.empty() && body && body->discardable_fallthrough &&
          in.ast.get<ast::Compound>(body->tree).stmts.size == 0 && in.ast.width(body->tree) == 2, text);
    if (!body) continue;
    const auto lowered = irgen::function_ir(in, irgen::FunctionInput{entity, declaration, *body, item, start}, facts);
    check(lowered && ir::verify(lowered->body), text);
    if (!lowered) continue;
    const auto& graph = lowered->body;
    const auto end = graph.terminator(ir::BlockId{0});
    const auto operands = graph.operands_of(end);
    check(graph.node(end).op == ir::Op::ret && operands.size() == 2 &&
          graph.value(operands.back()).type == ir::Ty::of(result),
          "the live end returns through the declared ABI without specifying a source-level value");
  }

  // Analyze and lower live exits, dead tails and partial returns without
  // consuming any result on a path that reaches the closing brace.
  for (const auto text : {
           "int f(void) { for (; 0;) return 5; }",
           "int f(void) { if (0) for (;;) return 5; }",
           "int f(void) { return 1; {} }",
           "int f(void) { if (0) return 7; }",
           "int f(void) { if (0) return 7; else ; }",
           "int f(void) { if (1) ; else return 11; }",
           "int f(void) { if (0) if (1) return 7; else return 11; }",
           "int f(void) { for (;;) { if (1) break; else return 7; } }",
           "int f(void) { for (;;) break; }",
           "int f(void) { for (;;) { if (0) break; return 1; } }",
           "int f(void) { if (1) return 7; if (2) return 11; }",
           "int f(void) { switch (0) { case 1: return 7; } }",
           "int f(void) { switch (1) { case 1: break; default: return 9; } }",
           "int f(void) { switch (0) { case 1: return 7; default: } }",
           "int f(void) { switch (0) { case 1: return 7; default: if (0) return 9; } }"}) {
    const auto input = pp::preprocess(text, "nonvoid-end.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body), text);
  }

  // N3096 §§6.2.1, 6.8.4.2. A completed inner scope leaves its
  // local slots in the body, but a later label bypasses no live binding.
  for (const auto text : {
           "int f(void) { int n=0; switch(n) { case 0: { int n=2; ++n; } case 1: ++n; } return n; }",
           "int f(void) { int n=0; switch(n) { case 0: for(int n=0; n; ++n) ; default: ++n; } return n; }"}) {
    const auto input = pp::preprocess(text, "switch-scope.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto slots = in.seqs.elements(body->locals);
    check(slots.size() == 2 && slots[0].name == slots[1].name, "retain two distinct shadowed slots");
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body).has_value(), "dispatch after the inner scope has closed");
  }
  // N3096 §§6.2.1, 6.8.4.2. Dispatch can bypass a declaration
  // without changing the lexical binding. Neither jump reads a skipped
  // initializer. In particular, break bypasses the for step and test.
  for (const auto text : {
           "int f(void) { int n=0; switch(n) { case 0: int n=2; case 1: break; } return n; }",
           "int f(void) { int n=0; switch(n) { for(int n=0; n; ++n) { default: break; } } return n; }"}) {
    const auto input = pp::preprocess(text, "switch-entry.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto slots = in.seqs.elements(body->locals);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(slots.size() == 2 && slots[0].name == slots[1].name &&
          !(slots[0].flags & ast::local_flag::bypass_indeterminate) &&
          (slots[1].flags & ast::local_flag::bypass_indeterminate) &&
          !(slots[1].flags & ast::local_flag::indeterminate) &&
          in.ast.get<ast::LocalVar>(slots[1].decl).init.id != ast::NodeId::none, text);
    const auto ret = in.ast.get<ast::Return>(stmts.back().id).value;
    const auto read = in.ast.get<ast::ImplicitConversion>(ret.id);
    check(in.ast.get<ast::LocalRef>(read.operand.id).local == 0,
          "the return after the switch reads the original n");
    const auto lowered = generate(*body, body_begin(input.region));
    check(lowered && ir::verify(lowered->body), text);
  }
  const auto check_switch_bindings = [&] {
    constexpr std::string_view text =
        "int f(int n) { switch(n) { case 0: int n=2, spare; static int saved; "
        "default: n=5; break; } int after=n; return after; }";
    const auto input = pp::preprocess(text, "switch-bindings.c");
    const auto start = body_begin(input.region);
    const auto params = std::span(input.region.tokens).subspan(2, start - 2);
    const auto parsed = c23::parse_direct_prototype(in, int_type, ast::Compatibility::spec, params, 2);
    check(input.diags.empty() && parsed && parsed->next_token == start, text);
    if (!parsed) return;
    const auto bind = [&](ast::NameId name, ast::QualType type, ast::u32 slot, ast::u32 token) {
      check(in.names.spelling(name) == "saved" && type == int_type && slot == 3 &&
            input.region.site(token).offset == text.find("saved"), text);
      return in.entities.add<ast::EntityId>(ast::seed("switch-bindings.c:saved"));
    };
    const auto evaluate = [](std::optional<ast::QualType>, ast::u32, ast::u32, c23::IntCallContext)
        -> std::expected<ast::ConstId, c23::IntReturnBodyError> {
      check(false, "a static with no initializer needs no expression evaluation");
      return ast::ConstId::none;
    };
    ast::u64 budget = 1024;
    const c23::StaticLocalContext statics{bind, evaluate, ast::Compatibility::spec, budget, item};
    const auto body = analyze_int_return_body(in, target, *parsed, input.region, start, body_end(input.region),
                                              &arena, lookup, {}, {}, false, {}, statics);
    check(body.has_value(), text);
    if (!body) return;
    const auto slots = in.seqs.elements(body->locals);
    check(slots.size() == 5, text);
    if (slots.size() != 5) return;
    for (unsigned i = 0; i < slots.size(); ++i) {
      check(bool(slots[i].flags & ast::local_flag::bypass_indeterminate) == (i == 1 || i == 2) &&
            bool(slots[i].flags & ast::local_flag::indeterminate) == (i == 2),
            std::format("switch-entry and omitted-initializer flags for slot {}", i));
    }
    check(in.ast.is<ast::StaticVar>(slots[3].decl), text);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    const auto sw = in.ast.get<ast::Switch>(stmts.front().id);
    const auto items = in.ast.children(in.ast.get<ast::Compound>(sw.body.id).stmts);
    const auto label = std::ranges::find_if(items, [&](auto child) { return in.ast.is<ast::Default>(child.id); });
    check(label != items.end(), text);
    if (label == items.end()) return;
    const auto at = start + stmts.front().at + sw.body.at + label->at;
    const auto assigned = in.ast.get<ast::Default>(label->id).stmt;
    const auto expr = in.ast.get<ast::ExprStmt>(assigned.id).expr;
    const auto discarded = in.ast.get<ast::ImplicitConversion>(expr.id);
    const auto store = in.ast.get<ast::ScalarAssign>(discarded.operand.id);
    const auto after = in.ast.get<ast::LocalVar>(slots[4].decl).init;
    const auto read = in.ast.get<ast::ImplicitConversion>(after.id);
    check(input.region.site(at).offset == text.find("default") &&
          input.region.site(at + assigned.at + expr.at).offset == text.find("n=5") &&
          in.ast.get<ast::LocalRef>(store.lhs.id).local == 1 &&
          in.ast.get<ast::LocalRef>(read.operand.id).local == 0,
          "direct entry stores to the shadow while the declaration after the switch sees the parameter");
  };
  check_switch_bindings();

  // Bound the sum of crossed automatic objects over all dispatch
  // edges in the function. Separate null statements avoid nesting labels.
  {
    std::string prefix = "int f(void) { switch(0) {\n";
    for (unsigned i = 0; i < 512; ++i) prefix += std::format("int v{}=0;\n", i);
    for (unsigned i = 0; i < 128; ++i) prefix += std::format("case {}: ;\n", i);
    const auto exact = pp::preprocess(prefix + "} return 0; }", "switch-limit.c");
    const auto accepted = analyze(exact.region);
    check(exact.diags.empty() && accepted && in.seqs.elements(accepted->locals).size() == 512,
          "128 labels crossing 512 automatic declarations fit the 65536-object budget");
    for (const auto extra : {"case 128: ;", "} switch(0) { int last=0; default: ;"}) {
      const auto text = prefix + extra + " } return 0; }";
      const auto input = pp::preprocess(text, "switch-excess.c");
      const auto body = analyze(input.region);
      check(input.diags.empty() && !body && has_problem(body.error(), IntReturnBodyProblem::case_entry_too_large) &&
            input.region.site(body.error().token).offset == text.find(text.contains("default") ? "default" : "case 128"),
            "diagnose the first case or default crossing the function budget at its keyword");
    }
  }

  // Each dispatch edge crosses all 4096 elements despite there
  // being only one array declaration and no explicit initializer.
  {
    std::string prefix = "int f(void) { switch(0) { long long row[4096];\n";
    for (unsigned i = 0; i < 16; ++i) prefix += std::format("case {}: ;\n", i);
    const auto exact = pp::preprocess(prefix + "} return 0; }", "switch-array-limit.c");
    const auto accepted = analyze(exact.region);
    check(exact.diags.empty() && accepted && in.seqs.elements(accepted->locals).size() == 1,
          "16 labels crossing 4096 elements fit the switch-entry budget");
    const auto excess = pp::preprocess(prefix + "case 16: ; } return 0; }", "switch-array-excess.c");
    const auto rejected = analyze(excess.region);
    check(excess.diags.empty() && !rejected &&
          has_problem(rejected.error(), IntReturnBodyProblem::case_entry_too_large) &&
          excess.region.site(rejected.error().token).offset == prefix.size(),
          "the seventeenth case exceeds the weighted budget at its keyword");
  }

  // On LP64, unary minus wraps at unsigned int width before the case
  // converts to long. Thus -1u and -1L are distinct (N3096 §§6.5.3.3, 6.8.4.2).
  {
    const auto input = pp::preprocess("int f(void) { switch(0L) { case -1u: ; case -1L: ; } return 0; }",
                                      "switch-width.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, "widen the unsigned negation before checking label uniqueness");
    if (body) {
      const auto root = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      const auto sw = in.ast.get<ast::Switch>(root.front().id);
      const auto labels = in.ast.children(in.ast.get<ast::Compound>(sw.body.id).stmts);
      const auto type = ast::builtin(in, ast::Builtin::long_);
      check(labels.size() == 2 && in.ast.get<ast::Case>(labels[0].id).value == ast::int_value(in, target, type, 4294967295L) &&
            in.ast.get<ast::Case>(labels[1].id).value == ast::int_value(in, target, type, -1),
            "converted long cases hold UINT_MAX and negative one");
    }
  }

  // N3096 §§6.6, 6.8.4.2. Resolve nested conditional colons before
  // consuming the label colon. Convert only after evaluating the ICE.
  {
    constexpr std::string_view text =
        "int f(void) { switch (0UL) { "
        "case 1 ? 0 ? 7 : 3 : 8: ; case 0 ? 8 : 0 ? 5 : 6: ; "
        "case 1 || (9 / 0): ; case 0 && (1 << 32): ; "
        "case 0 ? 1, 2 : 13: ; case 1 ? 17 : (2, 3): ; "
        "case (unsigned char)(250 + 20): ; case 0U - 1: ; "
        "case 1ULL << 40: ; } return 0; }";
    const auto input = pp::preprocess(text, "computed.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      const auto sw = in.ast.get<ast::Switch>(stmts.front().id);
      const auto labels = in.ast.children(in.ast.get<ast::Compound>(sw.body.id).stmts);
      const auto type = ast::builtin(in, ast::Builtin::unsigned_long);
      std::vector<ast::ConstId> values;
      for (const auto label : labels) values.push_back(in.ast.get<ast::Case>(label.id).value);
      std::vector<ast::ConstId> expected;
      for (const auto value : {3L, 6L, 1L, 0L, 13L, 17L, 14L, 4294967295L, 1099511627776L})
        expected.push_back(ast::int_value(in, target, type, value));
      check(values == expected, "fold each selected operand at its own width before widening the case");
    }
    const auto promoted = pp::preprocess(
        "int f(void) { switch ((unsigned char)0) { case 0 - 1: ; case 250 + 5: ; } return 0; }", "promoted.c");
    check(promoted.diags.empty() && analyze(promoted.region),
          "promoting the control to int keeps negative one and 255 distinct");
  }

  // N3096 §§6.8.1, 6.8.4.2. Case values use the promoted controlling
  // type. Consecutive labels and fallthrough are distinct entry edges.
  {
    constexpr std::string_view text =
        "int f(void) { int n = 2; switch ((unsigned char)n) { case -1: case +2: ++n; "
        "case 'A': break; default: } return n; }";
    const auto input = pp::preprocess(text, "switch.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      check(stmts.size() == 3 && in.ast.is<ast::Switch>(stmts[1].id), "retain the shared switch node");
      if (stmts.size() == 3 && in.ast.is<ast::Switch>(stmts[1].id)) {
        const auto sw = in.ast.get<ast::Switch>(stmts[1].id);
        const auto start = body_begin(input.region) + stmts[1].at;
        const auto promoted = in.ast.get<ast::ImplicitConversion>(sw.condition.id);
        check(sw.init.id == ast::NodeId::none && promoted.conversion == ast::ConversionKind::integral &&
              promoted.info.type == int_type && input.region.site(start + sw.condition.at).offset == text.find("(unsigned"),
              "integer-promote the controlling byte without a truth conversion");
        const auto items = in.ast.children(in.ast.get<ast::Compound>(sw.body.id).stmts);
        const auto base = start + sw.body.at;
        check(!items.empty() && in.ast.is<ast::Default>(items.back().id) &&
              in.ast.get<ast::Default>(items.back().id).stmt.id == ast::NodeId::none &&
              in.ast.width(items.back().id) == 2 && input.region.site(base + items.back().at).offset == text.find("default"),
              "a trailing default label has no synthetic statement");
        std::vector<ast::ConstId> values;
        std::vector<std::size_t> positions;
        for (auto item : items) {
          auto at = base + item.at;
          while (item.id != ast::NodeId::none && in.ast.is<ast::Case>(item.id)) {
            const auto label = in.ast.get<ast::Case>(item.id);
            values.push_back(label.value);
            positions.push_back(input.region.site(at).offset);
            item = label.stmt;
            at += item.at;
          }
        }
        check(values == std::vector{ast::int_value(in, target, int_type, -1), ast::int_value(in, target, int_type, 2),
                                    ast::int_value(in, target, int_type, 65)} &&
              positions == std::vector{text.find("case -1"), text.find("case +2"), text.find("case 'A'")},
              "retain signed and character case values with each written keyword");
      }
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body).has_value(), "verify switch dispatch in shared L1");
      if (lowered) {
        const auto& graph = lowered->body;
        const auto edges = [&](ir::BlockId block) { return graph.succs_of(graph.terminator(block)); };
        auto dispatch = ir::BlockId{0};
        std::vector<ir::BlockId> labels;
        for (unsigned i = 0; i < 3 && edges(dispatch).size() == 2; ++i) {
          labels.push_back(edges(dispatch)[0].target);
          dispatch = edges(dispatch)[1].target;
        }
        check(labels.size() == 3 && edges(dispatch).size() == 1, "three comparisons followed by a default jump");
        if (labels.size() == 3 && edges(dispatch).size() == 1) {
          const auto fallback = edges(dispatch)[0].target;
          const auto flows = [&](ir::BlockId from, ir::BlockId to) {
            return edges(from).size() == 1 && edges(from)[0].target == to;
          };
          check(flows(labels[0], labels[1]) && flows(labels[1], labels[2]) &&
                edges(fallback).size() == 1 && flows(labels[2], edges(fallback)[0].target) &&
                graph.node(graph.terminator(edges(fallback)[0].target)).op == ir::Op::ret,
                "fall through stacked labels and the update, then break past the default");
        }
      }
    }
  }

  // N3096 §§6.8.3, 6.8.5.2, 6.8.6.2–3. The condition follows
  // the body and the trailing semicolon belongs to the do statement.
  {
    constexpr std::string_view text =
        "int f(void) { int n = 0; do { ; if (n) continue; break; } while (n); return n; }";
    const auto input = pp::preprocess(text, "do.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      check(stmts.size() == 3 && in.ast.is<ast::Do>(stmts[1].id), "one do loop before the return");
      if (stmts.size() == 3 && in.ast.is<ast::Do>(stmts[1].id)) {
        const auto loop = in.ast.get<ast::Do>(stmts[1].id);
        const auto anchor = body_begin(input.region) + stmts[1].at;
        const auto items = in.ast.children(in.ast.get<ast::Compound>(loop.body.id).stmts);
        check(loop.body.at == 1 && in.ast.width(stmts[1].id) == 17 &&
              input.region.site(anchor + loop.condition.at).offset == text.rfind("n)") &&
              in.ast.get<ast::ImplicitConversion>(loop.condition.id).conversion == ast::ConversionKind::boolean,
              "the shared Do tests the written operand after the body");
        check(items.size() == 3, "null, selection and break stay distinct");
        if (items.size() == 3) {
          const auto base = anchor + loop.body.at;
          const auto jump = in.ast.get<ast::If>(items[1].id).then_;
          check(in.ast.is<ast::ExprStmt>(items[0].id) && in.ast.width(items[0].id) == 1 &&
                in.ast.get<ast::ExprStmt>(items[0].id).expr.id == ast::NodeId::none &&
                input.region.site(base + items[0].at).offset == text.find("; if"),
                "the null statement retains its semicolon without a value");
          check(in.ast.is<ast::Continue>(jump.id) && in.ast.width(jump.id) == 2 &&
                input.region.site(base + items[1].at + jump.at).offset == text.find("continue") &&
                in.ast.is<ast::Break>(items[2].id) && in.ast.width(items[2].id) == 2 &&
                input.region.site(base + items[2].at).offset == text.find("break"),
                "both jump nodes include their own semicolon and point to the keyword");
        }
      }
    }
  }

  {
    const auto input = pp::preprocess("int f(void) { do continue; while (0); return 7; }", "continue.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, "permit a single continue as the do body");
    if (body) {
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body).has_value(), "verify the post-test loop in common L1");
      if (lowered) {
        const auto& graph = lowered->body;
        const auto edges = [&](ir::BlockId id) { return graph.succs_of(graph.terminator(id)); };
        const auto entry = edges(ir::BlockId{0});
        check(entry.size() == 1 && edges(entry[0].target).size() == 1, "enter the body before testing");
        if (entry.size() == 1 && edges(entry[0].target).size() == 1) {
          const auto test = edges(edges(entry[0].target)[0].target);
          check(test.size() == 2 && test[0].target == entry[0].target &&
                graph.node(graph.terminator(test[1].target)).op == ir::Op::ret,
                "continue reaches the test, whose true edge repeats and false edge returns");
        }
      }
    }
  }

  for (const auto levels : {128u, 129u, 4096u}) {
    const auto text = "int f(void) {" + std::string(levels, '{') + std::string(levels, '}') + "return 0; }";
    const auto input = pp::preprocess(text, "statement-depth.c");
    const auto body = analyze(input.region);
    if (levels == 128) {
      check(body.has_value(), "128 nested compounds fit within the statement budget");
    } else {
      check(!body && has_problem(body.error(), IntReturnBodyProblem::statement_nesting_too_deep) &&
            body.error().token == body_begin(input.region) + 129,
            "stop at the first excess block even on much deeper input");
    }
  }

  // N3096 §§6.8.5.3 and 6.2.1. The initializer executes once. Its
  // declaration covers the condition, iteration expression and body only.
  for (const std::string_view init : {"i = 2", "", "int i = 2"}) {
    const auto text = std::format(
        "int f(void) {{ int i = 3; int sum = 0; for ({}; i; i = i - 1) sum += i; return i; }}", init);
    const auto input = pp::preprocess(text, "for.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto start = body_begin(input.region);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(stmts.size() == 4 && in.ast.is<ast::For>(stmts[2].id), text);
    if (stmts.size() != 4 || !in.ast.is<ast::For>(stmts[2].id)) continue;
    const auto loop = in.ast.get<ast::For>(stmts[2].id);
    const auto at = start + stmts[2].at;
    const auto offset = [&](ast::Child child) { return input.region.locs[at + child.at].offset; };
    const bool scoped = init.starts_with("int");
    const auto slot = scoped ? 2u : 0u;
    check(init.empty() ? in.ast.is<ast::ExprStmt>(loop.init.id) &&
                             in.ast.get<ast::ExprStmt>(loop.init.id).expr.id == ast::NodeId::none :
          offset(loop.init) == text.find(init) && (scoped ? in.ast.is<ast::DeclStmt>(loop.init.id)
                                                          : in.ast.is<ast::ExprStmt>(loop.init.id)),
          "the shared For distinguishes omitted, declared and assigned initialization");
    check(offset(loop.condition) == text.find("i; i =") && offset(loop.increment) == text.find("i = i") &&
          offset(loop.body) == text.find("sum +=") &&
          input.region.locs[at + in.ast.width(stmts[2].id) - 1].offset == text.find("; return"),
          "keep all control operands and the end of the substatement at their own tokens");
    const auto read_slot = [&](ast::NodeId id) {
      const auto load = in.ast.get<ast::ImplicitConversion>(id);
      return in.ast.get<ast::LocalRef>(load.operand.id).local;
    };
    const auto truth = in.ast.get<ast::ImplicitConversion>(loop.condition.id);
    const auto store = [&](ast::NodeId id) {
      const auto discarded = in.ast.get<ast::ImplicitConversion>(id);
      check(discarded.conversion == ast::ConversionKind::to_void, "the loop discards both updates");
      return discarded.operand.id;
    };
    const auto step = in.ast.get<ast::ScalarAssign>(store(loop.increment.id));
    const auto update = in.ast.get<ast::ScalarAssign>(store(in.ast.get<ast::ExprStmt>(loop.body.id).expr.id));
    check(step.info.category == ast::ValueCategory::prvalue && update.op == ast::AssignOp::add,
          "distinguish the simple iteration assignment from the compound body update");
    check(truth.conversion == ast::ConversionKind::boolean && read_slot(truth.operand.id) == slot &&
          in.ast.get<ast::LocalRef>(step.lhs.id).local == slot && read_slot(update.rhs.id) == slot &&
          read_slot(in.ast.get<ast::Return>(stmts.back().id).value.id) == 0,
          "the loop uses its current binding and the return sees the outer i");
    const auto lowered = generate(*body, start);
    check(lowered && ir::verify(lowered->body).has_value(), "verify the common for-loop CFG");
    if (!lowered) continue;
    const auto& graph = lowered->body;
    const auto stores = [&](ir::BlockId block) {
      return std::ranges::count(graph.nodes_of(block), ir::Op::store, [&](auto node) { return graph.node(node).op; });
    };
    const auto entry = ir::BlockId{0};
    const auto initial = graph.succs_of(graph.terminator(entry));
    check(initial.size() == 1 && stores(entry) == (init.empty() ? 2 : 3), "run the optional initializer only at entry");
    if (initial.size() != 1) continue;
    const auto head = initial.front().target;
    const auto edges = graph.succs_of(graph.terminator(head));
    check(edges.size() == 2 && stores(head) == 0, "test before the first trip and on every back edge");
    if (edges.size() != 2) continue;
    const auto next = graph.succs_of(graph.terminator(edges.front().target));
    check(next.size() == 1 && stores(edges.front().target) == 1 && stores(edges.back().target) == 0,
          "the false edge skips the body and iteration stores");
    if (next.size() != 1) continue;
    const auto increment = next.front().target;
    const auto back = graph.succs_of(graph.terminator(increment));
    check(stores(increment) == 1 && back.size() == 1 && back.front().target == head,
          "execute the iteration store after the body and loop back to the condition");
  }

  // N3096 §§6.3.2.1–2 and 6.8.3. Discarding an integer expression
  // retains the same value computation as returning it, including a read
  // of a bare lvalue. The semicolon belongs only to the statement.
  for (const auto operand : {"n", "17", "'x'", "!n", "~n", "+n", "-n", "2 * n", "(int)n",
                             "sizeof n == sizeof(int)", "&n == &n", "n && ++n", "n || --n",
                             "n ? ++n : --n", "(n++, n)"}) {
    const auto text = std::format("int f(void) {{ int n=2; {0}; return {0}; }}", operand);
    const auto input = pp::preprocess(text, "discard.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(stmts.size() == 3 && in.ast.is<ast::ExprStmt>(stmts[1].id), text);
    if (stmts.size() != 3 || !in.ast.is<ast::ExprStmt>(stmts[1].id)) continue;
    const auto expr = in.ast.get<ast::ExprStmt>(stmts[1].id).expr;
    const auto discard = in.ast.get<ast::ImplicitConversion>(expr.id);
    const auto returned = in.ast.get<ast::Return>(stmts[2].id).value;
    check(expr.at == 0 && discard.conversion == ast::ConversionKind::to_void &&
          ast::is_void(in, discard.info.type) && discard.operand.at == 0 && discard.operand.id == returned.id &&
          in.ast.width(expr.id) == in.ast.width(returned.id) && in.ast.width(stmts[1].id) == in.ast.width(expr.id) + 1,
          text);
  }

  // N3096 §§6.5.13–15, 6.5.17 and 6.8.5.3. The middle arm owns its
  // value comma. The outer comma sequences two discarded expressions.
  {
    constexpr std::string_view text =
        "int f(void) { int i=2; int n=0; for (i && ++n; i; --i + 1) i ? n++, n : --n, n || ++n; return n; }";
    const auto input = pp::preprocess(text, "discard-loop.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      const auto loop = in.ast.get<ast::For>(stmts[2].id);
      const auto discarded = [&](ast::NodeId id) {
        const auto cast = in.ast.get<ast::ImplicitConversion>(id);
        check(cast.conversion == ast::ConversionKind::to_void && ast::is_void(in, cast.info.type) &&
              cast.operand.at == 0 && in.ast.width(cast.operand.id) == in.ast.width(id), text);
        return cast.operand.id;
      };
      const auto logical = [&](ast::NodeId id, ast::OrderedOp op) {
        const auto result = in.ast.get<ast::ImplicitConversion>(discarded(id));
        const auto test = in.ast.get<ast::OrderedBinary>(result.operand.id);
        const auto rhs = in.ast.get<ast::ImplicitConversion>(test.rhs.id);
        check(result.conversion == ast::ConversionKind::integral && result.info.type == int_type &&
              test.op == op && test.rhs.at == 2 && rhs.conversion == ast::ConversionKind::boolean &&
              in.ast.get<ast::Unary>(rhs.operand.id).op == ast::UnaryOp::pre_inc, text);
      };
      logical(in.ast.get<ast::ExprStmt>(loop.init.id).expr.id, ast::OrderedOp::logical_and);
      const auto step = in.ast.get<ast::Binary>(discarded(loop.increment.id));
      check(step.op == ast::BinaryOp::add && in.ast.get<ast::Unary>(step.lhs.id).op == ast::UnaryOp::pre_dec &&
            step.rhs.at == 3 && in.ast.width(loop.increment.id) == 4, text);
      const auto chain = in.ast.get<ast::OrderedBinary>(in.ast.get<ast::ExprStmt>(loop.body.id).expr.id);
      check(chain.op == ast::OrderedOp::comma && ast::is_void(in, chain.info.type) && chain.rhs.at == 10, text);
      logical(chain.rhs.id, ast::OrderedOp::logical_or);
      const auto choice = in.ast.get<ast::Conditional>(discarded(chain.lhs.id));
      const auto middle = in.ast.get<ast::OrderedBinary>(choice.then_.id);
      check(choice.info.type == int_type && choice.then_.at == 2 && choice.else_.at == 7 &&
            middle.op == ast::OrderedOp::comma && middle.info.type == int_type && middle.rhs.at == 3 &&
            in.ast.get<ast::Unary>(discarded(middle.lhs.id)).op == ast::UnaryOp::post_inc &&
            in.ast.get<ast::Unary>(choice.else_.id).op == ast::UnaryOp::pre_dec, text);
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body).has_value() &&
            std::ranges::count(lowered->body.nodes, ir::Op::store, &ir::Node::op) == 7,
            "keep both initializations and each of the five conditional or sequenced updates once");
    }
  }

  // N3096 §§6.5.17, 6.8.3, 6.8.5.3. Each comma sequences the
  // complete left operand before the next effect. Only the statement
  // (or the initializer statement) owns a trailing semicolon.
  {
    constexpr std::string_view text =
        "int f(void) { int i=1; int n=0; for (i=2, n=i; i; --i, n+=i) n++, n+=i, ++n; return n; }";
    const auto input = pp::preprocess(text, "comma.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (body) {
      const auto statements = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      const auto loop = in.ast.get<ast::For>(statements[2].id);
      const auto start = body_begin(input.region);
      const auto at = start + statements[2].at;
      const auto void_type = ast::builtin(in, ast::Builtin::void_);
      const auto sequence = [&](ast::NodeId id, ast::u32 width, ast::u32 rhs) {
        const auto comma = in.ast.get<ast::OrderedBinary>(id);
        check(comma.op == ast::OrderedOp::comma && comma.info.type == void_type &&
              comma.info.category == ast::ValueCategory::prvalue && in.ast.width(id) == width &&
              comma.lhs.at == 0 && comma.rhs.at == rhs && in.ast.width(comma.lhs.id) + 1 == rhs &&
              in.ast.width(comma.rhs.id) + rhs == width, "ordered discarded comma spans both operands");
        return comma;
      };
      const auto effect = [&](ast::Child child) {
        const auto discard = in.ast.get<ast::ImplicitConversion>(child.id);
        check(discard.info.type == void_type && discard.conversion == ast::ConversionKind::to_void &&
              discard.operand.at == 0 && in.ast.width(discard.operand.id) == in.ast.width(child.id),
              "each individual update is discarded at its own source range");
        return discard.operand.id;
      };
      const auto init = sequence(in.ast.get<ast::ExprStmt>(loop.init.id).expr.id, 7, 4);
      const auto step = sequence(loop.increment.id, 6, 3);
      const auto outer = sequence(in.ast.get<ast::ExprStmt>(loop.body.id).expr.id, 9, 7);
      const auto inner = sequence(outer.lhs.id, 6, 3);
      check(in.ast.width(loop.init.id) == 8 && in.ast.width(loop.body.id) == 10 &&
            input.region.locs[at + loop.init.at + init.rhs.at].offset == text.find("n=i") &&
            input.region.locs[at + loop.increment.at + step.rhs.at].offset == text.find("n+=i") &&
            input.region.locs[at + loop.body.at + inner.rhs.at].offset == text.rfind("n+=i") &&
            input.region.locs[at + loop.body.at + outer.rhs.at].offset == text.find("++n"),
            "preserve each right operand position in a left-associated chain");
      check(in.ast.is<ast::ScalarAssign>(effect(init.lhs)) && in.ast.is<ast::ScalarAssign>(effect(init.rhs)) &&
            in.ast.get<ast::Unary>(effect(step.lhs)).op == ast::UnaryOp::pre_dec &&
            in.ast.get<ast::ScalarAssign>(effect(step.rhs)).op == ast::AssignOp::add &&
            in.ast.get<ast::Unary>(effect(inner.lhs)).op == ast::UnaryOp::post_inc &&
            in.ast.get<ast::ScalarAssign>(effect(inner.rhs)).op == ast::AssignOp::add &&
            in.ast.get<ast::Unary>(effect(outer.rhs)).op == ast::UnaryOp::pre_inc, text);
      const auto lowered = generate(*body, start);
      check(lowered && ir::verify(lowered->body).has_value() &&
            std::ranges::count(lowered->body.nodes, ir::Op::store, &ir::Node::op) == 9,
            "the loop preserves two declarations and all seven sequenced stores");
    }
  }

  // N3096 §§6.5.2.4 and 6.5.3.1. Reuse the update under a discard
  // in either position, with the slot at its written side of the operator.
  struct Step {
    std::string_view text;
    ast::UnaryOp op;
    ast::u32 name_at;
  };
  for (const auto& [step, op, name_at] : std::array{
           Step{"++i", ast::UnaryOp::pre_inc, 1}, Step{"--i", ast::UnaryOp::pre_dec, 1},
           Step{"i++", ast::UnaryOp::post_inc, 0}, Step{"i--", ast::UnaryOp::post_dec, 0}}) {
    // N3096 §§6.5.2.4/2 and 6.5.3.1/2. The same read feeds the
    // update and the old result. A prefix result is the stored value.
    {
      const auto program = std::format("int f(void) {{ int i = 7; return {}; }}", step);
      const auto input = pp::preprocess(program, "step-value.c");
      const auto body = analyze(input.region);
      check(input.diags.empty() && body, program);
      if (!body) continue;
      const auto start = body_begin(input.region);
      const auto stmt = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts).back();
      const auto result = in.ast.get<ast::Return>(stmt.id).value;
      check(in.ast.is<ast::Unary>(result.id), "C returns the update value without an lvalue conversion");
      if (!in.ast.is<ast::Unary>(result.id)) continue;
      const auto update = in.ast.get<ast::Unary>(result.id);
      const auto operand = in.ast.get<ast::LocalRef>(update.operand.id);
      check(update.op == op && update.info.category == ast::ValueCategory::prvalue && update.info.type == int_type &&
            update.operand.at == name_at && operand.local == 0 && operand.info.category == ast::ValueCategory::lvalue &&
            input.region.locs[start + stmt.at + result.at + name_at].offset == program.rfind('i'), program);
      const auto lowered = generate(*body, start);
      check(lowered && ir::verify(lowered->body), program);
      if (!lowered) continue;
      const auto& graph = lowered->body;
      std::vector<ir::NodeId> loads, stores;
      for (const auto id : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(id).op == ir::Op::load) loads.push_back(id);
        if (graph.node(id).op == ir::Op::store) stores.push_back(id);
      }
      check(loads.size() == 1 && stores.size() == 2, "initialize once, then read and update the slot once");
      if (loads.size() != 1 || stores.size() != 2) continue;
      const auto old = graph.results_of(loads.front()).back();
      const auto written = graph.operands_of(stores.back()).back();
      const auto arithmetic = ir::NodeId(graph.value(written).def);
      const auto ret = graph.terminator(ir::BlockId{0});
      check(graph.node(arithmetic).op == (step.contains("++") ? ir::Op::add : ir::Op::sub) &&
            graph.operands_of(arithmetic).front() == old &&
            graph.operands_of(stores.back())[1] == graph.operands_of(loads.front()).back() &&
            graph.node(ret).op == ir::Op::ret && graph.operands_of(ret).back() == (name_at ? written : old), program);
    }
    const auto text = std::format(
        "int f(void) {{ unsigned long i = 0; int run = 1; for (; run; {0}) {{ {0}; run = 0; }} return i == 0; }}", step);
    const auto input = pp::preprocess(text, "step.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    const auto loop = in.ast.get<ast::For>(stmts[2].id);
    const auto items = in.ast.children(in.ast.get<ast::Compound>(loop.body.id).stmts);
    const auto start = body_begin(input.region);
    const auto anchor = start + stmts[2].at;
    const auto check_step = [&](ast::Child expression, ast::u32 parent, std::size_t byte) {
      const auto discard = in.ast.get<ast::ImplicitConversion>(expression.id);
      const auto update = in.ast.get<ast::Unary>(discard.operand.id);
      const auto slot = in.ast.get<ast::LocalRef>(update.operand.id);
      const auto at = parent + expression.at + discard.operand.at;
      check(discard.conversion == ast::ConversionKind::to_void && in.ast.width(expression.id) == 2 &&
            update.op == op && update.info.category == ast::ValueCategory::prvalue &&
            update.info.type == slot.info.type && slot.local == 0 && slot.info.type == ast::builtin(in, ast::Builtin::unsigned_long) &&
            update.operand.at == name_at && input.region.locs[at].offset == byte &&
            input.region.locs[at + name_at].offset == byte + step.find('i'), text);
    };
    check_step(loop.increment, anchor, text.find(step));
    check_step(in.ast.get<ast::ExprStmt>(items[0].id).expr, anchor + loop.body.at + items[0].at, text.rfind(step));
    const auto lowered = generate(*body, start);
    check(lowered && ir::verify(lowered->body).has_value(), "verify discarded updates on unsigned long");
    if (!lowered) continue;
    const auto step_op = step.contains("++") ? ir::Op::add : ir::Op::sub;
    check(std::ranges::count(lowered->body.nodes, step_op, &ir::Node::op) == 2 &&
          std::ranges::none_of(lowered->body.nodes, [&](const auto& node) {
            return node.op == step_op && (node.flags & ir::bit(ir::Flag::nsw));
          }), "both unsigned updates retain wraparound semantics");
  }
  {
    const auto input = pp::preprocess("int f(void) { for (;;) return 5; return 0; }", "omitted.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, "a for header may omit all three expressions");
    if (body) {
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      const auto loop = in.ast.get<ast::For>(stmts.front().id);
      check(in.ast.is<ast::ExprStmt>(loop.init.id) && in.ast.get<ast::ExprStmt>(loop.init.id).expr.id == ast::NodeId::none &&
            loop.condition.id == ast::NodeId::none && loop.increment.id == ast::NodeId::none,
            "the empty initializer retains its semicolon and omitted expressions have no draft handles");
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body).has_value() &&
            std::ranges::none_of(lowered->body.nodes, [](const auto& node) { return node.op == ir::Op::cond_br; }),
            "an omitted condition needs no test before the body");
    }
  }

  // N3096 §§6.8.5.3, 6.8.6.4 (#4096). Only the guarded return can
  // leave this loop. Its omitted condition needs no synthetic exit.
  {
    const auto input = pp::preprocess(
        "int f(void) { for (int i = 0; ; ++i) { unsigned char b = i; if (b == 255) return b - 256; } }",
        "terminal-for.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, "a terminal for with an omitted condition needs no trailing return");
    if (body) {
      const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
      check(stmts.size() == 1 && in.ast.is<ast::For>(stmts.front().id), "preserve the single terminal loop");
      if (stmts.size() == 1 && in.ast.is<ast::For>(stmts.front().id)) {
        const auto loop = in.ast.get<ast::For>(stmts.front().id);
        check(loop.condition.id == ast::NodeId::none && loop.increment.id != ast::NodeId::none &&
              in.ast.is<ast::DeclStmt>(loop.init.id), "omit only the controlling expression");
      }
      const auto lowered = generate(*body, body_begin(input.region));
      check(lowered && ir::verify(lowered->body).has_value() &&
            std::ranges::count_if(lowered->body.nodes, [](const auto& node) { return node.op == ir::Op::ret; }) == 1,
            "the guarded return is the sole return in verified IR");
    }
  }

  // N3096 §§6.5.2.1, 6.5.2.4 and 6.5.3.1. The update evaluates
  // samples[i] once and stores through the same address it read.
  for (const bool prefix : {true, false}) {
    const auto text = std::format(
        "int f(void) {{ int samples[] = {{0}}; unsigned int bins[] = {{4294967295U}}; int i=0; {} return 0; }}",
        prefix ? "++bins[samples[i]];" : "bins[samples[i]]--;");
    const auto input = pp::preprocess(text, "histogram.c");
    const auto body = analyze(input.region);
    check(input.diags.empty() && body, text);
    if (!body) continue;
    const auto start = body_begin(input.region);
    const auto stmts = in.ast.children(in.ast.get<ast::Compound>(body->tree).stmts);
    check(stmts.size() == 5 && in.ast.is<ast::ExprStmt>(stmts[3].id), "the discarded update is one statement");
    if (stmts.size() != 5 || !in.ast.is<ast::ExprStmt>(stmts[3].id)) continue;
    const auto expr = in.ast.get<ast::ExprStmt>(stmts[3].id).expr;
    const auto discard = in.ast.get<ast::ImplicitConversion>(expr.id);
    const auto step = in.ast.get<ast::Unary>(discard.operand.id);
    const auto target_at = start + stmts[3].at + expr.at + discard.operand.at + step.operand.at;
    const auto bin = in.ast.get<ast::Unary>(step.operand.id);
    const auto address = in.ast.get<ast::Binary>(bin.operand.id);
    const auto index = in.ast.get<ast::ImplicitConversion>(address.rhs.id);
    const auto sample = in.ast.get<ast::Unary>(index.operand.id);
    const auto count_type = ast::builtin(in, ast::Builtin::unsigned_int);
    check(discard.conversion == ast::ConversionKind::to_void &&
          step.op == (prefix ? ast::UnaryOp::pre_inc : ast::UnaryOp::post_dec) &&
          step.info.category == ast::ValueCategory::prvalue && step.info.type == count_type &&
          bin.op == ast::UnaryOp::deref && bin.info.category == ast::ValueCategory::lvalue &&
          bin.info.type == count_type && address.op == ast::BinaryOp::add &&
          index.conversion == ast::ConversionKind::lvalue_to_rvalue && index.info.type == int_type &&
          sample.op == ast::UnaryOp::deref && sample.info.category == ast::ValueCategory::lvalue,
          "read the inner int index and retain the outer unsigned lvalue");
    check(in.ast.width(step.operand.id) == 7 && in.ast.width(expr.id) == 8 &&
          input.region.locs[target_at].offset == text.rfind("bins") &&
          input.region.locs[target_at + bin.operand.at + address.rhs.at].offset == text.rfind("samples"),
          "both index levels keep their written spans under either step operator");
    const auto lowered = generate(*body, start);
    check(lowered && ir::verify(lowered->body).has_value(), "verify shared L1 for indexed updates");
    if (!lowered) continue;
    const auto& graph = lowered->body;
    std::vector<ir::NodeId> loads, stores;
    for (const auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op == ir::Op::load) loads.push_back(node);
      if (graph.node(node).op == ir::Op::store) stores.push_back(node);
    }
    check(loads.size() == 3 && !stores.empty(), "read i, samples[i] and the old bin exactly once");
    if (loads.size() != 3 || stores.empty()) continue;
    const auto stored = graph.operands_of(stores.back());
    const auto operation = ir::NodeId(graph.value(stored.back()).def);
    check(stored[1] == graph.operands_of(loads.back()).back() &&
          graph.value(stored.back()).type == ir::Ty::of(count_type) &&
          graph.node(operation).op == (prefix ? ir::Op::add : ir::Op::sub) &&
          !(graph.node(operation).flags & ir::bit(ir::Flag::nsw)) &&
          graph.operands_of(operation).front() == graph.results_of(loads.back()).back(),
          "write the unsigned update through the original bin address, permitting wraparound");
  }

  auto expect_failure = [&](std::string_view text, auto problem, ast::u32 relative) {
    const auto input = pp::preprocess(text, "unsupported.c");
    const auto result = analyze(input.region);
    check(!result && has_problem(result.error(), problem) && result.error().token == body_begin(input.region) + relative,
          text);
  };
  // An explicit return still has to supply a value, even in dead code.
  expect_failure("int f(void) { return 1; return; }", IntReturnBodyProblem::missing_return_value, 5);
  expect_failure("int f(void) { return; }", IntReturnBodyProblem::missing_return_value, 2);
  expect_failure("int f(void) { for (;;) return; }", IntReturnBodyProblem::missing_return_value, 7);
  expect_failure("int f(void) { int x = ; return 1; }", IntReturnBodyProblem::missing_local_initializer, 4);
  expect_failure("int f(void) { int x = , y; return 1; }", IntReturnBodyProblem::missing_local_initializer, 4);
  expect_failure("int f(void) { int x }", IntReturnBodyProblem::expected_semicolon, 3);
  expect_failure("int f(void) { int x = x; return 1; }", IntReturnBodyProblem::self_initializer, 4);
  expect_failure("int f(void) { int x = y; int y = 1; return 1; }", IntReturnBodyProblem::unsupported_local_initializer, 4);
  expect_failure("int f(void) { int x = 1; int x = 2; return x; }", IntReturnBodyProblem::duplicate_local_name, 7);
  expect_failure("int f(void) { int *x = 1; return 1; }", c23::IntExpressionProblem::nonzero_pointer_assignment, 5);
  expect_failure("int f(void) { int x = 1 + y; return x; }", IntReturnBodyProblem::unsupported_local_initializer, 6);
  expect_failure("int f(void) { int x = 1, x = 2; return x; }", IntReturnBodyProblem::duplicate_local_name, 6);
  expect_failure("int f(void) { int x = 1, y = x + y; return y; }", IntReturnBodyProblem::self_initializer, 10);
  expect_failure("int f(void) { int x = y, y = 1; return x; }", IntReturnBodyProblem::unsupported_local_initializer, 4);
  expect_failure("int f(void) { int x = 1; while (0) { int x = x; } return x; }",
                 IntReturnBodyProblem::self_initializer, 14);
  expect_failure("int f(void) { while (0) { int n=0; } return n; }", c23::IntExpressionProblem::unresolved_identifier, 13);
  // A standalone body without a function identity cannot own static storage.
  expect_failure("int f(void) { static int x = 1; return x; }", IntReturnBodyProblem::unsupported_statement, 1);
  expect_failure("int f(void) { return 1uz; }", c23::IntExpressionProblem::unsupported_integer_constant, 2);
  expect_failure("int f(void) { return 9223372036854775808; }", c23::IntExpressionProblem::unsupported_integer_constant, 2);
  expect_failure("int f(void) { return 1 }", IntReturnBodyProblem::expected_semicolon, 3);
  expect_failure("int f(void) { return 1;", IntReturnBodyProblem::expected_close_brace, 4);
  expect_failure("int f(void) { return 1; } int g(void);", IntReturnBodyProblem::unexpected_token_after_body, 5);
  expect_failure("int f(void) { return (void){37}; }", c23::IntExpressionProblem::incomplete_compound_literal_type, 3);
  expect_failure("int f(void) { return (static int){37}; }", c23::IntExpressionProblem::unsupported_compound_literal_storage, 3);
  expect_failure("int f(void) { return (int){37, 5}; }", c23::IntExpressionProblem::excess_compound_literal_initializer, 8);
  expect_failure("int f(void) { return (int){37; }", c23::IntExpressionProblem::expected_compound_literal_close_brace, 7);
  expect_failure("int f(void) { if (1) return (int){37}; return 11; }",
                 c23::IntExpressionProblem::unsupported_compound_literal_context, 6);
  expect_failure("int f(void) { return sizeof (int){37}; }", c23::IntExpressionProblem::unsupported_compound_literal_context, 3);
  expect_failure("int f(void) { if 1) return 7; return 11; }", IntReturnBodyProblem::expected_if_open_paren, 2);
  expect_failure("int f(void) { if (1 return 7; return 11; }", IntReturnBodyProblem::expected_if_close_paren, 4);
  expect_failure("int f(void) { if () return 7; return 11; }", c23::IntExpressionProblem::expected_expression, 3);
  expect_failure("int f(void) { if (1.0) return 7; return 11; }", c23::IntExpressionProblem::unsupported_literal_type, 3);
  expect_failure("int f(void) { if (1) int x=0; return 1; }", IntReturnBodyProblem::unsupported_statement, 5);
  // N3096 §§6.8.1 and 6.8.4.2. Reject repeated converted values
  // at the second label and diagnose a missing colon at its successor.
  expect_failure("int f(void) { case 1: return 0; }", IntReturnBodyProblem::misplaced_case, 1);
  expect_failure("int f(void) { default: return 0; }", IntReturnBodyProblem::misplaced_default, 1);
  expect_failure("int f(void) { switch 0) {} return 0; }", IntReturnBodyProblem::expected_switch_open_paren, 2);
  expect_failure("int f(void) { switch (0 {} return 0; }", IntReturnBodyProblem::expected_switch_close_paren, 4);
  expect_failure("int f(void) { switch (0) { case 'A': ; case 65: ; } return 1; }",
                 IntReturnBodyProblem::duplicate_case, 10);
  expect_failure("int f(void) { switch (0U) { case -1: ; case 0xffffffffU: ; } return 1; }",
                 IntReturnBodyProblem::duplicate_case, 11);
  expect_failure("int f(void) { switch(0L) { case -1u: ; case 4294967295L: ; } return 0; }",
                 IntReturnBodyProblem::duplicate_case, 11);
  expect_failure("int f(void) { switch(0U) { case 0 - 1: ; case (1ULL << 32) - 1: ; } return 0; }",
                 IntReturnBodyProblem::duplicate_case, 12);
  expect_failure("int f(void) { switch(0) { case 1 ? 1, 2 : 13: ; } return 0; }",
                 IntReturnBodyProblem::unsupported_case_value, 10);
  expect_failure("int f(void) { switch(0) { case 1 ? 2 : 3 break; } return 0; }",
                 IntReturnBodyProblem::expected_case_colon, 12);
  expect_failure("int f(void) { switch(0) { case : ; } return 0; }",
                 IntReturnBodyProblem::unsupported_case_value, 7);
  expect_failure("int f(void) { switch (0) { default: ; default: ; } return 1; }",
                 IntReturnBodyProblem::duplicate_default, 9);
  expect_failure("int f(void) { switch (1) { case 2 break; } return 0; }", IntReturnBodyProblem::expected_case_colon, 8);
  expect_failure("int f(void) { switch (1) { default break; } return 0; }", IntReturnBodyProblem::expected_case_colon, 7);
  expect_failure("int f(void) { int n = 0; switch(n) { case n: ; } return n; }",
                 IntReturnBodyProblem::unsupported_case_value, 12);
  expect_failure("int f(void) { switch (0) { default: continue; } return 0; }",
                 IntReturnBodyProblem::misplaced_continue, 8);
  expect_failure("int f(void) { if (1) break; return 0; }", IntReturnBodyProblem::misplaced_break, 5);
  expect_failure("int f(void) { while (0) ; continue; return 0; }", IntReturnBodyProblem::misplaced_continue, 6);
  expect_failure("int f(void) { do ; return 0; }", IntReturnBodyProblem::expected_do_while, 3);
  expect_failure("int f(void) { do ; while (0) return 0; }", IntReturnBodyProblem::expected_semicolon, 7);
  expect_failure("int f(void) { while (1) { break } return 0; }", IntReturnBodyProblem::expected_semicolon, 7);
  expect_failure("int f(void) { do continue while (0); return 0; }", IntReturnBodyProblem::expected_semicolon, 3);
  expect_failure("int f(void) { do { int i = 1; } while (i); return 0; }",
                 c23::IntExpressionProblem::unresolved_identifier, 11);
  expect_failure("int f(void) { int i=0; i++,; return i; }", IntReturnBodyProblem::missing_comma_operand, 9);
  expect_failure("int f(void) { int i=0; i++,,i++; return i; }", IntReturnBodyProblem::missing_comma_operand, 9);
  expect_failure("int f(void) { int i=0; for (; i; i++,) {} return i; }",
                 IntReturnBodyProblem::missing_comma_operand, 14);
  expect_failure("int f(void) { int i=0; for (i=1,; i; i--) {} return i; }",
                 IntReturnBodyProblem::missing_comma_operand, 12);
  expect_failure("int f(void) { int i=0; i++, missing++; return i; }",
                 IntReturnBodyProblem::unsupported_for_step_target, 9);
  // The final permitted operand is present. Propagate its target error
  // past the preceding operations and point beyond the prefix operator.
  {
    std::string updates;
    for (unsigned i = 0; i < 127; ++i) updates += "n++, ";
    updates += "++absent";
    expect_failure("int f(void) { int n=0; " + updates + "; return n; }",
                   IntReturnBodyProblem::unsupported_for_step_target, 6 + 3 * 127 + 1);
    expect_failure("int f(void) { int n=0; for (; n; " + updates + ") {} return n; }",
                   IntReturnBodyProblem::unsupported_for_step_target, 11 + 3 * 127 + 1);
  }
  {
    std::string chain = "int f(void) { int n=0; n++";
    for (unsigned i = 1; i < 128; ++i) chain += ", n++";
    const auto input = pp::preprocess(chain + "; return n; }", "comma-limit.c");
    const auto body = analyze(input.region);
    check(body && input.diags.empty(), "accept all 128 discarded updates in one expression");
    expect_failure(chain + ", n++; return n; }", IntReturnBodyProblem::too_many_comma_operands, 6 + 3 * 128 - 1);
  }
  expect_failure("int f(void) { for ; return 0; }", IntReturnBodyProblem::expected_for_open_paren, 2);
  expect_failure("int f(void) { for (; 1) {} return 0; }", IntReturnBodyProblem::expected_for_header_semicolon, 5);
  expect_failure("int f(void) { int i=0; for (; i; i++ { } return i; }",
                 IntReturnBodyProblem::expected_for_close_paren, 13);
  expect_failure("int f(void) { for (; 0; ++1) {} return 0; }", IntReturnBodyProblem::expected_for_step_target, 7);
  expect_failure("int f(void) { for (; 0; absent++) {} return 0; }",
                 IntReturnBodyProblem::unsupported_for_step_target, 6);
  expect_failure("int f(void) { 0 && missing; return 0; }", c23::IntExpressionProblem::unresolved_identifier, 3);
  expect_failure("int f(void) { int n=0; n && missing; return n; }", c23::IntExpressionProblem::unresolved_identifier, 8);
  expect_failure("int f(void) { 1 || ; return 0; }", c23::IntExpressionProblem::expected_expression, 3);
  expect_failure("int f(void) { for (1 ? 2; 0;) {} return 0; }", c23::IntExpressionProblem::expected_conditional_colon, 6);
  expect_failure("int f(void) { int i=0; for (; i; --i 1) {} return i; }",
                 IntReturnBodyProblem::unexpected_for_step_tail, 13);
  expect_failure("int f(void) { for (int i=0; i; i++) {} return i; }",
                 c23::IntExpressionProblem::unresolved_identifier, 16);
  expect_failure("int f(void) { while 1) n=0; return 0; }", IntReturnBodyProblem::expected_while_open_paren, 2);
  expect_failure("int f(void) { while (1 return 0; }", IntReturnBodyProblem::expected_while_close_paren, 4);
  expect_failure("int f(void) { while (1) { n=0; } return 0; }", IntReturnBodyProblem::unsupported_while_assignment_target, 6);
  expect_failure("int f(void) { while (0) { while (0) n=0; } return 0; }",
                 IntReturnBodyProblem::unsupported_while_assignment_target, 10);
  expect_failure("int f(void) { int n=2; while(n) { n=1; n=; } return n; }",
                 IntReturnBodyProblem::missing_assignment_value, 17);
  expect_failure("int f(void) { int n=2; while(n) { n=1 } return n; }", IntReturnBodyProblem::expected_semicolon, 14);
  expect_failure("int f(void) { int n=2; while(n) { n=1; return n; }",
                 IntReturnBodyProblem::expected_close_brace, 19);
  expect_failure("int f(void) { while (1) n=0; return 0; }", IntReturnBodyProblem::unsupported_while_assignment_target, 5);
  expect_failure("int f(void) { int n=2; while(n) n+=step(); return n; }",
                 c23::DirectIntCallProblem::unresolved_function, 12);
  expect_failure("int f(void) { int n=2; while(n) n%=; return n; }", IntReturnBodyProblem::missing_assignment_value, 12);
  expect_failure("int f(void) { int n=2; while(n) n=; return n; }", IntReturnBodyProblem::missing_assignment_value, 12);
  expect_failure("int f(void) { int n=2; while(n) n=1 }", IntReturnBodyProblem::expected_semicolon, 13);
  expect_failure("int f(void) { if (1) return 7; if () return 11; return 3; }",
                 c23::IntExpressionProblem::expected_expression, 10);
  const auto invalid_constant = pp::preprocess("int f(void) { return 08; }", "bad-octal.c");
  const auto invalid = analyze(invalid_constant.region);
  check(!invalid_constant.diags.empty() && !invalid &&
        has_problem(invalid.error(), c23::IntExpressionProblem::invalid_integer_constant) &&
        invalid.error().token == body_begin(invalid_constant.region) + 2,
        "the malformed octal constant keeps its preprocessing diagnostics and body token");
  return unit::result("c23.int_return_body");
}
