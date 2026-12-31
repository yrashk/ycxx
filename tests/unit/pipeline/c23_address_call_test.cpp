import std;
import ycxx.ast;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.obj;
import ycxx.lex;
import ycxx.obj.elf;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

namespace obj = ycxx::obj;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace {

constexpr pl::TuId tu{0};

void source(pl::Session& session, std::string file, std::string text) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ycxx::ast::x86_64_linux;
  session.set_source(tu, std::move(file), std::move(text), "local-address.o", {}, config);
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& generated = session.get<pl::Tu>({tu});
  if (!generated.object || !generated.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*generated.object, 1), "local-address");
  if (!linked) return std::nullopt;
  return std::move(*linked);
}

std::optional<std::vector<std::uint8_t>> object_bytes(pl::Session& session) {
  const auto& generated = session.get<pl::Tu>({tu});
  if (!generated.object || !generated.errors.empty()) return std::nullopt;
  auto bytes = obj::elf::write_object(*generated.object);
  if (!bytes) return std::nullopt;
  return std::move(*bytes);
}

// #4465. N3096 §§6.2.4, 6.7.2.3 and 6.7.10. The local's nominal
// type is unchanged when a header edit changes the storage it needs.
void automatic_record_storage() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/c23-jobs/run.c";
  constexpr auto header = "/c23-jobs/job.h";
  const std::string root = "#include \"job.h\"\nint run(void) { struct Job first; struct Job second; return 17; }\n";
  const std::string small = "struct Job { int id[3]; };\n";
  const std::string large = "\nstruct Job { int id; struct Job *prev; struct Job *next; };\n";
  const std::string incomplete = "struct Job;\n";
  const std::string removed = "\n";
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 2 || locals[0].type != locals[1].type || !in.types.is<ast::TClass>(locals[0].type))
      return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& slot = locals[i];
      if (in.names.spelling(slot.name) != (i ? "second" : "first") || !in.ast.is<ast::LocalVar>(slot.decl) ||
          !(slot.flags & ast::local_flag::indeterminate)) return false;
      const auto decl = in.ast.get<ast::LocalVar>(slot.decl);
      if (decl.local != i || decl.init.id != ast::NodeId::none) return false;
      const auto pos = i ? root.rfind("Job") : root.find("Job");
      const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(pos)});
      if (!site || site->path != header || site->offset != text.find("Job")) return false;
    }
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = session.get<pl::FunctionIr>(key);
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    std::vector<ir::ValueId> slots;
    for (auto node : body.nodes_of(ir::BlockId{0})) {
      if (body.node(node).op != ir::Op::alloc) continue;
      const auto imms = body.imms_of(node);
      if (imms.size() < 3 || imms[0] != std::to_underlying(locals[0].type) ||
          imms[1] != std::to_underlying(ir::Storage::automatic) ||
          (imms[2] & 0xffu) != std::to_underlying(ir::Init::indeterminate)) return false;
      slots.push_back(body.results_of(node).back());
    }
    if (slots.size() != 2 || slots[0] == slots[1]) return false;
    for (auto addr : slots) {
      std::vector<ir::Op> uses;
      for (auto node : body.nodes_of(ir::BlockId{0}))
        if (std::ranges::contains(body.operands_of(node), addr)) uses.push_back(body.node(node).op);
      if (uses != std::vector{ir::Op::obj__begin, ir::Op::obj__end, ir::Op::dealloc}) return false;
    }
    const auto& lowered = session.get<pl::Lower>(key);
    if (!lowered.body) return false;
    const auto& native = lowered.body->f;
    unsigned allocations = 0;
    for (ast::u32 i = 0; i < native.nodes.size(); ++i) {
      if (native.nodes[i].op != l2::Op::alloca) continue;
      const auto imms = native.imms_of(ir::NodeId(i));
      if (imms.size() < 2 || imms[0] != (text == large ? 24u : 12u) || imms[1] != (text == large ? 8u : 4u))
        return false;
      ++allocations;
    }
    return allocations == 2;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& session) { session.set_source(tu, file, root, "run.o", {}, config); };
      pl::Session warm;
      open(warm);
      for (const auto* text : {&small, &large, &incomplete, &removed, &small}) {
        pl::Session cold;
        open(cold);
        for (auto* session : {&warm, &cold}) {
          session->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = session->get<pl::TuFront>(tu);
          const auto& native = session->get<pl::Tu>({tu});
          if (text == &incomplete || text == &removed) {
            check(front.has_errors() && front.messages.size() == 1 && !native.object &&
                  front.messages.front().offset == root.find(text == &removed ? "Job" : "first"),
                  "loss of the definition or tag diagnoses the first affected declaration and clears output");
          } else {
            check(!front.has_errors() && native.object && inspect(*session, *text),
                  "two unused records have independent lifetimes and track the current size, alignment and tag");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "automatic record edits and recovery agree cold and resident");
      }
    }
  }
}

// #4710. N3096 §§6.2.1, 6.2.4, 6.5.2.3, 6.7.8 and 6.7.10.
void automatic_record_aliases() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/record-alias/use.c";
  constexpr auto header = "/record-alias/node.h";
  const std::string include = "#include \"node.h\"\n";
  const auto root = include +
      "int alias(int i) { Cell tmp; tmp.n = i; return tmp.n; }\n"
      "int tagged(int i) { struct Node tmp; tmp.n = i; return tmp.n; }\n"
      "void nested(int i) { { Cell tmp; tmp.n = i; } }\n";
  const std::string small = "struct Node { int n; int pad; }; typedef struct Node Cell;\n";
  const std::string wide = "\nstruct Node { long pad; int n; }; typedef struct Node Cell;\n";
  const auto scoped = include + "int scoped(int i) { Cell tmp; tmp.n = i; "
      "for (Cell tmp; i > 0; --i) { tmp.n = i; } return tmp.n; }";
  const auto hidden = include + "int hidden(int Cell) { Cell tmp; return 0; }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 3) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto ordinal = layout == small ? 0u : 1u;
    const auto first = in.seqs.elements(unit.functions.front().body.locals);
    if (first.size() != 2) return false;
    const auto type = in.canonical(first[1].type);
    if (!in.types.is<ast::TClass>(type)) return false;
    for (unsigned i = 0; i < 3; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || in.canonical(slots[1].type) != type || !tree.is<ast::LocalVar>(slots[1].decl) ||
          !(slots[1].flags & ast::local_flag::indeterminate)) return false;
      const auto decl = tree.get<ast::LocalVar>(slots[1].decl);
      if (decl.local != 1 || decl.init.id != ast::NodeId::none) return false;
      const auto use = i == 0 ? root.find("Cell") : i == 1 ? root.find("Node") : root.rfind("Cell");
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      if (!site || site->path != header || site->offset != layout.find(i == 1 ? "Node {" : "Cell;")) return false;
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (i == 2) {
        if (stmts.size() != 1 || !tree.is<ast::Compound>(stmts.front().id)) return false;
        stmts = tree.children(tree.get<ast::Compound>(stmts.front().id).stmts);
      }
      if (stmts.size() != (i == 2 ? 2u : 3u) || !tree.is<ast::ExprStmt>(stmts[1].id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmts[1].id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
      const auto field = [&](ast::NodeId id) {
        if (!tree.is<ast::Member>(id)) return false;
        const auto member = tree.get<ast::Member>(id);
        return !member.arrow && member.field == ordinal && member.info.type == integer &&
            tree.is<ast::LocalRef>(member.object.id) && tree.get<ast::LocalRef>(member.object.id).local == 1;
      };
      if (store.op != ast::AssignOp::assign || !field(store.lhs.id)) return false;
      if (i != 2) {
        if (!tree.is<ast::Return>(stmts.back().id)) return false;
        const auto result = tree.get<ast::Return>(stmts.back().id).value;
        if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(result.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !field(read.operand.id)) return false;
      }

      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      std::optional<ir::ValueId> record, address;
      std::vector<ir::Op> events;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(node).op;
        const auto args = graph.operands_of(node);
        const auto imms = graph.imms_of(node);
        if (op == ir::Op::alloc && !imms.empty() && imms.front() == std::to_underlying(type)) {
          if (record || imms.size() < 3 || imms[1] != std::to_underlying(ir::Storage::automatic) ||
              (imms[2] & 0xffu) != std::to_underlying(ir::Init::indeterminate)) return false;
          record = graph.results_of(node).back();
        }
        if (record && std::ranges::contains(args, *record)) {
          if (op == ir::Op::ptr_member) {
            if (imms.size() != 3 || imms.back() != ir::encode({ir::Step::field, ordinal})) return false;
            address = graph.results_of(node).front();
          } else events.push_back(op);
        }
        if (address && (op == ir::Op::load || op == ir::Op::store) && args[1] == *address) events.push_back(op);
      }
      std::vector expected{ir::Op::obj__begin, ir::Op::store};
      if (i != 2) expected.push_back(ir::Op::load);
      expected.insert(expected.end(), {ir::Op::obj__end, ir::Op::dealloc});
      if (events != expected) return false;
      const auto& lowered = s.get<pl::Lower>(key);
      if (!lowered.body) return false;
      const auto& native = lowered.body->f;
      unsigned records = 0;
      for (ast::u32 j = 0; j < native.nodes.size(); ++j) {
        if (native.nodes[j].op != l2::Op::alloca) continue;
        const auto imms = native.imms_of(ir::NodeId(j));
        if (imms.size() < 2 || imms[0] == 4) continue;  // int parameter
        if (imms[0] != (layout == small ? 8u : 16u) || imms[1] != (layout == small ? 4u : 8u)) return false;
        ++records;
      }
      if (records != 1) return false;
    }
    return true;
  };
  const auto restored_scope = [](pl::Session& s) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 3 || in.canonical(slots[1].type) != in.canonical(slots[2].type) ||
        !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 4 || !tree.is<ast::For>(stmts[2].id) || !tree.is<ast::Return>(stmts[3].id)) return false;
    const auto loop = tree.get<ast::For>(stmts[2].id);
    if (!tree.is<ast::DeclStmt>(loop.init.id) || !tree.is<ast::Compound>(loop.body.id)) return false;
    const auto body = tree.children(tree.get<ast::Compound>(loop.body.id).stmts);
    if (body.size() != 1 || !tree.is<ast::ExprStmt>(body.front().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(body.front().id).expr;
    const auto result = tree.get<ast::Return>(stmts[3].id).value;
    if (!tree.is<ast::ImplicitConversion>(expr.id) || !tree.is<ast::ImplicitConversion>(result.id)) return false;
    const auto store = tree.get<ast::ImplicitConversion>(expr.id).operand;
    if (!tree.is<ast::ScalarAssign>(store.id)) return false;
    const auto references = [&](ast::NodeId id, unsigned slot) {
      if (!tree.is<ast::Member>(id)) return false;
      const auto base = tree.get<ast::Member>(id).object;
      return tree.is<ast::LocalRef>(base.id) && tree.get<ast::LocalRef>(base.id).local == slot;
    };
    return references(tree.get<ast::ScalarAssign>(store.id).lhs.id, 2) &&
        references(tree.get<ast::ImplicitConversion>(result.id).operand.id, 1);
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty())
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.find(error), text);
          else if (text == root)
            check(object(*s) && inspect(*s, layout), layout);
          else
            check(object(*s) && restored_scope(*s), text);
        }
        check(object(warm) == object(fresh), "record layout and scope edits agree cold and resident");
      };
      verify(root, small);
      const auto before = object(warm);
      verify(root, wide);
      check(before && before != object(warm), "both spellings follow the new alignment and field offset");
      verify(root, "struct Node { int other; }; typedef struct Node Cell;\n", "n =");
      verify(root, "typedef struct Node Cell;\n", "tmp;");
      verify(hidden, small, "tmp;");
      verify(scoped, small);
      verify(root, small);
      check(before && before == object(warm), "repair restores the original nominal record and layout");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), wide);
      cpp.set_source(tu, "/record-alias/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ accepts tag and typedef spellings in ordinary and nested blocks");
    }
  }
}

// #4717. N3096 §§6.2.4, 6.7.8, 6.7.10 and 6.8.6.4.
void scalar_result_record_locals() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/scalar-record/use.c";
  constexpr auto header = "/scalar-record/node.h";
  const std::string include = "#include \"node.h\"\n";
  const std::string declarations = "typedef struct Node Cell; void observe(struct Node *);\n";
  const auto first = "struct Node { int n; int rest[2]; }; " + declarations;
  const auto moved = "struct Node { long prefix[2]; int n; }; " + declarations;
  const auto root = include +
      "void *relay(void *token, int i) { Cell tmp; tmp.n = i; observe(&tmp); return token; }\n"
      "unsigned int read_back(int i) { Cell tmp; tmp.n = i; "
      "{ struct Node tmp; tmp.n = 41; observe(&tmp); } return tmp.n; }\n";
  const auto unstable = include + "void *f(void *p) { volatile Cell tmp; return p; }";
  const auto invalid = include + "void *f(int i) { Cell tmp; tmp.n = i; return tmp; }";
  const auto bypass = include + "unsigned int f(int i) { switch (i) { case 1: struct Node *p = nullptr; "
      "case 2: return p == 0; } return 0; }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto observer = std::ranges::find(unit.entities, std::string_view("observe"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 2 || observer == unit.entities.end()) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto ordinal = layout == moved ? 1u : 0u;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 3 || !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto record = in.canonical(slots.back().type);
      if (!in.types.is<ast::TClass>(record)) return false;
      for (unsigned j = 2 - i; j < 3; ++j) {
        if (in.canonical(slots[j].type) != record || !(slots[j].flags & ast::local_flag::indeterminate) ||
            !tree.is<ast::LocalVar>(slots[j].decl) || tree.get<ast::LocalVar>(slots[j].decl).init.id != ast::NodeId::none)
          return false;
      }
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 4 || !tree.is<ast::Return>(stmts.back().id)) return false;
      auto stmt = stmts[2];
      if (i) {
        if (!tree.is<ast::Compound>(stmt.id)) return false;
        const auto block = tree.children(tree.get<ast::Compound>(stmt.id).stmts);
        if (block.size() != 3) return false;
        stmt = block.back();
      }
      if (!tree.is<ast::ExprStmt>(stmt.id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmt.id).expr;
      if (!tree.is<ast::Call>(expr.id)) return false;
      const auto call = tree.get<ast::Call>(expr.id);
      const auto args = tree.children(call.args);
      if (call.function != observer->id || args.size() != 1 || !tree.is<ast::Unary>(args.front().id)) return false;
      const auto addr = tree.get<ast::Unary>(args.front().id);
      if (addr.op != ast::UnaryOp::address_of || in.canonical(addr.info.type) != ast::pointer_to(in, record) ||
          !tree.is<ast::LocalRef>(addr.operand.id) || tree.get<ast::LocalRef>(addr.operand.id).local != 2) return false;
      auto id = tree.get<ast::Return>(stmts.back().id).value.id;
      if (!tree.is<ast::ImplicitConversion>(id)) return false;
      if (i) {
        const auto cast = tree.get<ast::ImplicitConversion>(id);
        if (cast.conversion != ast::ConversionKind::integral || cast.info.type != word) return false;
        id = cast.operand.id;
      }
      if (!tree.is<ast::ImplicitConversion>(id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue) return false;
      id = read.operand.id;
      if (i) {
        if (!tree.is<ast::Member>(id) || tree.get<ast::Member>(id).field != ordinal) return false;
        id = tree.get<ast::Member>(id).object.id;
      }
      if (!tree.is<ast::LocalRef>(id) || tree.get<ast::LocalRef>(id).local != i) return false;
      const auto use = i ? root.rfind("Cell") : root.find("Cell");
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      if (!site || site->path != header || site->offset != layout.find("Cell;")) return false;

      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      std::vector<ir::ValueId> records;
      std::vector<ir::Op> lifetime;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(node).op;
        const auto inputs = graph.operands_of(node);
        const auto imms = graph.imms_of(node);
        if (op == ir::Op::alloc && !imms.empty() && imms.front() == std::to_underlying(record)) {
          if (imms.size() < 3 || (imms[2] & 0xffu) != std::to_underlying(ir::Init::indeterminate)) return false;
          records.push_back(graph.results_of(node).back());
        }
        if (op == ir::Op::call && (imms.empty() || imms.front() != std::to_underlying(observer->id) ||
            inputs.size() != 2 || records.size() != i + 1 || inputs.back() != records.back())) return false;
        if (records.size() == i + 1 && std::ranges::contains(inputs, records.back())) lifetime.push_back(op);
      }
      if (records.size() != i + 1 || (i && records.front() == records.back()) ||
          lifetime != std::vector{ir::Op::obj__begin, ir::Op::ptr_member, ir::Op::call,
                                  ir::Op::obj__end, ir::Op::dealloc}) return false;
      const auto ret = graph.terminator(ir::BlockId{0});
      const auto values = graph.operands_of(ret);
      if (graph.node(ret).op != ir::Op::ret || values.size() != 2 ||
          graph.value(values.back()).type != ir::Ty::of(i ? word : pointer)) return false;
      const auto& lowered = s.get<pl::Lower>(key);
      if (!lowered.body) return false;
      const auto& native = lowered.body->f;
      unsigned allocated = 0;
      for (ast::u32 n = 0; n < native.nodes.size(); ++n) {
        if (native.nodes[n].op != l2::Op::alloca) continue;
        const auto imms = native.imms_of(ir::NodeId(n));
        if (imms.size() < 2 || imms.front() <= 8) continue;
        if (imms[0] != (layout == moved ? 24u : 12u) || imms[1] != (layout == moved ? 8u : 4u)) return false;
        ++allocated;
      }
      if (allocated != i + 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (error.empty()) check(object(*s) && inspect(*s, layout), text);
          else check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                     front.messages.front().offset == text.rfind(error), text);
        }
        check(object(warm) == object(cold), "scalar-result record storage agrees cold and resident");
      };
      verify(root, first);
      const auto before = object(warm);
      verify(root, moved);
      check(before && before != object(warm), "the inner and outer slots track the changed alignment and offset");
      verify(root, declarations, "tmp; tmp.n = i; observe");
      verify(root, "struct Node { int missing; }; " + declarations, "n = i; observe");
      verify(unstable, first, "volatile");
      verify(invalid, first, "tmp;");
      verify(bypass, first, "struct Node");
      verify(root, first);
      check(before && before == object(warm), "repair restores the original local storage and return ABI");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
      cpp.set_source(tu, "/scalar-record/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ preserves both result types across the local observer call");
    }
  }
}

// #4480. N3096 §§6.2.4, 6.3.2.1, 6.5.2.2 and 6.5.3.2.
// Addressing an indeterminate local must not read any part of it.
void automatic_record_addresses() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  const std::string root = "#include \"pair.h\"\nint run(void) { struct Job first; struct Job second; "
                           "return compare(&first, &second, &(first)); }\n";
  const std::string small = "struct Job { int id; };\n";
  const std::string large = "struct Job { long id; char padding[40]; };\n";
  const std::string good = "int compare(struct Job *, struct Job *, const struct Job *);\n";
  const std::string wrong = small + "struct Peer { int id; }; "
                            "int compare(struct Job *, struct Peer *, const struct Job *);\n";
  const auto inspect = [](pl::Session& session) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 2 || locals[0].type != locals[1].type || !in.types.is<ast::TClass>(locals[0].type) ||
        !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto record = locals[0].type;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
    const auto value = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::Call>(value.id)) return false;
    const auto args = tree.children(tree.get<ast::Call>(value.id).args);
    if (args.size() != 3) return false;
    for (unsigned i = 0; i != 3; ++i) {
      auto id = args[i].id;
      if (i == 2) {
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto cv = tree.get<ast::ImplicitConversion>(id);
        if (cv.conversion != ast::ConversionKind::qualification ||
            cv.info.type != ast::pointer_to(in, ast::with_cv(record, ast::Cv::const_))) return false;
        id = cv.operand.id;
      }
      if (!tree.is<ast::Unary>(id)) return false;
      const auto address = tree.get<ast::Unary>(id);
      if (address.op != ast::UnaryOp::address_of || address.info.type != ast::pointer_to(in, record) ||
          address.info.category != ast::ValueCategory::prvalue) return false;
      id = address.operand.id;
      if (i == 2) {
        if (!tree.is<ast::Paren>(id)) return false;
        id = tree.get<ast::Paren>(id).operand.id;
      }
      if (!tree.is<ast::LocalRef>(id)) return false;
      const auto ref = tree.get<ast::LocalRef>(id);
      if (ref.local != i % 2 || ref.info.type != record || ref.info.category != ast::ValueCategory::lvalue ||
          !(locals[ref.local].flags & ast::local_flag::indeterminate)) return false;
    }
    const auto& ir_fn = session.get<pl::FunctionIr>({tu, fn.entity});
    return ir_fn.body && ir::verify(*ir_fn.body) &&
           std::ranges::count(ir_fn.body->nodes, ir::Op::call, &ir::Node::op) == 1 &&
           std::ranges::count(ir_fn.body->nodes, ir::Op::load, &ir::Node::op) == 0;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& s) { s.set_source(tu, "/jobs/run.c", root, "run.o", {}, config); };
      pl::Session warm;
      open(warm);
      for (const auto& text : {small + good, large + good, wrong, small + good}) {
        pl::Session cold;
        open(cold);
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id("/jobs/pair.h"), text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& generated = s->get<pl::Tu>({tu});
          if (text == wrong) {
            check(front.has_errors() && front.messages.size() == 1 && !generated.object &&
                  front.messages.front().offset == root.find("&second"),
                  "an equally sized different tag invalidates the second address argument");
          } else {
            check(!front.has_errors() && generated.object && inspect(*s),
                  "a direct call passes distinct and repeated qualified addresses without loading either record");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "header changes and recovery agree with cold record-address lowering");
      }
    }
  }
}

// #4566. N3096 §§6.5.2.2, 6.5.2.3 and 6.5.3.2. The three addresses
// designate different pointer objects. Two have indeterminate contents.
void record_link_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/links/node.h";
  const std::string root = "#include \"node.h\"\n"
      "int bind(Node **, Node **, Node **);\n"
      "int run(struct Node *node) { struct Node *local; struct Node obj;\n"
      "  return bind(&node->left, &local, &obj.left); }\n";
  const std::string initial = "typedef struct Node { int key; struct Node *left; } Node;\n";
  const std::string moved = "typedef struct Node { struct Node *left; int key; } Node;\n";
  const std::string wrong = "struct Peer; typedef struct Node { struct Peer *left; int key; } Node;\n";
  const auto inspect = [&](pl::Session& s, unsigned ordinal) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 3 || !tree.is<ast::Compound>(fn.body.tree) ||
        !(locals[1].flags & ast::local_flag::indeterminate) || !(locals[2].flags & ast::local_flag::indeterminate))
      return false;
    const auto pointer = ast::pointer_to(in, locals[2].type);
    const auto slot = ast::pointer_to(in, pointer);
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::Call>(result.id)) return false;
    const auto args = tree.children(tree.get<ast::Call>(result.id).args);
    if (args.size() != 3) return false;
    constexpr std::array sites{"&node", "&local", "&obj"};
    for (unsigned i = 0; i != 3; ++i) {
      const auto at = fn.body_offset + stmts.back().at + result.at + args[i].at;
      if (s.byte_offset(tu, {fn.item, at}) != root.find(sites[i]) || !tree.is<ast::Unary>(args[i].id)) return false;
      const auto address = tree.get<ast::Unary>(args[i].id);
      if (address.op != ast::UnaryOp::address_of || in.canonical(address.info.type) != slot ||
          address.info.category != ast::ValueCategory::prvalue) return false;
      auto id = address.operand.id;
      if (i != 1) {
        if (!tree.is<ast::Member>(id)) return false;
        const auto field = tree.get<ast::Member>(id);
        if (field.arrow != (i == 0) || field.field != ordinal || in.canonical(field.info.type) != pointer ||
            field.info.category != ast::ValueCategory::lvalue) return false;
        id = field.object.id;
        if (i == 0) {
          if (!tree.is<ast::ImplicitConversion>(id)) return false;
          const auto read = tree.get<ast::ImplicitConversion>(id);
          if (read.conversion != ast::ConversionKind::lvalue_to_rvalue) return false;
          id = read.operand.id;
        }
      }
      if (!tree.is<ast::LocalRef>(id) || tree.get<ast::LocalRef>(id).local != i) return false;
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    // Only the incoming receiver is read. Pass the two computed field
    // addresses and the allocation of local directly to the call.
    if (std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) != 1 ||
        std::ranges::count(graph.nodes, ir::Op::ptr_member, &ir::Node::op) != 2) return false;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op != ir::Op::call) continue;
      const auto inputs = graph.operands_of(n);
      if (inputs.size() != 4 || inputs[1] == inputs[3]) return false;
      for (unsigned i = 1; i != 4; ++i) {
        const auto value = graph.value(inputs[i]);
        if (value.param || value.type != ir::Ty::of(slot) ||
            graph.node(ir::NodeId(value.def)).op != (i == 2 ? ir::Op::alloc : ir::Op::ptr_member)) return false;
      }
      return true;
    }
    return false;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, "/links/run.c", root, "run.o", {}, config);
      for (auto text : {&initial, &moved, &wrong, &initial}) {
        pl::Session cold;
        cold.set_source(tu, "/links/run.c", root, "run.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &wrong)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("&node"), "wrong link tag diagnosed at address operator");
          else
            check(!front.has_errors() && native.object && inspect(*s, text == &moved ? 0 : 1),
                  "the call passes three link addresses without reading their contents");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "link field relocation, retarget and repair agree with cold compilation");
      }
    }
  }
  pl::Session s;
  for (const auto text : {"int take(Node **); int f(const Node *p) { return take(&p->left); }",
                          "int take(const Node **); int f(Node *p) { return take(&p->left); }"}) {
    const auto code = initial + text;
    source(s, "link.c", code);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == code.find('&'), code);
  }
  source(s, "link.c", initial + "int see(Node *const *); int f(const Node *p) { return see(&p->left); }");
  check(!s.get<pl::TuFront>(tu).has_errors() && s.get<pl::Tu>({tu}).object,
        "a const receiver contributes const to the pointer slot itself");
}

// #4572. N3096 §§6.3.2.1, 6.3.2.3 and 6.5.2.2–3. A const
// receiver makes the link itself const, not the object it points to.
void record_link_value_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/forward/node.h";
  const std::string root = "#include \"node.h\"\n"
      "int take(Node *);\n"
      "int arrow(const struct Node *node) { return take(node->left); }\n"
      "int dot(void) { struct Node obj; obj.left = &obj; return take(obj.left); }\n";
  const std::string initial = "typedef struct Node { int key; struct Node *left; } Node;\n";
  const std::string moved = "typedef struct Node { struct Node *left; int key; } Node;\n";
  const std::string other = "struct Peer; typedef struct Node { struct Peer *left; int key; } Node;\n";
  const std::string frozen = "typedef struct Node { const struct Node *left; int key; } Node;\n";
  const auto inspect = [&](pl::Session& s, unsigned ordinal) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto take = std::ranges::find(unit.entities, std::string_view("take"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 2 || take == unit.entities.end()) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto obj = in.seqs.elements(unit.functions.back().body.locals);
    if (obj.size() != 1 || !in.types.is<ast::TClass>(obj.front().type)) return false;
    const auto pointer = ast::pointer_to(in, obj.front().type);
    for (unsigned i = 0; i < 2; ++i) {
      const bool arrow = i == 0;
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
      const auto result = tree.get<ast::Return>(stmts.back().id).value;
      if (!tree.is<ast::Call>(result.id)) return false;
      const auto call = tree.get<ast::Call>(result.id);
      const auto args = tree.children(call.args);
      if (call.function != take->id || args.size() != 1 || !tree.is<ast::ImplicitConversion>(args[0].id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(args[0].id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != pointer ||
          !tree.is<ast::Member>(read.operand.id)) return false;
      const auto member = tree.get<ast::Member>(read.operand.id);
      const auto at = fn.body_offset + stmts.back().at + result.at + args[0].at;
      if (member.arrow != arrow || member.field != ordinal || member.info.category != ast::ValueCategory::lvalue ||
          in.canonical(member.info.type) != ast::with_cv(pointer, arrow ? ast::Cv::const_ : ast::Cv::none) ||
          s.byte_offset(tu, {fn.item, at}) != (arrow ? root.find("node->left") : root.rfind("obj.left"))) return false;
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      unsigned reads = 0;
      bool forwarded = false;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::load) continue;
        const auto address = graph.value(graph.operands_of(n)[1]);
        if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::ptr_member) continue;
        ++reads;
        const auto value = graph.results_of(n).back();
        if (graph.value(value).type != ir::Ty::of(pointer)) return false;
        for (auto use : graph.nodes_of(ir::BlockId{0})) {
          if (graph.node(use).op != ir::Op::call) continue;
          const auto inputs = graph.operands_of(use);
          forwarded = inputs.size() == 2 && inputs[1] == value;
        }
      }
      if (reads != 1 || !forwarded) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, "/forward/use.c", root, "use.o", {}, config);
      for (auto text : {&initial, &moved, &other, &frozen, &moved, &initial}) {
        pl::Session cold;
        cold.set_source(tu, "/forward/use.c", root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &other || text == &frozen)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("node->left"),
                  "tag mismatch and pointee const loss fail at the start of the link argument");
          else
            check(!front.has_errors() && native.object && inspect(*s, text == &moved ? 0 : 1),
                  "dot and arrow each supply one pointer load to a direct call");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "link argument relocation, rejection and repair agree with cold compilation");
      }
    }
  }
  pl::Session s;
  source(s, "walk.c", initial + "int walk(Node *node, int n) { if (!node) return n; "
                                 "int prefix = walk(node->left, n); return prefix; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "a recursive initializer can pass a link and a scalar argument");
  source(s, "walk.c", frozen + "int see(const Node *); int f(Node *node) { return see(node->left); }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "a pointer to const is accepted when the formal preserves it");
  source(s, "walk.c", "struct N { struct N *volatile left; }; int see(struct N *); "
                      "int f(struct N *node) { return see(node->left); }");
  check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object,
        "volatile link reads remain outside ordinary forwarding");
}

// #4483. N3096 §§6.3.2.1, 6.5.2.3, 6.5.3.2 and 6.5.16.1.
// A dot target designates the slot itself, without an aggregate read.
void automatic_record_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  const std::string root = "#include \"job.h\"\nint run(void) { struct Job root; "
                           "root.prev = &root; root.id = 3; return observe(&root); }\n";
  const std::string original = "struct Job { int id; struct Job *prev; };\n";
  const std::string moved = "struct Job { struct Job *prev; int id; };\n";
  const std::string renamed = "struct Job { int id; struct Job *next; };\n";
  const std::string wrong = "struct Other; struct Job { int id; struct Other *prev; };\n";
  const std::string locked = "struct Job { const int id; struct Job *prev; };\n";
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 1 || !in.types.is<ast::TClass>(locals.front().type) ||
        !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto record = locals.front().type;
    const auto slot = [&](ast::NodeId id) {
      if (!tree.is<ast::LocalRef>(id)) return false;
      const auto local = tree.get<ast::LocalRef>(id);
      return local.local == 0 && local.info.type == record && local.info.category == ast::ValueCategory::lvalue;
    };
    const auto& front = session.get<pl::TuFront>(tu);
    unsigned count = 0;
    for (auto stmt : tree.children(tree.get<ast::Compound>(fn.body.tree).stmts)) {
      if (!tree.is<ast::ExprStmt>(stmt.id)) continue;
      const auto expr = tree.get<ast::ExprStmt>(stmt.id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto assign = tree.get<ast::ScalarAssign>(discard.operand.id);
      if (assign.op != ast::AssignOp::assign || !tree.is<ast::Member>(assign.lhs.id)) return false;
      const auto field = tree.get<ast::Member>(assign.lhs.id);
      const auto type = count ? ast::builtin(in, ast::Builtin::int_) : ast::pointer_to(in, record);
      const auto name = count ? "id" : "prev";
      if (field.arrow || !slot(field.object.id) || field.field != (text == moved ? count : 1u - count) ||
          field.info.type != type || field.info.category != ast::ValueCategory::lvalue ||
          assign.info.type != type || assign.info.category != ast::ValueCategory::prvalue ||
          assign.computation != type || !std::ranges::any_of(front.declared, [&](const auto& decl) {
            return decl.first == field.member && session.byte_offset(tu, decl.second) == text.find(name);
          })) return false;
      if (!count) {
        if (!tree.is<ast::Unary>(assign.rhs.id)) return false;
        const auto address = tree.get<ast::Unary>(assign.rhs.id);
        if (address.op != ast::UnaryOp::address_of || address.info.type != type || !slot(address.operand.id))
          return false;
      }
      ++count;
    }
    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    return count == 2 && lowered.body && ir::verify(*lowered.body) &&
           std::ranges::count(lowered.body->nodes, ir::Op::store, &ir::Node::op) == 2 &&
           std::ranges::count(lowered.body->nodes, ir::Op::load, &ir::Node::op) == 0;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& s) { s.set_source(tu, "/jobs/run.c", root, "run.o", {}, config); };
      pl::Session warm;
      open(warm);
      for (const auto* text : {&original, &moved, &renamed, &wrong, &locked, &original}) {
        pl::Session cold;
        open(cold);
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id("/jobs/job.h"), *text + "int observe(struct Job *);\n");
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &original || text == &moved) {
            check(!front.has_errors() && native.object && inspect(*s, *text),
                  "dot stores use the current member ordinals and address the original automatic object");
          } else {
            const auto marker = text == &renamed ? "prev" : text == &wrong ? "&root" : "id =";
            check(front.has_errors() && front.messages.size() == 1 &&
                  front.messages.front().offset == root.find(marker) && !native.object,
                  "an invalidated field or link diagnoses the affected token and clears output");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "dot stores agree with cold output across edits and restoration");
      }
    }
  }
  pl::Session session;
  const auto prefix = original + "int f(void) { struct Job item; ";
  // #4497. Read only after assigning the link, then observe the copied address.
  source(session, "job.c", prefix + "struct Job copy; item.prev = &item; copy.prev = item.prev; "
                                    "return copy.prev == &item; }");
  check(object_bytes(session).has_value(), "a dot-selected link can supply another record's pointer field");

  // #4670. Exact self-assignment is permitted. Initialize both fields
  // before reading the record and check that the link still points to it.
  source(session, "job.c", prefix + "item.id = 7; item.prev = &item; item = item; "
                                    "return item.id == 7 && item.prev == &item; }");
  check(object_bytes(session).has_value(), "a named structure can be assigned to itself");

  // Deferred expressions. Never execute a read of an indeterminate link.
  for (auto statement : {"item.prev = &item + 1;", "item.prev->id = 1;"}) {
    const auto text = prefix + statement + " return 0; }";
    source(session, "job.c", text);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset >= prefix.size() &&
          front.messages.front().offset < prefix.size() + std::string_view(statement).size() &&
          !session.get<pl::Tu>({tu}).object, text);
  }
}

// #4561. N3096 §§6.2.4, 6.3.2.1, 6.5.16.1 and 6.7.10.
void automatic_record_initializers() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/meter/layout.h";
  const std::string root = "#include \"layout.h\"\n"
      "int idle(int);\n"
      "int run(void) { struct Meter a = {idle, 7}; struct Meter b = {}; return a.runs; }\n";
  const std::string initial = "typedef int (*Hook)(int); struct Meter { Hook next; int runs; unsigned int sum; };\n";
  const std::string larger = "typedef int (*Hook)(int); struct Meter { Hook next; int runs; unsigned int sum; int more; };\n";
  const std::string wrong = "typedef int (*Hook)(int, int); struct Meter { Hook next; int runs; unsigned int sum; };\n";
  const auto inspect = [](pl::Session& s, unsigned count) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto idle = std::ranges::find(unit.entities, std::string_view("idle"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 1 || idle == unit.entities.end()) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 2 || locals[0].type != locals[1].type || !in.types.is<ast::TClass>(locals[0].type))
      return false;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    for (unsigned i = 0; i != 2; ++i) {
      if ((locals[i].flags & ast::local_flag::indeterminate) || !tree.is<ast::LocalVar>(locals[i].decl)) return false;
      const auto init = tree.get<ast::LocalVar>(locals[i].decl).init;
      if (!tree.is<ast::InitList>(init.id)) return false;
      const auto list = tree.get<ast::InitList>(init.id);
      const auto elems = tree.children(list.elems);
      if (list.info.type != locals[i].type || elems.size() != count) return false;
      for (unsigned j = 0; j < count; ++j) {
        const auto child = elems[j];
        if (i == 0 && j == 0) {
          if (child.at != 1 || !tree.is<ast::ImplicitConversion>(child.id)) return false;
          const auto decay = tree.get<ast::ImplicitConversion>(child.id);
          const auto pointer = in.canonical(decay.info.type);
          if (decay.conversion != ast::ConversionKind::function_to_pointer || !ast::is_pointer(in, pointer) ||
              !tree.is<ast::DeclRef>(decay.operand.id)) return false;
          const auto ref = tree.get<ast::DeclRef>(decay.operand.id);
          if (ref.entity != idle->id || in.canonical(ref.info.type) != ast::pointee_of(in, pointer)) return false;
        } else if (i == 0 && j == 1) {
          if (child.at != 3 || !tree.is<ast::Literal>(child.id) || tree.get<ast::Literal>(child.id).info.type != integer)
            return false;
        } else {
          if (!tree.is<ast::ValueInit>(child.id)) return false;
          const auto type = in.canonical(tree.get<ast::ValueInit>(child.id).info.type);
          if (j == 0) {
            if (!ast::is_pointer(in, type) || !in.types.is<ast::TFunction>(ast::pointee_of(in, type))) return false;
          } else if (type != (j == 2 ? word : integer)) return false;
        }
      }
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    if (std::ranges::count(graph.nodes, ir::Op::func_addr, &ir::Node::op) != 1 ||
        std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 0) return false;
    // Field initializers also begin subobject lifetimes. Track the two
    // records by their allocation results, excluding field addresses.
    std::vector<ir::ValueId> roots;
    const auto nodes = graph.nodes_of(ir::BlockId{0});
    for (auto n : nodes) {
      if (graph.node(n).op != ir::Op::alloc) continue;
      const auto imms = graph.imms_of(n);
      if (!imms.empty() && imms.front() == std::to_underlying(locals[0].type))
        roots.push_back(graph.results_of(n).back());
    }
    if (roots.size() != 2 || roots[0] == roots[1]) return false;
    for (auto root_address : roots) {
      std::vector<ir::Op> lifetime;
      for (auto n : nodes) {
        const auto op = graph.node(n).op;
        if (op != ir::Op::obj__begin && op != ir::Op::obj__end && op != ir::Op::dealloc) continue;
        if (graph.operands_of(n)[1] == root_address) lifetime.push_back(op);
      }
      if (lifetime != std::vector{ir::Op::obj__begin, ir::Op::obj__end, ir::Op::dealloc}) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, "/meter/use.c", root, "use.o", {}, config);
      for (auto text : {&initial, &larger, &wrong, &larger, &initial}) {
        pl::Session cold;
        cold.set_source(tu, "/meter/use.c", root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &wrong)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.rfind("idle"), "callback mismatch at its initializer use");
          else
            check(!front.has_errors() && native.object && inspect(*s, text == &larger ? 4 : 3),
                  "automatic lists retain callback decay, typed omitted fields and distinct object lifetimes");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "automatic record layout and callback edits agree cold and resident through repair");
      }
    }
  }
  pl::Session s;
  for (auto null : {"0", "nullptr"}) {
    const auto text = initial + std::format("int f(void) {{ struct Meter a = {{{}, 7, 8U}}; return a.runs; }}", null);
    source(s, "meter.c", text);
    check(!s.get<pl::TuFront>(tu).has_errors() && s.get<pl::Tu>({tu}).object, text);
  }
  const auto excess = initial + "int f(void) { struct Meter a = {0, 7, 8U, 99}; return a.runs; }";
  source(s, "meter.c", excess);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == excess.find("99"), "reject the first excess initializer at its expression");
}

// #4589. N3096 §§6.2.1, 6.7.2.2 and 6.7.10. The inactive member
// changes the enclosing layout but must never acquire an initializer.
void nested_record_initializers() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/payload-init/build.c";
  constexpr auto header = "/payload-init/layout.h";
  const std::string root = "#include \"layout.h\"\n"
      "int build(void) { struct Expr x = {literal, {-2}, {7}}; struct Expr y = {literal, {5}};\n"
      "  struct Expr z = {literal, {}}; return 0; }\n";
  const std::string tail = "struct Meta { int a; int b; };\n"
      "struct Expr { enum Op op; union Value value; struct Meta meta; };\n";
  const auto first = "enum Op { literal = 1 }; union Value { int number; int other; };\n" + tail;
  auto padded = tail;
  padded.replace(padded.find("int b;"), 6, "unsigned long b;");
  const auto wide = "enum Op { literal = -3 }; union Value { int number; unsigned long other; };\n" + padded;
  const auto missing = "enum Op { retired = 1 }; union Value { int number; int other; };\n" + tail;
  const auto inspect = [](pl::Session& s, const auto& target, bool larger) {
    const auto& front = s.get<pl::TuFront>(tu);
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1 || front.declared.empty()) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 3) return false;
    ast::QualType payload{}, meta{};
    for (unsigned i = 0; i < 3; ++i) {
      if (!tree.is<ast::LocalVar>(locals[i].decl) || (locals[i].flags & ast::local_flag::indeterminate)) return false;
      const auto init = tree.get<ast::LocalVar>(locals[i].decl).init;
      if (!tree.is<ast::InitList>(init.id)) return false;
      const auto outer = tree.get<ast::InitList>(init.id);
      const auto fields = tree.children(outer.elems);
      if (outer.info.type != locals[i].type || fields.size() != 3 || fields[0].at != 1 ||
          fields[1].at != 3 || !tree.is<ast::ImplicitConversion>(fields[0].id)) return false;
      const auto tag = tree.get<ast::ImplicitConversion>(fields[0].id);
      if (tag.conversion != ast::ConversionKind::integral || !in.types.is<ast::TEnum>(tag.info.type) ||
          in.types.get<ast::TEnum>(tag.info.type).entity != front.declared.front().first ||
          !tree.is<ast::Literal>(tag.operand.id)) return false;
      const auto value = tree.get<ast::Literal>(tag.operand.id);
      if (value.info.type != integer || value.value != ast::int_value(in, target, integer, larger ? -3 : 1))
        return false;
      if (i < 2) {
        if (!tree.is<ast::InitList>(fields[1].id)) return false;
        const auto selected = tree.get<ast::InitList>(fields[1].id);
        const auto arm = tree.children(selected.elems);
        if (!i) payload = selected.info.type;
        if (selected.info.type != payload || !in.types.is<ast::TClass>(payload) ||
            arm.size() != 1 || arm[0].at != 1) return false;
        auto scalar = arm[0].id;
        int expected = i ? 5 : -2;
        if (!i && tree.is<ast::Unary>(scalar)) {
          const auto minus = tree.get<ast::Unary>(scalar);
          if (minus.op != ast::UnaryOp::minus) return false;
          scalar = minus.operand.id;
          expected = 2;
        }
        if (!tree.is<ast::Literal>(scalar) ||
            tree.get<ast::Literal>(scalar).value != ast::int_value(in, target, integer, expected)) return false;
      } else if (!tree.is<ast::ValueInit>(fields[1].id) ||
                 tree.get<ast::ValueInit>(fields[1].id).info.type != payload) return false;
      if (!i) {
        if (fields[2].at != 8 || !tree.is<ast::InitList>(fields[2].id)) return false;
        const auto nested = tree.get<ast::InitList>(fields[2].id);
        meta = nested.info.type;
        const auto pair = tree.children(nested.elems);
        if (meta == payload || !in.types.is<ast::TClass>(meta) || pair.size() != 2 || pair[0].at != 1 ||
            !tree.is<ast::Literal>(pair[0].id) || !tree.is<ast::ValueInit>(pair[1].id) ||
            tree.get<ast::ValueInit>(pair[1].id).info.type !=
                (larger ? ast::builtin(in, ast::Builtin::unsigned_long) : integer)) return false;
      } else if (!tree.is<ast::ValueInit>(fields[2].id) ||
                 tree.get<ast::ValueInit>(fields[2].id).info.type != meta) return false;
    }
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    const auto& lowered = s.get<pl::Lower>(key);
    if (!generated.body || !ir::verify(*generated.body) || !lowered.body) return false;
    // In the wide layout z has an explicitly empty union and an omitted
    // Meta with four bytes of internal padding. Scalar stores alone cannot
    // initialize the padding required by N3096 §6.7.10.
    if (larger) {
      const auto& graph = *generated.body;
      unsigned records = 0;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::alloc) continue;
        const auto args = graph.imms_of(n);
        if (args.size() < 3 || args[0] != std::to_underlying(locals[2].type) ||
            args[1] != std::to_underlying(ir::Storage::automatic)) continue;
        if (++records == 3 && (args[2] & 0xffu) != std::to_underlying(ir::Init::zero)) return false;
      }
      if (records != 3 || in.names.spelling(locals[2].name) != "z") return false;
    }
    const auto& body = lowered.body->f;
    unsigned slots = 0;
    for (ast::u32 n = 0; n < body.nodes.size(); ++n) {
      if (body.nodes[n].op != l2::Op::alloca) continue;
      const auto imms = body.imms_of(ir::NodeId(n));
      if (imms.size() < 2 || imms[0] != (larger ? 32u : 16u) || imms[1] != (larger ? 8u : 4u)) return false;
      ++slots;
    }
    return slots == 3;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "build.o", {}, config);
      for (auto text : {&first, &wide, &missing, &wide, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "build.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("literal"), "missing initializer enumerator at use");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, text == &wide),
                  "nested positional lists retain nominal tag, active arm, relative sites and typed zeros");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "payload layout and enumerator changes agree cold and resident through restoration");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "defaults.cpp",
          "union Payload { int number = 7; int other; }; struct Expr { Payload value; };\n"
          "constexpr Expr a{}; constexpr Expr b{{-2}};\n"
          "static_assert(a.value.number == 7 && b.value.number == -2);\n", "defaults.o", {}, config);
      check(!cpp.get<pl::TuFront>(tu).has_errors() && cpp.get<pl::Tu>({tu}).object,
            "C++ [dcl.init.aggr] nested union defaults and explicit overrides");
    }
  }
  pl::Session s;
  // 64 parent slots plus 64 * 63 normalized children, including all
  // implicitly initialized fields. One more omitted parent field exceeds
  // the per-initializer budget even though the object fits on the stack.
  std::string rows = "struct Row {";
  for (unsigned i = 0; i < 63; ++i) rows += std::format("int f{};", i);
  rows += "}; struct Sheet {";
  std::string init = "}; int f(void) { struct Sheet sheet = {";
  for (unsigned i = 0; i < 64; ++i) {
    rows += std::format("struct Row row{};", i);
    init += i ? ",{1}" : "{1}";
  }
  init += "}; return 0; }";
  source(s, file, rows + init);
  check(!s.get<pl::TuFront>(tu).has_errors(), "4096 normalized slots fit across nested lists");
  source(s, file, rows + "int extra;" + init);
  check(s.get<pl::TuFront>(tu).has_errors(), "nested lists share the enclosing initializer budget");
  const auto excess = first + "int f(void) { struct Expr x = {literal, {5, 99}}; return 0; }";
  source(s, file, excess);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == excess.find("99"), "no positional clause for a second union arm");
  // #4669. The parameter hides the enumerator before conversion to enum Op.
  source(s, file, first + "int f(int literal) { struct Expr x = {literal, {5}}; return 0; }");
  const auto reads_parameter = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 2 || !tree.is<ast::LocalVar>(slots[1].decl)) return false;
    const auto list = tree.get<ast::LocalVar>(slots[1].decl).init;
    if (!tree.is<ast::InitList>(list.id)) return false;
    const auto fields = tree.children(tree.get<ast::InitList>(list.id).elems);
    if (fields.size() != 3 || !tree.is<ast::ImplicitConversion>(fields[0].id)) return false;
    const auto tag = tree.get<ast::ImplicitConversion>(fields[0].id);
    if (tag.conversion != ast::ConversionKind::integral || !in.types.is<ast::TEnum>(tag.info.type) ||
        !tree.is<ast::ImplicitConversion>(tag.operand.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(tag.operand.id);
    return read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
           read.info.type == ast::builtin(in, ast::Builtin::int_) && tree.is<ast::LocalRef>(read.operand.id) &&
           tree.get<ast::LocalRef>(read.operand.id).local == 0;
  };
  check(s.get<pl::Tu>({tu}).object && reads_parameter(), "convert the hiding int parameter to the enum field type");
  // Valid C forms beyond the explicit, effect-free subset.
  for (auto body : {"int f(void) { struct Expr x = {literal, 5}; return 0; }",
                    "int f(void) { struct Expr x = {literal, {.other = 5}}; return 0; }",
                    "int get(void); int f(void) { struct Expr x = {literal, {get()}}; return 0; }"}) {
    source(s, file, first + body);
    check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object, body);
  }
}

// #4669. N3096 §§6.3.2.1, 6.5.16.1 and 6.7.10.
void parameter_member_initializers() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/prefix/use.c";
  constexpr auto header = "/prefix/layout.h";
  const std::string root = "#include \"layout.h\"\n"
      "int omitted(int x) { struct Frozen r = {x}; return r.prefix; }\n"
      "int braced(int x) { struct Frozen r = {x, {}, -921}; return r.suffix; }\n";
  const std::string initial = "struct Frozen { int prefix; unsigned char bytes[3]; int suffix; };\n";
  const std::string wide = "struct Frozen { int prefix; unsigned char bytes[9]; int suffix; };\n";
  const std::string unstable = "struct Frozen { int prefix; volatile unsigned char bytes[9]; int suffix; };\n";
  const auto inspect = [](pl::Session& s, unsigned bound) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || !tree.is<ast::LocalVar>(slots[1].decl)) return false;
      const auto init = tree.get<ast::LocalVar>(slots[1].decl).init;
      if (!tree.is<ast::InitList>(init.id)) return false;
      const auto fields = tree.children(tree.get<ast::InitList>(init.id).elems);
      if (fields.size() != 3 || !tree.is<ast::ValueInit>(fields[1].id) ||
          (i ? fields[1].at != 3 || fields[2].at != 6 : !tree.is<ast::ValueInit>(fields[2].id))) return false;
      const auto type = tree.get<ast::ValueInit>(fields[1].id).info.type;
      if (!in.types.is<ast::TArray>(type)) return false;
      const auto array = in.types.get<ast::TArray>(type);
      if (array.bound == ast::ConstId::none || ast::int_bits(in, array.bound) != ast::Bits128{bound, 0}) return false;
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      unsigned prefixes = 0;
      bool zeroed = false;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op == ir::Op::alloc) {
          const auto args = graph.imms_of(n);
          if (args.size() >= 3 && args[0] == std::to_underlying(slots[1].type))
            zeroed = (args[2] & 0xffu) == std::to_underlying(ir::Init::zero);
        }
        if (graph.node(n).op != ir::Op::store) continue;
        const auto args = graph.operands_of(n);
        const auto address = graph.value(args[1]);
        if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::ptr_member) continue;
        const auto path = graph.imms_of(ir::NodeId(address.def));
        if (path.size() != 3 || path[2] != ir::encode({ir::Step::field, 0})) continue;
        const auto value = graph.value(args.back());
        if (value.type != ir::Ty::of(integer) || (!value.param && graph.node(ir::NodeId(value.def)).op != ir::Op::load))
          return false;
        ++prefixes;
      }
      if (!zeroed || prefixes != 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&initial, &wide, &unstable, &wide, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &unstable)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find('}'), "volatile omitted member at the closing brace");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &wide ? 9 : 3),
                  "one parameter store initializes the prefix while the array receives zero");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "parameter initialization matches cold compilation through layout changes and repair");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/prefix/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), wide);
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ accepts both parameter initializer lists");
    }
  }
  pl::Session s;
  const auto qualified = initial + "int f(volatile int x) { struct Frozen r = {x}; return 0; }";
  source(s, file, qualified);
  const auto& rejected = s.get<pl::TuFront>(tu);
  check(rejected.has_errors() && !s.get<pl::Tu>({tu}).object && !rejected.messages.empty() &&
        rejected.messages.front().offset == qualified.find("volatile"), qualified);
  const auto effect = initial + "int f(int x) { struct Frozen r = {x++}; return 0; }";
  source(s, file, effect);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset >= effect.find("x++") && front.messages.front().offset < effect.find("}; return"),
        effect);
}

// #4598. N3096 §§6.2.6.1, 6.7.6.2 and 6.7.10. Empty, omitted
// and explicitly braced arrays use one typed zero, including after edits.
void empty_array_members() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto header = "/packet/layout.h";
  constexpr auto file = "/packet/build.c";
  const std::string root = "#include \"layout.h\"\n"
      "int build(void) { struct Packet a = {}; struct Packet b = {17};\n"
      "  struct Packet c = {17, {}, 31}; return c.after; }\n";
  const std::string initial = "struct Packet { int before; unsigned char bytes[3]; int after; };\n";
  const std::string wide = "struct Packet { int before; unsigned char bytes[9]; int after; };\n";
  const std::string unstable = "struct Packet { int before; volatile unsigned char bytes[3]; int after; };\n";
  const auto inspect = [](pl::Session& s, const ast::Target& target, unsigned bound) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 3) return false;
    for (unsigned i = 0; i < 3; ++i) {
      if (!tree.is<ast::LocalVar>(locals[i].decl) || (locals[i].flags & ast::local_flag::indeterminate)) return false;
      const auto init = tree.get<ast::LocalVar>(locals[i].decl).init;
      if (!tree.is<ast::InitList>(init.id)) return false;
      const auto fields = tree.children(tree.get<ast::InitList>(init.id).elems);
      if (fields.size() != 3 || !tree.is<ast::ValueInit>(fields[1].id)) return false;
      const auto type = tree.get<ast::ValueInit>(fields[1].id).info.type;
      if (!in.types.is<ast::TArray>(type)) return false;
      const auto array = in.types.get<ast::TArray>(type);
      if (array.elem != ast::builtin(in, ast::Builtin::unsigned_char) || array.bound == ast::ConstId::none ||
          ast::int_bits(in, array.bound) != ast::Bits128{bound, 0}) return false;
      if (i == 2 && (fields[0].at != 1 || fields[1].at != 3 || fields[2].at != 6 ||
                     tree.width(fields[1].id) != 2)) return false;
      for (auto index : {0u, 2u}) {
        const auto id = fields[index].id;
        if (i == 0 || (i == 1 && index == 2)) {
          if (!tree.is<ast::ValueInit>(id) || tree.get<ast::ValueInit>(id).info.type != integer) return false;
        } else if (!tree.is<ast::Literal>(id) ||
                   tree.get<ast::Literal>(id).value != ast::int_value(in, target, integer, index ? 31 : 17))
          return false;
      }
    }
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    const auto& lowered = s.get<pl::Lower>(key);
    if (!generated.body || !ir::verify(*generated.body) || !lowered.body) return false;
    // The byte array leaves padding ahead of 'after'. Check the compiler's
    // allocation policy without requiring a particular observed padding byte.
    const auto& graph = *generated.body;
    unsigned zeroed = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op != ir::Op::alloc) continue;
      const auto args = graph.imms_of(n);
      if (args.size() < 3 || args[0] != std::to_underlying(locals[0].type) ||
          args[1] != std::to_underlying(ir::Storage::automatic) ||
          (args[2] & 0xffu) != std::to_underlying(ir::Init::zero)) return false;
      ++zeroed;
    }
    const auto& body = lowered.body->f;
    unsigned slots = 0;
    for (ast::u32 i = 0; i < body.nodes.size(); ++i) {
      if (body.nodes[i].op != l2::Op::alloca) continue;
      const auto args = body.imms_of(ir::NodeId(i));
      if (args.size() < 2 || args[0] != (bound == 3 ? 12u : 20u) || args[1] != 4) return false;
      ++slots;
    }
    return zeroed == 3 && slots == 3;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "build.o", {}, config);
      for (auto text : {&initial, &wide, &unstable, &wide, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "build.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &unstable)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find('}'), "volatile omitted array at closing brace");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, text == &wide ? 9 : 3),
                  "array zero initialization preserves adjacent scalars and current allocation sizes");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "automatic array member edits and restoration agree cold and resident");
      }
      pl::Session ring;
      ring.set_source(tu, "ring.c",
          "struct Event { int x; }; struct Ring { struct Event slots[3]; int head; };\n"
          "int f(void) { struct Ring q = {}; return q.head; }\n", "ring.o", {}, config);
      check(!ring.get<pl::TuFront>(tu).has_errors() && ring.get<pl::Tu>({tu}).object,
            "empty initialization of a validated record array member reaches native emission");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "packet.cpp", wide +
          "constexpr Packet a{}; constexpr Packet b{17}; constexpr Packet c{17, {}, 31};\n"
          "static_assert(a.bytes[0] == 0 && b.bytes[8] == 0 && b.after == 0);\n"
          "static_assert(c.before == 17 && c.bytes[4] == 0 && c.after == 31);\n", "packet.o", {}, config);
      check(!cpp.get<pl::TuFront>(tu).has_errors() && cpp.get<pl::Tu>({tu}).object,
            "C++ [dcl.init.aggr] empty and omitted arrays preserve adjacent values");
    }
  }
  pl::Session s;
  for (const auto& text : {initial + "int f(void) { struct Packet p = {17, {1}, 31}; return 0; }",
                           unstable + "int f(void) { struct Packet p = {17, {}, 31}; return 0; }"}) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind('{'), "unsupported array clause at its opening brace");
  }
}

// #4578. N3096 §§6.2.4, 6.3.2.1, 6.5.2.1 and 6.7.10.
void automatic_record_arrays() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/record-array/use.c";
  constexpr auto header = "/record-array/item.h";
  const std::string root = "#include \"item.h\"\n"
      "int observe(struct Item *, struct Item *);\n"
      "int run(int i) { struct Item items[3] = {}; items[i].key = 7; return observe(items, &items[i]); }\n";
  const std::string prefix = "enum State { empty, live }; struct Item { char pad[";
  const std::string suffix = "]; int key; enum State state; struct Item *next; };\n";
  const auto initial = prefix + "1" + suffix;
  const auto larger = prefix + "17" + suffix;
  const std::string incomplete = "struct Item;\n";
  const auto inspect = [&](pl::Session& s, unsigned stride) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 2 || !in.types.is<ast::TArray>(locals[1].type) ||
        (locals[1].flags & ast::local_flag::indeterminate) || !tree.is<ast::LocalVar>(locals[1].decl)) return false;
    const auto array = in.types.get<ast::TArray>(locals[1].type);
    if (!in.types.is<ast::TClass>(array.elem) || array.bound == ast::ConstId::none ||
        ast::int_bits(in, array.bound) != ast::Bits128{3, 0}) return false;
    const auto init = tree.get<ast::LocalVar>(locals[1].decl).init;
    if (!tree.is<ast::ValueInit>(init.id) || tree.width(init.id) != 2 ||
        tree.get<ast::ValueInit>(init.id).info.type != locals[1].type || !tree.is<ast::Compound>(fn.body.tree))
      return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 3 || !tree.is<ast::Return>(stmts.back().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::Call>(result.id)) return false;
    const auto args = tree.children(tree.get<ast::Call>(result.id).args);
    if (args.size() != 2 || !tree.is<ast::ImplicitConversion>(args[0].id) || !tree.is<ast::Unary>(args[1].id))
      return false;
    const auto pointer = ast::pointer_to(in, array.elem);
    const auto decay = tree.get<ast::ImplicitConversion>(args[0].id);
    const auto address = tree.get<ast::Unary>(args[1].id);
    if (decay.conversion != ast::ConversionKind::array_to_pointer || decay.info.type != pointer ||
        !tree.is<ast::LocalRef>(decay.operand.id) || tree.get<ast::LocalRef>(decay.operand.id).local != 1 ||
        address.op != ast::UnaryOp::address_of || address.info.type != pointer ||
        !tree.is<ast::Unary>(address.operand.id)) return false;
    const auto element = tree.get<ast::Unary>(address.operand.id);
    if (element.op != ast::UnaryOp::deref || element.info.type != array.elem ||
        element.info.category != ast::ValueCategory::lvalue) return false;
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    unsigned arrays = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op != ir::Op::alloc) continue;
      const auto imms = graph.imms_of(n);
      if (imms.size() < 3 || imms[0] != std::to_underlying(locals[1].type)) continue;
      if (imms[1] != std::to_underlying(ir::Storage::automatic) ||
          (imms[2] & 0xffu) != std::to_underlying(ir::Init::zero)) return false;
      ++arrays;
    }
    const auto& lowered = s.get<pl::Lower>(key);
    if (arrays != 1 || !lowered.body) return false;
    const auto& native = lowered.body->f;
    bool storage = false, scale = false;
    for (ast::u32 i = 0; i < native.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      if (native.node(id).op == l2::Op::alloca) {
        const auto imms = native.imms_of(id);
        if (imms.size() >= 2 && imms[0] == stride * 3 && imms[1] == 8) storage = true;
      }
      if (native.node(id).op != l2::Op::mul) continue;
      for (auto arg : native.operands_of(id)) {
        const auto value = native.value(arg);
        if (value.param || native.nodes[value.def].op != l2::Op::const_) continue;
        const auto imms = native.imms_of(ir::NodeId(value.def));
        if (!imms.empty() && imms.front() == stride) scale = true;
      }
    }
    return storage && scale;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&initial, &larger, &incomplete, &larger, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &incomplete)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("items"), "incomplete array element at the object name");
          else
            check(!front.has_errors() && native.object && inspect(*s, text == &larger ? 40 : 24),
                  "one typed empty initializer zeroes the whole allocation and indexing uses padded stride");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "record array layout edits, incompleteness and repair agree with cold compilation");
      }
    }
  }
  pl::Session s;
  // Stay below the element-count limit on both sides of the byte budget.
  const std::string start = "struct Cell { int value; char pad[508]; }; int f(void) { struct Cell cells[";
  const std::string end = "] = {}; return 0; }";
  source(s, file, start + "2048" + end);
  check(!s.get<pl::TuFront>(tu).has_errors(), "one MiB of record elements fits the automatic storage budget");
  for (auto bound : {"0", "2049"}) {
    const auto text = start + bound + end;
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.find(bound[0] == '0' ? "0]" : "cells"), text);
  }
}

// #4604. N3096 §§6.2.1, 6.7.6.2 and 6.7.10. Each written row
// has its own list, while each unmentioned trailing row is one typed zero.
void positional_record_arrays() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/positional/use.c";
  constexpr auto header = "/positional/row.h";
  const std::string root = "#include \"row.h\"\n"
      "int read(int i) { struct Row rows[] = {{-2, 3}, {}, {5},};\n"
      "  struct Row tail[4] = {{7, 11},}; return rows[i].key; }\n";
  const std::string first = "struct Row { int key; int tag; };\n";
  const std::string larger = "struct Row { int key; int tag; int extra; };\n";
  const std::string missing = "struct Row;\n";
  const auto inspect = [](pl::Session& s, const ast::Target& target, unsigned fields) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 3) return false;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    ast::QualType element{};
    for (unsigned i = 0; i < 2; ++i) {
      const auto& local = locals[i + 1];
      if (!in.types.is<ast::TArray>(local.type) || (local.flags & ast::local_flag::indeterminate) ||
          !tree.is<ast::LocalVar>(local.decl)) return false;
      const auto type = in.types.get<ast::TArray>(local.type);
      if (!i) element = type.elem;
      if (!in.types.is<ast::TClass>(element) || element != type.elem || type.bound == ast::ConstId::none ||
          ast::int_bits(in, type.bound) != ast::Bits128{3u + i, 0}) return false;
      const auto init = tree.get<ast::LocalVar>(local.decl).init;
      if (!tree.is<ast::InitList>(init.id)) return false;
      const auto list = tree.get<ast::InitList>(init.id);
      const auto rows = tree.children(list.elems);
      if (list.info.type != local.type || rows.size() != 3u + i) return false;
      constexpr std::array starts{1u, 8u, 11u};
      for (unsigned j = 0; j < rows.size(); ++j) {
        if (i && j) {
          if (!tree.is<ast::ValueInit>(rows[j].id) || tree.get<ast::ValueInit>(rows[j].id).info.type != element)
            return false;
          continue;
        }
        if (!tree.is<ast::InitList>(rows[j].id) || rows[j].at != starts[j]) return false;
        const auto row = tree.get<ast::InitList>(rows[j].id);
        const auto values = tree.children(row.elems);
        if (row.info.type != element || values.size() != fields) return false;
        for (unsigned k = 0; k < fields; ++k) {
          auto id = values[k].id;
          if (j == 1 || k >= (j == 2 ? 1u : 2u)) {
            if (!tree.is<ast::ValueInit>(id) || tree.get<ast::ValueInit>(id).info.type != integer) return false;
            continue;
          }
          if (values[k].at != (k == 0 ? 1u : i ? 3u : 4u)) return false;
          int expected = i ? (k ? 11 : 7) : j ? 5 : k ? 3 : -2;
          if (expected == -2 && tree.is<ast::Unary>(id)) {
            const auto sign = tree.get<ast::Unary>(id);
            if (sign.op != ast::UnaryOp::minus) return false;
            id = sign.operand.id;
            expected = 2;
          }
          if (!tree.is<ast::Literal>(id) || tree.get<ast::Literal>(id).value != ast::int_value(in, target, integer, expected))
            return false;
        }
      }
    }
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    const auto& lowered = s.get<pl::Lower>(key);
    if (!generated.body || !ir::verify(*generated.body) || !lowered.body) return false;
    const auto& body = lowered.body->f;
    std::vector<ast::u32> sizes;
    for (ast::u32 n = 0; n < body.nodes.size(); ++n) {
      if (body.nodes[n].op != l2::Op::alloca) continue;
      const auto args = body.imms_of(ir::NodeId(n));
      if (args.size() < 2 || args[1] != 4) return false;
      if (args[0] > 4) sizes.push_back(static_cast<ast::u32>(args[0]));
    }
    std::ranges::sort(sizes);
    return sizes == std::vector<ast::u32>{3u * fields * 4, 4u * fields * 4};
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&first, &larger, &missing, &larger, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("rows"), "incomplete element at inferred array name");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, text == &first ? 2 : 3),
                  "inferred and fixed row lists preserve relative sites, signed fields, zero fill and storage");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "row layout edits, incomplete tag and restoration agree cold and resident");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "rows.cpp", larger +
          "constexpr Row rows[] = {{-2, 3}, {}, {5},}; constexpr Row tail[4] = {{7, 11},};\n"
          "static_assert(sizeof(rows) == 3 * sizeof(Row) && rows[0].key == -2 && rows[1].tag == 0);\n"
          "static_assert(rows[2].extra == 0 && tail[0].tag == 11 && tail[3].key == 0);\n", "rows.o", {}, config);
      check(!cpp.get<pl::TuFront>(tu).has_errors() && cpp.get<pl::Tu>({tu}).object,
            "C++ aggregate controls infer three rows and zero omitted members and rows");
    }
  }
  pl::Session s;
  const auto reject = [&](std::string_view declaration, std::string_view site) {
    const auto text = first + "int f(void) { struct Row r" + std::string(declaration) + "; return 0; }";
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.find(site), text);
  };
  reject("[1] = {{1}, {2}}", "{2}");
  reject("[] = {}", "]");
  reject("[0] = {{1}}", "0]");
  reject("[] = {{1, 2, 77}}", "77");
  const auto budget = larger + "int f(void) { struct Row r[";
  const std::string end = "] = {{1}}; return 0; }";
  // Every row costs one slot plus three field slots, including omitted rows.
  source(s, file, budget + "1024" + end);
  check(!s.get<pl::TuFront>(tu).has_errors(), "exactly 4096 normalized slots fit");
  source(s, file, budget + "1025" + end);
  check(s.get<pl::TuFront>(tu).has_errors(), "omitted row work participates in the expansion budget");
}

void automatic_record_limits() {
  constexpr auto file = "/c23-jobs/budget.c";
  const std::string types = "struct Block { long words[65536]; }; struct Pad { char bytes[524287]; }; "
                            "struct Byte { char x; }; ";
  pl::Session session;
  source(session, file, types);
  check(!session.get<pl::TuFront>(tu).has_errors(), "large member bounds alone require no automatic storage");
  source(session, file, types + "int f(void) { struct Block a; struct Block b; return 0; }");
  check(!session.get<pl::TuFront>(tu).has_errors(), "two half-MiB records fit the per-function budget");
  const auto reject = [&](const std::string& text, std::string_view site) {
    source(session, file, text);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == text.rfind(site) &&
          !session.get<pl::Tu>({tu}).object, text);
  };
  // The second case needs one byte of inter-object padding before b.
  for (auto first : {"Block", "Pad"})
    reject(types + std::format("int f(void) {{ struct {} a; struct Block b; struct Byte extra; return 0; }}", first),
           "extra");
  const auto aliases = types + "typedef struct Block Half; ";
  source(session, file, aliases + "int f(void) { Half a; { Half b; } return 0; }");
  check(!session.get<pl::TuFront>(tu).has_errors(), "nested typedef objects fit the same aligned budget");
  reject(aliases + "int f(void) { Half a; { Half b; struct Byte extra; } return 0; }", "extra");
  // #4491. 524287 bytes, one padding byte, then two quarter-MiB records.
  const auto grouped = types + "struct Quarter { long words[32768]; }; ";
  source(session, file, grouped + "int f(void) { struct Pad p; struct Quarter a, b; return 0; }");
  check(!session.get<pl::TuFront>(tu).has_errors(), "the second grouped slot reaches the aligned budget exactly");
  reject(grouped + "int f(void) { struct Pad p; struct Quarter a, b, excess; return 0; }", "excess");
  reject("struct Lane; int f(void) { struct Lane *p, incomplete, *q; return 0; }", "incomplete");
  reject("struct Job; int f(void) { struct Job before; return 0; } struct Job { int id; };", "before");
  reject("union Job; int f(void) { struct Job wrong; return 0; }", "Job wrong");
  const std::string local = "struct Job { int id; }; int f(void) { struct Job item";
  source(session, file, local + " = {3}; return item.id; }");
  check(!session.get<pl::TuFront>(tu).has_errors() && session.get<pl::Tu>({tu}).object,
        "a positional initializer now supplies the automatic int field");
  // #4652. A fixed bound supplies the storage extent without an initializer.
  source(session, file, local + "[2]; return 0; }");
  check(!session.get<pl::TuFront>(tu).has_errors() && session.get<pl::Tu>({tu}).object,
        "an unused fixed array of structures needs no initializer");
  reject(local + "[]; return 0; }", "; return");
  const std::string duplicate = "struct Job { int id; }; int f(void) { struct Job one; struct Job one; return 0; }";
  reject(duplicate, "one;");
  const auto& front = session.get<pl::TuFront>(tu);
  check(front.messages.size() == 1 && front.messages.front().notes.size() == 1 &&
        front.messages.front().notes.front().source &&
        front.messages.front().notes.front().source->first.column == duplicate.find("one;") + 1,
        "the duplicate local cites the first record object");
}

// #3877. Adapt the independent controls at 1985652c5 to current C local flags.
void record_pointer_locals() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-address/record-local.c";
  // A pointer to an incomplete tag is a complete object type. With no initializer, the automatic
  // pointer is indeterminate. N3096 §§6.2.4, 6.7.10p11 and N3220 §§6.2.4, 6.7.11p11.
  const std::string complete = "struct Lane { int sequence; };\n"
      "int scan_lane(int amount) {\n"
      "    struct Lane *cursor;\n"
      "    int checkpoint = amount;\n"
      "    return checkpoint;\n}\n"
      "int main(void) { return scan_lane(53); }\n";
  const std::string qualified = "struct Lane { int sequence; };\n"
      "int scan_lane(void) {\n"
      "    const struct Lane *volatile cursor;\n"
      "    struct Lane *const stable;\n"
      "    return 41;\n}\n";
  const std::string incomplete = "struct PendingLane;\n"
      "int wait_for_lane(void) {\n"
      "    struct PendingLane *cursor;\n"
      "    return 37;\n}\n";
  const auto unused_slot = [](pl::Session& session, std::string_view function_name, std::string_view name,
                              ast::Cv pointer_cv, ast::Cv pointee_cv, std::size_t expected = 1) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, function_name, &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    if (fn == unit.functions.end()) return false;
    auto& in = session.interners();
    const auto locals = in.seqs.elements(fn->body.locals);
    const auto local = std::ranges::find_if(locals, [&](const ast::LocalRec& slot) {
      return in.names.spelling(slot.name) == name;
    });
    if (local == locals.end() || local->decl == ast::NodeId::none || !in.ast.is<ast::LocalVar>(local->decl)) return false;
    const auto decl = in.ast.get<ast::LocalVar>(local->decl);
    const auto type = in.canonical(local->type);
    if (!ast::is_pointer(in, type) || ast::cv_of(type) != pointer_cv ||
        decl.local != static_cast<ast::u32>(local - locals.begin()) || decl.init.id != ast::NodeId::none ||
        !(local->flags & ast::local_flag::indeterminate)) return false;
    const auto pointee = in.canonical(ast::pointee_of(in, type));
    if (!in.types.is<ast::TClass>(pointee) || ast::cv_of(pointee) != pointee_cv) return false;

    const auto& generated = session.get<pl::FunctionIr>({tu, entity->id});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    std::vector<ir::ValueId> addresses;
    for (std::uint32_t i = 0; i < body.nodes.size(); ++i) {
      if (body.nodes[i].op != ir::Op::alloc) continue;
      const auto node = ir::NodeId(i);
      const auto imms = body.imms_of(node);
      if (imms.empty() || imms.front() != std::to_underlying(type)) continue;
      if (imms.size() < 3 || imms[1] != std::to_underlying(ir::Storage::automatic) ||
          (imms[2] & 0xffu) != std::to_underlying(ir::Init::indeterminate)) return false;
      const auto results = body.results_of(node);
      if (results.size() != 2) return false;
      if (std::ranges::contains(addresses, results.back())) return false;
      addresses.push_back(results.back());
    }
    if (addresses.size() != expected) return false;
    for (auto address : addresses) {
      std::vector<ir::Op> lifetime;
      for (std::uint32_t i = 0; i < body.nodes.size(); ++i) {
        const auto uses = body.operands_of(ir::NodeId(i));
        if (std::ranges::contains(uses, address)) lifetime.push_back(body.nodes[i].op);
      }
      if (lifetime != std::vector{ir::Op::obj__begin, ir::Op::obj__end, ir::Op::dealloc}) return false;
    }
    return true;
  };

  pl::Session resident;
  source(resident, file, complete);
  const auto first = image(resident);
  check(first && unused_slot(resident, "scan_lane", "cursor", ast::Cv::none, ast::Cv::none),
        "a complete-tag pointer local has an indeterminate automatic slot with no value access");
  const auto tag = resident.get<pl::DefinitionAt>(
      {tu, pp::path_id(file), static_cast<std::uint32_t>(complete.rfind("Lane *"))});
  const auto& trace = resident.get<pl::TuFront>(tu).source_declaration_trace;
  check(tag && tag->path == file && tag->offset == complete.find("Lane") && trace.contains(std::format(
            "C local struct tag Lane at {}:3:12 declared at {}:1:8", file, file)),
        "the local tag trace and navigation identify its file-scope definition");

  const auto duplicate = [&](std::string text, std::string_view where, unsigned line, unsigned column) {
    source(resident, file, std::move(text));
    const auto& front = resident.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().where.ends_with(where) &&
          front.messages.front().text == "duplicate name in the same C block" &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
          front.messages.front().notes.front().source->file == file &&
          front.messages.front().notes.front().source->first.line == line &&
          front.messages.front().notes.front().source->first.column == column && !resident.get<pl::Tu>({tu}).object,
          "a same-block collision identifies the new name and the original declaration");
  };
  duplicate("struct Lane { int sequence; };\nint scan_lane(int cursor) {\n"
            "    struct Lane *cursor;\n    return 41;\n}\n", ":3:18", 2, 19);
  duplicate("struct Lane { int sequence; };\nint scan_lane(void) {\n"
            "    struct Lane *cursor;\n    int cursor = 41;\n    return 41;\n}\n", ":4:9", 3, 18);

  // The tag namespace remains visible even when a parameter uses the
  // same spelling. An empty macro between the tag and star retains the site.
  const std::string shadow =
      "#define FAR\nstruct Lane;\nint scan_lane(int Lane) { struct Lane FAR *cursor; return Lane; }\n";
  source(resident, file, shadow);
  const auto moved = resident.get<pl::DefinitionAt>(
      {tu, pp::path_id(file), static_cast<ast::u32>(shadow.rfind("Lane FAR"))});
  check(object_bytes(resident) && unused_slot(resident, "scan_lane", "cursor", ast::Cv::none, ast::Cv::none) &&
        moved && moved->path == file && moved->offset == shadow.find("Lane"),
        "a parameter does not hide the relocated tag from a local pointer declaration");

  // #4491. N3096 §§6.2.4, 6.7.6 and 6.8.2. Each declarator starts
  // from the same specifiers, even when a preceding item was a statement.
  source(resident, file, "struct Lane; int run(void) { struct Lane *p, *q; return 0; }");
  check(object_bytes(resident) && unused_slot(resident, "run", "p", ast::Cv::none, ast::Cv::none, 2) &&
        unused_slot(resident, "run", "q", ast::Cv::none, ast::Cv::none, 2),
        "two uninitialized pointers to one opaque tag have distinct automatic lifetimes");
  source(resident, file, "struct Lane; int run(void) { const struct Lane *volatile p, *q; return 0; }");
  check(object_bytes(resident) && unused_slot(resident, "run", "p", ast::Cv::volatile_, ast::Cv::const_) &&
        unused_slot(resident, "run", "q", ast::Cv::none, ast::Cv::const_),
        "only the shared pointee qualifiers propagate to the second pointer");
  const std::string mixed = "struct Lane { int id; }; int run(void) { int n = 1; n = 3; "
                            "struct Lane first, *cursor, last; return n; }";
  source(resident, file, mixed);
  const auto mixed_slots = [&] {
    const auto& unit = resident.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = resident.interners();
    const auto locals = in.seqs.elements(unit.functions.front().body.locals);
    if (locals.size() != 4 || !in.types.is<ast::TClass>(locals[1].type) ||
        locals[2].type != ast::pointer_to(in, locals[1].type) || locals[3].type != locals[1].type) return false;
    constexpr std::array names{"n", "first", "cursor", "last"};
    for (ast::u32 i = 1; i < names.size(); ++i) {
      const auto& local = locals[i];
      if (in.names.spelling(local.name) != names[i] || !(local.flags & ast::local_flag::indeterminate) ||
          !in.ast.is<ast::LocalVar>(local.decl)) return false;
      const auto decl = in.ast.get<ast::LocalVar>(local.decl);
      if (decl.local != i || decl.init.id != ast::NodeId::none) return false;
    }
    return true;
  };
  check(object_bytes(resident) && mixed_slots() &&
        unused_slot(resident, "run", "cursor", ast::Cv::none, ast::Cv::none),
        "each record or pointer occupies its own source-ordered declaration slot after an assignment");
  duplicate("struct Lane { int id; };\nint run(void) {\n    struct Lane one, *middle, one; return 0; }",
            ":3:31", 3, 17);

  // Valid C declarations deferred by this bounded slice.
  const auto deferred = [&](std::string_view local, std::string_view marker) {
    const auto text = std::format("struct Lane; int run(void) {{ {}; return 0; }}", local);
    source(resident, file, text);
    const auto& front = resident.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == text.rfind(marker) &&
          !resident.get<pl::Tu>({tu}).object, text);
  };
  deferred("struct Missing *p", "Missing");
  deferred("struct Lane **p", "*p");
  source(resident, file, "struct Lane; int run(void) { struct Lane *p = nullptr; return p == 0; }");
  check(object_bytes(resident).has_value(), "a null-initialized pointer to an opaque tag can be read");

  // These uses are outside #3877, not C constraint violations. The dead
  // branches never evaluate an indeterminate pointer.
  for (std::string_view use : {"if (0) return observe(cursor);", "if (0) return cursor == 0;",
                               "cursor = 0;", "if (0) return &cursor != 0;"}) {
    const std::string prefix = "struct Lane; int observe(struct Lane *); "
                               "int run(void) { struct Lane *cursor; ";
    const auto text = prefix + std::string(use) + " return 0; }";
    source(resident, file, text);
    const auto& front = resident.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().offset >= prefix.size() && front.messages.front().offset < prefix.size() + use.size() &&
          !resident.get<pl::Tu>({tu}).object, text);
  }

  const std::string wrong_kind = "union Lane; int run(void) { struct Lane *p; return 0; }";
  source(resident, file, wrong_kind);
  const auto& conflict = resident.get<pl::TuFront>(tu);
  check(conflict.has_errors() && conflict.messages.size() == 1 &&
        conflict.messages.front().offset == wrong_kind.rfind("Lane") && !resident.get<pl::Tu>({tu}).object,
        "a union tag cannot supply the visible struct declaration");

  source(resident, file, qualified);
  check(object_bytes(resident) && unused_slot(resident, "scan_lane", "cursor", ast::Cv::volatile_, ast::Cv::const_) &&
        unused_slot(resident, "scan_lane", "stable", ast::Cv::const_, ast::Cv::none),
        "qualifiers on the pointee and pointer slot remain independent without creating a memory access");
  source(resident, file, incomplete);
  check(object_bytes(resident) && unused_slot(resident, "wait_for_lane", "cursor", ast::Cv::none, ast::Cv::none),
        "a pointer to a visible incomplete tag needs no pointee allocation or layout");

  // #4011. N3096 §§6.2.1, 6.7.6.1, 6.7.8 and 6.7.10.
  // Adapt the independent slot and span checks from 15b927a2e..390199f11.
  const std::string record_alias = "typedef struct { int units; } Payload;\n";
  const std::string aliased = record_alias +
      "typedef Payload Sample;\n"
      "struct Payload { int distinct; };\n"
      "typedef struct Pending Pending;\n"
      "int take_payload(Payload *);\n"
      "int take_tag(struct Payload *);\n"
      "int take_pending(Pending *);\n"
      "int inspect(int count) {\n"
      "    const Sample *volatile cursor;\n"
      "    Payload *const stable;\n"
      "    Payload *Payload;\n"
      "    struct Payload *tagged;\n"
      "    Pending *next;\n"
      "    int snapshot = count;\n"
      "    return snapshot;\n}\n";
  struct AliasSlot {
    std::string_view spelling, name, prototype;
    ast::Cv pointer, pointee;
  };
  constexpr std::array alias_slots{
      AliasSlot{"const Sample *volatile cursor;", "cursor", "take_payload", ast::Cv::volatile_, ast::Cv::const_},
      AliasSlot{"Payload *const stable;", "stable", "take_payload", ast::Cv::const_, ast::Cv::none},
      AliasSlot{"Payload *Payload;", "Payload", "take_payload", ast::Cv::none, ast::Cv::none},
      AliasSlot{"struct Payload *tagged;", "tagged", "take_tag", ast::Cv::none, ast::Cv::none},
      AliasSlot{"Pending *next;", "next", "take_pending", ast::Cv::none, ast::Cv::none},
  };
  source(resident, file, aliased);
  const auto alias_object = object_bytes(resident);
  check(alias_object.has_value(), "emit a function with complete, incomplete and independently qualified typedef pointer locals");
  const auto alias_ast_matches = [&] {
    const auto& unit = resident.get<pl::TuUnit>(tu);
    const auto inspect = std::ranges::find(unit.entities, std::string_view("inspect"), &pl::Entity::name);
    if (inspect == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, inspect->id, &pl::FunctionDef::entity);
    auto& in = resident.interners();
    if (fn == unit.functions.end() || !in.ast.is<ast::Compound>(fn->body.tree)) return false;
    const auto locals = in.seqs.elements(fn->body.locals);
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(fn->body.tree).stmts);
    if (locals.size() != alias_slots.size() + 2 || statements.size() != alias_slots.size() + 2) return false;
    for (std::size_t i = 0; i < alias_slots.size(); ++i) {
      const auto& expected = alias_slots[i];
      const auto prototype = std::ranges::find(unit.entities, expected.prototype, &pl::Entity::name);
      if (prototype == unit.entities.end()) return false;
      const auto prototype_type = in.canonical(prototype->type);
      if (!in.types.is<ast::TFunction>(prototype_type)) return false;
      const auto signature = in.types.get<ast::TFunction>(prototype_type);
      const auto formals = in.seqs.elements(signature.params);
      if (formals.size() != 1 || !ast::is_pointer(in, in.canonical(formals[0]))) return false;
      const auto nominal = in.canonical(ast::pointee_of(in, in.canonical(formals[0])));
      const auto& local = locals[i + 1];
      const auto& statement = statements[i];
      if (!in.ast.is<ast::DeclStmt>(statement.id)) return false;
      const auto decls = in.ast.children(in.ast.get<ast::DeclStmt>(statement.id).decls);
      if (decls.size() != 1 || !in.ast.is<ast::LocalVar>(decls[0].id) || local.decl != decls[0].id) return false;
      const auto declared = in.canonical(local.type);
      if (!ast::is_pointer(in, declared) ||
          in.canonical(ast::pointee_of(in, declared)) != ast::with_cv(nominal, expected.pointee) ||
          in.names.spelling(local.name) != expected.name) return false;
      const auto at = fn->body_offset + statement.at;
      const auto child_at = at + decls[0].at;
      const auto written = aliased.find(expected.spelling);
      const auto semicolon = written + expected.spelling.size() - 1;
      if (resident.byte_offset(tu, {fn->item, at}) != written ||
          resident.byte_offset(tu, {fn->item, at + in.ast.width(statement.id) - 1}) != semicolon ||
          resident.byte_offset(tu, {fn->item, child_at}) != written ||
          resident.byte_offset(tu, {fn->item, child_at + in.ast.width(decls[0].id) - 1}) != semicolon ||
          !unused_slot(resident, "inspect", expected.name, expected.pointer, expected.pointee)) return false;
    }
    return true;
  };
  check(alias_object && alias_ast_matches(),
        "typedef pointer declarations retain the original nominal type, qualifiers, declaration span and unread automatic slot");

  source(resident, file, record_alias + "int inspect(void) { const Payload *volatile p, *q; return 0; }");
  check(object_bytes(resident) && unused_slot(resident, "inspect", "p", ast::Cv::volatile_, ast::Cv::const_) &&
        unused_slot(resident, "inspect", "q", ast::Cv::none, ast::Cv::const_),
        "a shared typedef propagates pointee qualifiers independently of each pointer slot");
  source(resident, file, record_alias + "int inspect(void) { Payload *cursor = nullptr; return cursor == 0; }");
  check(object_bytes(resident).has_value(), "null initialization permits reading an automatic typedef pointer");

  // #4011 with #4508. Each initialized declarator binds before the
  // following initializer, and both use the same written synonym.
  const std::string local_types = "typedef struct Entry { int units; } Entry;\n"
                                  "typedef Entry View;\n"
                                  "struct Other { int units; };\n";
  const auto grouped_init = local_types + "int inspect(struct Entry *input) {\n"
      "    const View *first = input, *later = first;\n"
      "    return later == first;\n}\n";
  const auto initialized_aliases = [&] {
    const auto& unit = resident.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = resident.interners();
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 3 || !ast::is_pointer(in, in.canonical(slots[0].type))) return false;
    const auto record = in.canonical(ast::pointee_of(in, in.canonical(slots[0].type)));
    const auto view = ast::pointer_to(in, in.qualified(record, ast::Cv::const_));
    for (ast::u32 i = 1; i <= 2; ++i) {
      const auto& slot = slots[i];
      if (in.canonical(slot.type) != view || (slot.flags & ast::local_flag::indeterminate) ||
          !in.ast.is<ast::LocalVar>(slot.decl)) return false;
      const auto decl = in.ast.get<ast::LocalVar>(slot.decl);
      if (decl.local != i || !in.ast.is<ast::ImplicitConversion>(decl.init.id)) return false;
      const auto init = in.ast.get<ast::ImplicitConversion>(decl.init.id);
      if (in.canonical(init.info.type) != view) return false;
      if (i == 1 && init.conversion != ast::ConversionKind::qualification) return false;
      if (i == 2 && (init.conversion != ast::ConversionKind::lvalue_to_rvalue ||
                     !in.ast.is<ast::LocalRef>(init.operand.id) ||
                     in.ast.get<ast::LocalRef>(init.operand.id).local != 1)) return false;
    }
    for (auto offset : {0u, 3u}) {
      const auto def = resident.get<pl::DefinitionAt>(
          {tu, pp::path_id(file), static_cast<ast::u32>(grouped_init.rfind("View") + offset)});
      if (!def || def->path != file || def->offset != grouped_init.find("View;")) return false;
    }
    return true;
  };
  source(resident, file, grouped_init);
  const auto grouped_bytes = object_bytes(resident);
  check(grouped_bytes && initialized_aliases(),
        "grouped initialization adds const, reads the first binding and resolves the written typedef");
  for (const auto& invalid : {
           local_types + "int inspect(struct Other *input) { View *first = input, *later = nullptr; return 0; }",
           local_types + "int inspect(const struct Entry *input) { View *first = nullptr, *later = input; return 0; }"}) {
    source(resident, file, invalid);
    const auto& front = resident.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == invalid.rfind("input") &&
          !resident.get<pl::Tu>({tu}).object, invalid);
  }
  source(resident, file, grouped_init);
  check(grouped_bytes && object_bytes(resident) == grouped_bytes && initialized_aliases(),
        "repair restores grouped declarations, exact typedef navigation and the original object");

  const auto reject_alias = [&](std::string_view body, std::string_view site) {
    const auto text = record_alias + "int consume(Payload *);\n" + std::string(body);
    source(resident, file, text);
    const auto& front = resident.get<pl::TuFront>(tu);
    const auto at = text.rfind(site);
    check(front.has_errors() && front.messages.size() == 1 && at != std::string::npos &&
          front.messages.front().offset >= at && front.messages.front().offset < at + site.size() &&
          !resident.get<pl::Tu>({tu}).object, text);
  };
  // The extra star and array are subset limits. Hidden aliases cannot
  // start declarations, whether hidden by a parameter or the prior local.
  reject_alias("int inspect(void) { Payload **cursor; return 1; }", "*");
  reject_alias("int inspect(void) { Payload *cursor[2]; return 1; }", "[");
  reject_alias("int inspect(int Payload) { Payload *cursor; return 1; }", "Payload *cursor");
  reject_alias("int inspect(void) { Payload *Payload; Payload *other; return 1; }", "Payload *other");
  const auto unused = record_alias + "int consume(Payload *);\nint inspect(void) { Payload value; return 1; }";
  source(resident, file, unused);
  check(object_bytes(resident).has_value(), "an anonymous structure typedef supplies an unused automatic object");
  // As for a raw tag, check unsupported reads without evaluating them.
  reject_alias("int inspect(void) { Payload *cursor; if (0) return consume(cursor); return 1; }", "cursor)");
  reject_alias("int inspect(void) { Payload *cursor; if (0) return cursor == 0; return 1; }", "cursor == 0");

  source(resident, file, aliased);
  check(alias_object && object_bytes(resident) == alias_object && alias_ast_matches(),
        "repair restores the typedef pointer declarations and the original object");

  source(resident, file, complete);
  const auto restored = image(resident);
  pl::Session cold;
  source(cold, file, complete);
  check(first && restored == first && image(cold) == first &&
        unused_slot(resident, "scan_lane", "cursor", ast::Cv::none, ast::Cv::none) &&
        unused_slot(cold, "scan_lane", "cursor", ast::Cv::none, ast::Cv::none),
        "repair restores the cold executable and the same uninitialized local semantics");
}

// #4028. N3096 §§6.2.3, 6.2.7 and 6.9.1. Adapt 076415622 to
// #3656 forwarding. callback_member_null_comparisons covers #4023.
void named_record_pointer_formals() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/c23-record-formal/relay.c";
  constexpr auto header = "/c23-record-formal/records.h";
  const std::string initial = "typedef struct Record Packet; typedef Packet View;\n";
  const std::string changed = "\n\ntypedef struct Record { int marker; int extra[3]; } Packet;\ntypedef Packet View;\n";
  const std::string text =
      "#include \"records.h\"\n"
      "int receive(const struct Record *, int);\n"
      "int inspect(const struct Record *, int);\n"
      "int inspect(const View *const packet, int code) { return receive(packet, code); }\n";
  auto tagged = text;
  tagged.replace(text.find("View"), 4, "struct Record");
  const auto edit = [&](pl::Session& session, const std::string& contents) {
    session.db().set<pp::FileContent>(pp::path_id(header), contents);
  };
  const auto locates = [&](pl::Session& session, const std::string& contents) {
    const auto alias = session.get<pl::DefinitionAt>(
        {tu, pp::path_id(file), static_cast<ast::u32>(text.find("View *const") + 1)});
    const auto& detail = session.get<pl::TuFront>(tu).source_declaration_trace;
    return alias && alias->path == header && alias->offset == contents.find("View;") &&
           detail.contains("C prototype record typedef View at /c23-record-formal/relay.c:4:19");
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& session, const std::string& root, const std::string& contents) {
        session.set_source(tu, file, root, "relay.o", {}, config);
        edit(session, contents);
      };
      pl::Session warm, raw;
      install(warm, text, initial);
      install(raw, tagged, initial);
      const auto before = warm.get<pl::Tu>({tu}).object;
      check(before && locates(warm, initial) && before == raw.get<pl::Tu>({tu}).object,
            "a typedef pointer formal navigates to its synonym and emits the raw-tag forwarding object");
      edit(warm, changed);
      pl::Session cold;
      install(cold, text, changed);
      check(before && warm.get<pl::Tu>({tu}).object == before && cold.get<pl::Tu>({tu}).object == before &&
            locates(warm, changed) && locates(cold, changed),
            "completion moves the ordinary alias without changing pointer forwarding code");
      edit(warm, "struct Record; typedef struct Other View;\n");
      const auto& bad = warm.get<pl::TuFront>(tu);
      check(bad.has_errors() && bad.messages.size() == 1 &&
            bad.messages.front().text == "incompatible declarations of C function" &&
            bad.messages.front().where.ends_with("relay.c:4:5") && bad.messages.front().notes.size() == 1 &&
            bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 3 &&
            !warm.get<pl::Tu>({tu}).object, "retargeting the synonym diagnoses the definition and prior tagged prototype");
      edit(warm, initial);
      check(before && warm.get<pl::Tu>({tu}).object == before && locates(warm, initial),
            "repair restores the incomplete tag's forwarding object and navigation");
    }
  }
}

// #3928. N3096 §§6.3.2.1 and 6.5.3.3/5. Negation reads the pointer,
// regardless of whether a definition of its pointee is visible.
void record_pointer_negation() {
  namespace ast = ycxx::ast;
  constexpr auto header = "/c23-negation/check.h";
  const std::string opaque = "struct Frame;\nint absent(const struct Frame *const p) { return !(p); }\n";
  const std::string complete = "struct Frame { int id; };\nint absent(const struct Frame *const p) { return !p; }\n";
  const std::string invalid = "struct Frame;\nint absent(const struct Frame *const p) { return !(missing); }\n";
  const auto typed = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto value = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::ImplicitConversion>(value.id)) return false;
    const auto result = tree.get<ast::ImplicitConversion>(value.id);
    if (result.conversion != ast::ConversionKind::integral || result.info.type != ast::builtin(in, ast::Builtin::int_) ||
        !tree.is<ast::Unary>(result.operand.id)) return false;
    const auto op = tree.get<ast::Unary>(result.operand.id);
    if (op.op != ast::UnaryOp::not_ || !tree.is<ast::ImplicitConversion>(op.operand.id)) return false;
    const auto truth = tree.get<ast::ImplicitConversion>(op.operand.id);
    if (truth.conversion != ast::ConversionKind::boolean || truth.info.type != ast::builtin(in, ast::Builtin::bool_) ||
        !tree.is<ast::ImplicitConversion>(truth.operand.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(truth.operand.id);
    auto id = read.operand.id;
    if (text == opaque) {
      if (!tree.is<ast::Paren>(id)) return false;
      id = tree.get<ast::Paren>(id).operand.id;
    }
    if (!tree.is<ast::LocalRef>(id)) return false;
    const auto ref = tree.get<ast::LocalRef>(id);
    const auto pointer = in.canonical(ref.info.type);
    return ref.local == 0 && ast::cv_of(pointer) == ast::Cv::const_ && ast::is_pointer(in, pointer) &&
           ast::cv_of(in.canonical(ast::pointee_of(in, pointer))) == ast::Cv::const_ &&
           read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
           in.canonical(read.info.type) == ast::without_cv(pointer) &&
           tree.width(value.id) == (text == opaque ? 4u : 2u) &&
           session.byte_offset(tu, {fn.item, fn.body_offset + stmts.front().at + value.at}) == text.find('!');
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& session) {
        session.set_source(tu, "/c23-negation/check.c", "#include \"check.h\"\n", "check.o", {}, config);
      };
      pl::Session warm;
      open(warm);
      for (const auto& text : {opaque, complete, invalid, opaque}) {
        pl::Session cold;
        open(cold);
        for (auto* session : {&warm, &cold}) {
          session->db().set<pp::FileContent>(pp::path_id(header), text);
          const auto& front = session->get<pl::TuFront>(tu);
          const auto& native = session->get<pl::Tu>({tu});
          if (text == invalid) {
            check(front.has_errors() && front.messages.size() == 1 && !native.object &&
                  front.messages.front().where.ends_with(std::format("check.h:2:{}", text.find("missing") - text.find('\n'))),
                  "an undeclared negation operand clears the previous object and retains its header location");
          } else {
            check(native.object && native.errors.empty() && typed(*session, text),
                  "negation reads one qualified record pointer and returns C int at the written site");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "record completion, invalid negation and restoration agree cold and resident");
      }
    }
  }
}

// #4545. N3096 §§6.3.2.1, 6.3.2.3, 6.5.3.2 and 6.7.10.
void incoming_record_link() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/incoming/slot.h";
  const std::string root = "#include \"slot.h\"\n"
      "int empty(const Source *const *link) { const struct Node *node = *link; return !node; }\n";
  const std::string opaque = "typedef struct Node Source;\n";
  const std::string complete = opaque + "struct Node { int key; };\n";
  const std::string other = "struct Node { int key; }; typedef struct Other { int key; } Source;\n";
  const auto inspect = [](pl::Session& s) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 2 || !tree.is<ast::LocalVar>(locals[1].decl) ||
        (locals[1].flags & ast::local_flag::indeterminate)) return false;
    const auto pointer = in.canonical(locals[1].type);
    if (!ast::is_pointer(in, pointer) || ast::cv_of(pointer) != ast::Cv::none) return false;
    const auto node = in.canonical(ast::pointee_of(in, pointer));
    if (!in.types.is<ast::TClass>(node) || ast::cv_of(node) != ast::Cv::const_) return false;
    const auto slot = in.qualified(pointer, ast::Cv::const_);
    const auto link = ast::pointer_to(in, slot);
    if (in.canonical(locals[0].type) != link) return false;
    const auto init = tree.get<ast::LocalVar>(locals[1].decl).init;
    if (!tree.is<ast::ImplicitConversion>(init.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(init.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != pointer ||
        !tree.is<ast::Unary>(read.operand.id)) return false;
    const auto deref = tree.get<ast::Unary>(read.operand.id);
    if (deref.op != ast::UnaryOp::deref || deref.info.category != ast::ValueCategory::lvalue ||
        in.canonical(deref.info.type) != slot || !tree.is<ast::ImplicitConversion>(deref.operand.id)) return false;
    const auto address = tree.get<ast::ImplicitConversion>(deref.operand.id);
    if (address.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(address.info.type) != link ||
        !tree.is<ast::LocalRef>(address.operand.id) || tree.get<ast::LocalRef>(address.operand.id).local != 0) return false;
    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    unsigned indirect = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op != ir::Op::load) continue;
      const auto input = graph.value(graph.operands_of(n)[1]);
      if (input.param || graph.node(ir::NodeId(input.def)).op != ir::Op::load) continue;
      if (input.type != ir::Ty::of(link) || graph.value(graph.results_of(n).back()).type != ir::Ty::of(pointer))
        return false;
      ++indirect;
    }
    return indirect == 1 && std::ranges::none_of(graph.nodes, [](const auto& n) { return n.op == ir::Op::ptr_member; });
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      for (const auto* text : {&opaque, &complete, &other, &complete, &opaque}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->set_source(tu, "/incoming/load.c", root, "load.o", {}, config);
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &other) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.rfind("*link"), "same layout cannot hide a different link tag");
          } else {
            check(!front.has_errors() && native.object && inspect(*s),
                  "read one incoming pointer, dropping only the slot's const and never reading the referent");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "opaque and complete link initializers match cold after retarget and repair");
      }
    }
  }
  pl::Session s;
  const std::string bad = opaque + "int f(const Source **link) { struct Node *node = *link; return !node; }";
  source(s, "drop.c", bad);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == bad.rfind("*link"), "reject qualifier loss at the dereference");
}

// #4558. N3096 §§6.3.2.3, 6.5.3.2 and 6.5.16.1.
void incoming_record_store() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/incoming/source.h";
  const std::string root = "#include \"source.h\"\n"
      "int put(const struct Node **link, Source *item) { *link = item; return 1; }\n";
  const std::string opaque = "typedef struct Node Source;\n";
  const std::string complete = opaque + "struct Node { int key; };\n";
  const std::string other = "struct Node { int key; }; typedef struct Other { int key; } Source;\n";
  const auto inspect = [](pl::Session& s) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 2 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto item = in.canonical(slots[1].type);
    if (!ast::is_pointer(in, item)) return false;
    const auto record = in.canonical(ast::pointee_of(in, item));
    if (!in.types.is<ast::TClass>(record) || ast::cv_of(record) != ast::Cv::none) return false;
    const auto pointer = ast::pointer_to(in, in.qualified(record, ast::Cv::const_));
    const auto link = ast::pointer_to(in, pointer);
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (in.canonical(slots[0].type) != link || stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id))
      return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
    const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (store.op != ast::AssignOp::assign || store.info.category != ast::ValueCategory::prvalue ||
        in.canonical(store.info.type) != pointer || !tree.is<ast::Unary>(store.lhs.id) ||
        !tree.is<ast::ImplicitConversion>(store.rhs.id)) return false;
    const auto dst = tree.get<ast::Unary>(store.lhs.id);
    const auto src = tree.get<ast::ImplicitConversion>(store.rhs.id);
    const auto read = [&](ast::NodeId id, unsigned index) {
      if (!tree.is<ast::ImplicitConversion>(id)) return false;
      const auto load = tree.get<ast::ImplicitConversion>(id);
      return load.conversion == ast::ConversionKind::lvalue_to_rvalue && tree.is<ast::LocalRef>(load.operand.id) &&
             tree.get<ast::LocalRef>(load.operand.id).local == index;
    };
    if (dst.op != ast::UnaryOp::deref || dst.info.category != ast::ValueCategory::lvalue ||
        in.canonical(dst.info.type) != pointer || !read(dst.operand.id, 0) ||
        src.conversion != ast::ConversionKind::qualification || in.canonical(src.info.type) != pointer ||
        !read(src.operand.id, 1)) return false;

    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    unsigned addresses = 0, writes = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      const auto op = graph.node(n).op;
      if (op != ir::Op::load && op != ir::Op::store) continue;
      if (op == ir::Op::load && graph.value(graph.results_of(n).back()).type == ir::Ty::of(link)) ++addresses;
      const auto args = graph.operands_of(n);
      const auto address = graph.value(args[1]);
      if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::load) continue;
      if (op != ir::Op::store || address.type != ir::Ty::of(link) || graph.value(args.back()).type != ir::Ty::of(pointer))
        return false;
      ++writes;
    }
    return addresses == 1 && writes == 1;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, "/incoming/put.c", root, "put.o", {}, config);
      for (auto text : {&opaque, &complete, &other, &complete, &opaque}) {
        pl::Session cold;
        cold.set_source(tu, "/incoming/put.c", root, "put.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &other)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.rfind("item"), "retargeting to a distinct tag fails at item");
          else
            check(!front.has_errors() && native.object && inspect(*s),
                  "write one qualified pointer without loading the prior contents through link");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "slot writes match cold compilation across completion, retargeting and repair");
      }
    }
  }
  pl::Session s;
  for (const auto rhs : {"item", "0", "nullptr"}) {
    const auto text = opaque + std::format("int set(Source **link, Source *item) {{ *link = {}; return 1; }}", rhs);
    source(s, "put.c", text);
    check(!s.get<pl::TuFront>(tu).has_errors() && s.get<pl::Tu>({tu}).object, text);
  }
  for (const auto& [params, marker] : std::array{
           std::pair{"Source *const *link, Source *item", "="},
           std::pair{"Source **link, const Source *item", "item"}}) {
    const auto text = opaque + std::format("int set({}) {{ *link = item; return 1; }}", params);
    source(s, "put.c", text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(marker), text);
  }
}

// #4497. N3096 §§6.2.1, 6.3.2.1, 6.5.2.3 and 6.7.10.
void record_link_initializers() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/link-init/check.c";
  constexpr auto header = "/link-init/node.h";
  const std::string initial = "struct Node { int value; struct Node *next; };\n";
  const std::string moved = "struct Node { struct Node *next; int value; };\n";
  const std::string renamed = "struct Node { struct Node *prev; int value; };\n";
  const std::string root =
      "#include \"node.h\"\n"
      "int check(struct Node *input) {\n"
      "  struct Node root;\n"
      "  root.next = &root;\n"
      "  struct Node *dot = root.next;\n"
      "  struct Node *arrow = input->next;\n"
      "  struct Node *address = &root;\n"
      "  const struct Node *view = input;\n"
      "  struct Node *empty = nullptr;\n"
      "  return dot == address && arrow == view && empty == 0;\n"
      "}\n";
  const auto inspect = [](pl::Session& session, unsigned ordinal) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 7 || !in.types.is<ast::TClass>(slots[1].type)) return false;
    const auto pointer = ast::pointer_to(in, slots[1].type);
    const auto view = ast::pointer_to(in, in.qualified(slots[1].type, ast::Cv::const_));
    for (ast::u32 i = 2; i < slots.size(); ++i) {
      const auto& slot = slots[i];
      if (!tree.is<ast::LocalVar>(slot.decl) || (slot.flags & ast::local_flag::indeterminate) ||
          slot.type != (i == 5 ? view : pointer)) return false;
      const auto decl = tree.get<ast::LocalVar>(slot.decl);
      if (decl.local != i || decl.init.id == ast::NodeId::none) return false;
      if (i == 4) {
        if (!tree.is<ast::Unary>(decl.init.id)) return false;
        const auto address = tree.get<ast::Unary>(decl.init.id);
        if (address.op != ast::UnaryOp::address_of || address.info.type != pointer ||
            !tree.is<ast::LocalRef>(address.operand.id) || tree.get<ast::LocalRef>(address.operand.id).local != 1)
          return false;
        continue;
      }
      if (!tree.is<ast::ImplicitConversion>(decl.init.id)) return false;
      const auto init = tree.get<ast::ImplicitConversion>(decl.init.id);
      if (init.info.type != slot.type) return false;
      if (i >= 5) {
        const auto kind = i == 5 ? ast::ConversionKind::qualification : ast::ConversionKind::null_pointer;
        if (init.conversion != kind) return false;
        continue;
      }
      if (init.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Member>(init.operand.id))
        return false;
      const auto member = tree.get<ast::Member>(init.operand.id);
      if (member.arrow != (i == 3) || member.field != ordinal || member.info.type != pointer ||
          member.info.category != ast::ValueCategory::lvalue) return false;
    }
    return true;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& s) { s.set_source(tu, file, root, "check.o", {}, config); };
      pl::Session warm;
      open(warm);
      for (const auto* text : {&initial, &moved, &renamed, &initial}) {
        pl::Session cold;
        open(cold);
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &renamed) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("next"),
                  "the first stale link use diagnoses the missing field and removes output");
          } else {
            check(!front.has_errors() && native.object && inspect(*s, text == &initial ? 1 : 0),
                  "typed automatic pointers retain the current link ordinal, address, qualification and null conversions");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "link initialization and repair agree with cold compilation");
      }
    }
  }
  pl::Session session;
  const auto reject = [&](std::string_view body, std::string_view marker, std::string_view diagnostic = {}) {
    const auto text = initial + "struct Peer { int value; }; int f(const struct Node *input) { " +
                      std::string(body) + " return 0; }";
    source(session, "invalid.c", text);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && !session.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(marker) &&
          (diagnostic.empty() || front.messages.front().text == diagnostic), text);
  };
  reject("struct Node *p = input;", "input");
  reject("struct Peer item; struct Node *p = &item;", "&item");
  // Guard against uninitialized reads in this subset. Do not execute them.
  reject("struct Node *self = self;", "self", "unsupported C local initializer");
  reject("struct Node *raw; struct Node *p = raw;", "raw", "unsupported C local initializer");
  const auto unused = initial + "struct Peer { int value; }; int f(const struct Node *input) { "
                                "{ struct Node local; } return 0; }";
  source(session, "invalid.c", unused);
  check(session.get<pl::Tu>({tu}).object.has_value(), "a nested block can own an unused automatic structure");
  // Switch entries that can bypass an initializer remain outside this subset.
  const auto nested = initial + "int f(int n) { switch (n) { case 1: struct Node *p = nullptr; "
                                "case 2: return p == 0; } return 0; }";
  source(session, "nested.c", nested);
  const auto& front = session.get<pl::TuFront>(tu);
  check(front.has_errors() && !session.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == nested.rfind("struct Node"),
        "a bypassable switch declaration is still diagnosed at its type specifier");
}

// #4537. N3096 §§6.2.1, 6.2.3, 6.2.4 and 6.8.5. The loop slot
// shadows an incoming parameter and has three paths out of its scope.
void nested_record_links() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/scan/work.c";
  const std::string types = "struct Entry { int value; }; typedef struct Entry Row;\n";
  const std::string loop = types +
      "int scan(struct Entry *cursor, struct Entry *other, int count) {\n"
      "  while (count) {\n"
      "    Row *cursor = other;\n"
      "    --count;\n"
      "    if (count == 2) continue;\n"
      "    cursor->value = 7;\n"
      "    if (count == 1) break;\n"
      "  }\n"
      "  return cursor->value;\n}\n";
  pl::Session session;
  source(session, file, loop);
  const auto inspect = [&] {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 4 || in.names.spelling(slots[0].name) != "cursor" ||
        in.names.spelling(slots[3].name) != "cursor" || in.canonical(slots[3].type) != in.canonical(slots[0].type) ||
        slots[3].flags & ast::local_flag::indeterminate || !tree.is<ast::LocalVar>(slots[3].decl) ||
        !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto read = [&](ast::NodeId node) {
      if (!tree.is<ast::ImplicitConversion>(node)) return ast::NodeId::none;
      const auto cvt = tree.get<ast::ImplicitConversion>(node);
      return cvt.conversion == ast::ConversionKind::lvalue_to_rvalue ? cvt.operand.id : ast::NodeId::none;
    };
    const auto from = [&](ast::NodeId node, unsigned slot) {
      const auto id = read(node);
      return id != ast::NodeId::none && tree.is<ast::LocalRef>(id) && tree.get<ast::LocalRef>(id).local == slot;
    };
    const auto receiver = [&](ast::NodeId id, unsigned slot) {
      if (id == ast::NodeId::none || !tree.is<ast::Member>(id)) return false;
      const auto member = tree.get<ast::Member>(id);
      return member.arrow && member.field == 0 && from(member.object.id, slot);
    };
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::While>(stmts.front().id) || !tree.is<ast::Return>(stmts.back().id) ||
        !receiver(read(tree.get<ast::Return>(stmts.back().id).value.id), 0)) return false;
    const auto body = tree.get<ast::While>(stmts.front().id).body;
    if (!tree.is<ast::Compound>(body.id)) return false;
    const auto parts = tree.children(tree.get<ast::Compound>(body.id).stmts);
    if (parts.size() != 5 || !tree.is<ast::DeclStmt>(parts[0].id) || !tree.is<ast::ExprStmt>(parts[3].id))
      return false;
    const auto decls = tree.children(tree.get<ast::DeclStmt>(parts[0].id).decls);
    if (decls.size() != 1 || decls[0].id != slots[3].decl ||
        !from(tree.get<ast::LocalVar>(slots[3].decl).init.id, 1)) return false;
    const auto expr = tree.get<ast::ExprStmt>(parts[3].id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (!tree.is<ast::ScalarAssign>(discard.operand.id) ||
        !receiver(tree.get<ast::ScalarAssign>(discard.operand.id).lhs.id, 3)) return false;
    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    // Only the loop-local allocation lies outside the entry block.
    for (ast::u32 i = 0; i < graph.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      if (graph.node(id).op != ir::Op::alloc || std::ranges::contains(graph.nodes_of(ir::BlockId{0}), id)) continue;
      const auto addr = graph.results_of(id).back();
      const auto count = [&](ir::Op op) {
        unsigned n = 0;
        for (ast::u32 j = 0; j < graph.nodes.size(); ++j)
          if (graph.nodes[j].op == op && std::ranges::contains(graph.operands_of(ir::NodeId(j)), addr)) ++n;
        return n;
      };
      return count(ir::Op::store) == 1 && count(ir::Op::obj__begin) == 1 && count(ir::Op::load) == 1 &&
             count(ir::Op::obj__end) == 3 && count(ir::Op::dealloc) == 3;
    }
    return false;
  };
  const auto first = object_bytes(session);
  check(first && inspect(), "continue, break and fallthrough end the inner slot; the final read uses the outer cursor");
  const auto shadow = types + "int bind(struct Entry *input) { { struct Entry *Row = input; "
                              "if (Row == 0) return 0; } Row *p = input; return p->value; }";
  source(session, file, shadow);
  const auto resolves = [&](std::string_view use, std::string_view anchor) {
    const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(shadow.find(use))});
    return site && site->path == file && site->offset == shadow.find(anchor);
  };
  check(object_bytes(session) && resolves("Entry *Row", "Entry {") && resolves("Row *p", "Row;"),
        "the nested declarator binds the tag and leaving its block restores the outer typedef");
  const auto duplicate = types + "int bind(struct Entry *input) { { Row *p = input; struct Entry *p = 0; } return 0; }";
  source(session, file, duplicate);
  const auto& bad = session.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().offset == duplicate.rfind("p = 0") &&
        bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
        bad.messages.front().notes.front().source->first.column == duplicate.find("p = input") - types.size() + 1 &&
        !object_bytes(session), "same-scope duplicates retain the first inner declaration site");
  source(session, file, loop);
  check(first && object_bytes(session) == first && inspect(), "repair restores scope, control-flow cleanup and object");
}

// #4528. N3096 §§6.3.2.1, 6.5.2.3, 6.5.3.2 and 6.5.3.4.
// Only the ordinary pointer contexts decay. Neither & nor sizeof loads the array.
void fixed_array_member_lvalues() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/buffer/use.c";
  constexpr auto header = "/buffer/layout.h";
  const std::string root =
      "#include \"layout.h\"\n"
      "unsigned long extent(struct Buffer *p) { return sizeof(p->items); }\n"
      "int *first(struct Buffer *p) { return p->items; }\n"
      "const int *view(const struct Buffer *p) { return p->items; }\n"
      "int whole(struct Buffer *p) { int (*a)[WIDTH] = &p->items; return 0; }\n"
      "int local(void) { struct Buffer b; int *a = b.items; return a != 0; }\n";
  const std::string initial = "#define WIDTH 3\nstruct Buffer { char prefix[1]; int items[WIDTH]; };\n";
  const std::string moved = "\n#define WIDTH 3\nstruct Buffer { char prefix[9]; int items[WIDTH]; };\n";
  const std::string wider = "#define WIDTH 5\nstruct Buffer { char prefix[9]; int items[WIDTH]; };\n";
  const std::string missing = "#define WIDTH 5\nstruct Buffer { char prefix[9]; int other[WIDTH]; };\n";
  const auto inspect = [&](pl::Session& session, const ast::Target& target, const std::string& text,
                           unsigned width) -> std::optional<ast::Fp128> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (front.has_errors() || unit.front_failed || unit.functions.size() != 5) return std::nullopt;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto field = std::ranges::find_if(front.declared, [&](const auto& decl) {
      return session.byte_offset(tu, decl.second) == text.find("items[");
    });
    if (field == front.declared.end()) return std::nullopt;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto size = [&](unsigned n) { return ast::int_value(in, target, target.size_type, n); };
    auto use = root.find("items");
    for (unsigned i = 0; i != 5; ++i) {
      const auto& fn = unit.functions[i];
      const auto& generated = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body) || !tree.is<ast::Compound>(fn.body.tree))
        return std::nullopt;
      const auto& graph = *generated.body;
      // Decay projects element zero from the address of field one. The
      // whole-array address stops after the first step; sizeof emits neither.
      std::optional<ir::ValueId> field_address;
      bool projected = false;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(node).op == ir::Op::ptr_member) {
          const auto path = graph.imms_of(node);
          const auto operands = graph.operands_of(node);
          const auto results = graph.results_of(node);
          if (path.size() != 3 || path[1] != 1 || operands.size() != 1 || results.size() != 1)
            return std::nullopt;
          if (!field_address) {
            if (path[2] != ir::encode({ir::Step::field, 1})) return std::nullopt;
            field_address = results.front();
          } else {
            if (projected || operands.front() != *field_address || path[2] != ir::encode({ir::Step::elem, 0}))
              return std::nullopt;
            projected = true;
          }
        }
        if (graph.node(node).op == ir::Op::load) {
          const auto address = graph.value(graph.operands_of(node)[1]);
          if (i == 0 || (!address.param && graph.node(ir::NodeId(address.def)).op == ir::Op::ptr_member))
            return std::nullopt;
        }
      }
      const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (statements.empty() || !tree.is<ast::Return>(statements.back().id)) return std::nullopt;
      auto expr = tree.get<ast::Return>(statements.back().id).value;
      auto offset = fn.body_offset + statements.back().at + expr.at;
      if (!i) {
        if (field_address || !tree.is<ast::Literal>(expr.id) || tree.get<ast::Literal>(expr.id).value != size(4 * width))
          return std::nullopt;
        continue;
      }
      if (!field_address || projected != (i != 3)) return std::nullopt;
      use = root.find("items", use + 1);
      const auto element = i == 2 ? ast::with_cv(integer, ast::Cv::const_) : integer;
      const auto array = ast::array_of(in, target, element, size(width));
      if (i >= 3) {
        if (statements.size() != i - 1) return std::nullopt;
        const auto statement = statements[i - 3];
        if (!tree.is<ast::DeclStmt>(statement.id)) return std::nullopt;
        const auto children = tree.children(tree.get<ast::DeclStmt>(statement.id).decls);
        if (children.size() != 1 || !tree.is<ast::LocalVar>(children[0].id)) return std::nullopt;
        expr = tree.get<ast::LocalVar>(children[0].id).init;
        offset = fn.body_offset + statement.at + children[0].at + expr.at;
      }
      if (i == 3) {
        if (!tree.is<ast::Unary>(expr.id)) return std::nullopt;
        const auto address = tree.get<ast::Unary>(expr.id);
        if (address.op != ast::UnaryOp::address_of || address.info.type != ast::pointer_to(in, array)) return std::nullopt;
        expr = address.operand;
      } else {
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return std::nullopt;
        const auto decay = tree.get<ast::ImplicitConversion>(expr.id);
        if (decay.conversion != ast::ConversionKind::array_to_pointer ||
            decay.info.type != ast::pointer_to(in, element)) return std::nullopt;
        expr = decay.operand;
      }
      if (!tree.is<ast::Member>(expr.id) || session.byte_offset(tu, {fn.item, offset + expr.at + 2}) != use)
        return std::nullopt;
      const auto member = tree.get<ast::Member>(expr.id);
      if (member.arrow != (i != 4) || member.field != 1 || member.info.category != ast::ValueCategory::lvalue ||
          in.canonical(member.info.type) != array) return std::nullopt;
      auto base = member.object.id;
      if (member.arrow) {
        if (!tree.is<ast::ImplicitConversion>(base)) return std::nullopt;
        const auto read = tree.get<ast::ImplicitConversion>(base);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue) return std::nullopt;
        base = read.operand.id;
      }
      if (!tree.is<ast::LocalRef>(base) || tree.get<ast::LocalRef>(base).local != 0) return std::nullopt;
    }
    return in.entities.fp(field->first);
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      ast::Fp128 original{};
      bool have_original = false;
      for (auto text : {&initial, &moved, &wider, &missing, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto session : {&warm, &cold}) {
          session->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& native = session->get<pl::Tu>({tu});
          if (text == &missing) {
            const auto& front = session->get<pl::TuFront>(tu);
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("items"),
                  "an unevaluated member still requires lookup after a header edit");
            continue;
          }
          const auto id = inspect(*session, *target, *text, text == &wider ? 5 : 3);
          if (id && !have_original) {
            original = *id;
            have_original = true;
          }
          check(native.object && native.errors.empty() && id && have_original && (*id != original) == (text == &wider),
                "array lvalues retain their base, qualification and source site; only the extent changes field identity");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "member offset and extent edits, failure and repair agree with cold native emission");
      }
    }
  }
  pl::Session forward;
  source(forward, file, initial + "int consume(int *); int send(struct Buffer *p) { return consume(p->items); }");
  const auto forwards = [&] {
    const auto& unit = forward.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1 || !forward.get<pl::Tu>({tu}).object) return false;
    auto& in = forward.interners();
    const auto& tree = in.ast;
    const auto body = unit.functions.front().body.tree;
    if (!tree.is<ast::Compound>(body)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(body).stmts);
    if (statements.size() != 1 || !tree.is<ast::Return>(statements[0].id)) return false;
    const auto value = tree.get<ast::Return>(statements[0].id).value;
    if (!tree.is<ast::Call>(value.id)) return false;
    const auto args = tree.children(tree.get<ast::Call>(value.id).args);
    if (args.size() != 1 || !tree.is<ast::ImplicitConversion>(args[0].id)) return false;
    const auto decay = tree.get<ast::ImplicitConversion>(args[0].id);
    return decay.conversion == ast::ConversionKind::array_to_pointer &&
           decay.info.type == ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_)) &&
           tree.is<ast::Member>(decay.operand.id) && tree.get<ast::Member>(decay.operand.id).field == 1;
  };
  check(forwards(), "a direct int pointer argument receives the first element address of the member array");
  // The uninitialized receiver is a subset guard. Only analyze it, never execute it.
  pl::Session invalid;
  for (const auto body : {"int *bad(const struct Buffer *p) { return p->items; }",
                          "int bad(struct Buffer *p) { int (*a)[4] = &p->items; return 0; }",
                          "int bad(struct Buffer *p) { int **a = &p->items; return 0; }",
                          "int bad(struct Buffer *p) { return p->items(); }",
                          "int bad(struct Buffer *p, struct Buffer *q) { p->items = q->items; return 0; }",
                          "int bad(void) { struct Buffer *p; int (*a)[3] = &p->items; return 0; }"}) {
    source(invalid, file, initial + body);
    check(invalid.get<pl::TuFront>(tu).has_errors() && !invalid.get<pl::Tu>({tu}).object, body);
  }
}

// #4498. N3096 §§6.3.2.1, 6.3.1.8, 6.5.2.3, 6.5.6 and 6.5.8.
// Dot and arrow designate the same field, with a single read per occurrence.
void integer_member_reads() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/sort/compare.c";
  constexpr auto header = "/sort/row.h";
  const std::string initial = "struct Row { int key; unsigned int flags; unsigned long serial; };\n";
  const std::string moved = "struct Row { unsigned int flags; unsigned long serial; int key; };\n";
  const std::string missing = "struct Row { int rank; unsigned int flags; unsigned long serial; };\n";
  const std::string unstable = "struct Row { volatile int key; unsigned int flags; unsigned long serial; };\n";
  const std::string root =
      "#include \"row.h\"\n"
      "int less(const struct Row *a, struct Row *b) { return a->key < b->key; }\n"
      "int total(void) { struct Row item; item.key = 3; struct Row *p = &item; return item.key + p->key; }\n"
      "int wider(struct Row *a) { return a->flags < a->serial; }\n";
  const auto inspect = [&](pl::Session& session, unsigned ordinal) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 3) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
    for (unsigned i = 0; i != 3; ++i) {
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
      auto id = tree.get<ast::Return>(stmts.back().id).value.id;
      if (i != 1) {
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto result = tree.get<ast::ImplicitConversion>(id);
        if (result.conversion != ast::ConversionKind::integral || result.info.type != integer) return false;
        id = result.operand.id;
      }
      if (!tree.is<ast::Binary>(id)) return false;
      const auto op = tree.get<ast::Binary>(id);
      if (op.op != (i == 1 ? ast::BinaryOp::add : ast::BinaryOp::lt) ||
          op.info.type != (i == 1 ? integer : ast::builtin(in, ast::Builtin::bool_))) return false;
      for (bool left : {true, false}) {
        auto value = (left ? op.lhs : op.rhs).id;
        if (i == 2 && left) {
          if (!tree.is<ast::ImplicitConversion>(value)) return false;
          const auto widen = tree.get<ast::ImplicitConversion>(value);
          if (widen.conversion != ast::ConversionKind::integral || widen.info.type != wide) return false;
          value = widen.operand.id;
        }
        if (!tree.is<ast::ImplicitConversion>(value)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(value);
        const auto type = i != 2 ? integer : left ? ast::builtin(in, ast::Builtin::unsigned_int) : wide;
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != type ||
            !tree.is<ast::Member>(read.operand.id)) return false;
        const auto member = tree.get<ast::Member>(read.operand.id);
        if (member.arrow != !(i == 1 && left) || member.info.category != ast::ValueCategory::lvalue ||
            member.info.type != ast::with_cv(type, i == 0 && left ? ast::Cv::const_ : ast::Cv::none) ||
            (i != 2 && member.field != ordinal)) return false;
        if (!member.arrow && !tree.is<ast::LocalRef>(member.object.id)) return false;
      }
      const auto& generated = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      unsigned reads = 0;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(node).op != ir::Op::load) continue;
        const auto address = graph.value(graph.operands_of(node)[1]);
        if (!address.param && graph.node(ir::NodeId(address.def)).op == ir::Op::ptr_member) ++reads;
      }
      if (reads != 2) return false;
    }
    return true;
  };
  // N3096 §6.5.3.4. The operand is unevaluated but still requires semantic
  // analysis. Both #4532 updates and #4547 compound assignments stay unevaluated.
  {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    pl::Session session;
    for (const std::string_view operand : {"p->key", "(p->key)++", "(p->key) += 1"}) {
      const auto source = initial + "int size(struct Row *p) { return sizeof(" + std::string(operand) + "); }";
      session.set_source(tu, file, source, "compare.o", {}, config);
      const auto& front = session.get<pl::TuFront>(tu);
      const auto& native = session.get<pl::Tu>({tu});
      const auto& unit = session.get<pl::TuUnit>(tu);
      check(!front.has_errors() && native.object && unit.functions.size() == 1, source);
      if (unit.functions.size() != 1) continue;
      const auto& ir_fn = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
      check(ir_fn.body && std::ranges::none_of(ir_fn.body->nodes, [](const auto& node) {
        return node.op == ir::Op::load || node.op == ir::Op::ptr_member;
      }), "no sizeof operand evaluates the receiver or accesses its field");
    }
    const std::string call = unstable + "int consume(int); int pass(struct Row *p) { return consume(p->key); }";
    session.set_source(tu, file, call, "compare.o", {}, config);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == call.rfind("key") &&
          front.messages.front().text ==
              "C scalar member read requires a nonvolatile int, unsigned int, unsigned long, short, unsigned short "
              "or complete nonfixed enum field without a bit width" &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
          front.messages.front().notes.front().source->first.line == 1 &&
          front.messages.front().notes.front().source->first.column == unstable.find("key") + 1 &&
          !session.get<pl::Tu>({tu}).object,
          "a direct argument preserves the volatile member diagnostic and declaration note");
  }
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& s) { s.set_source(tu, file, root, "compare.o", {}, config); };
      pl::Session warm;
      open(warm);
      for (const auto* layout : {&initial, &moved, &missing, &unstable, &initial}) {
        pl::Session cold;
        open(cold);
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &missing || layout == &unstable) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("key") &&
                  (layout == &missing || front.messages.front().text ==
                      "C scalar member read requires a nonvolatile int, unsigned int, unsigned long, short, unsigned short "
                      "or complete nonfixed enum field without a bit width"),
                  "the first missing or volatile member is diagnosed at its use");
          } else {
            const auto use = static_cast<ast::u32>(root.rfind("key"));
            const auto site = s->get<pl::DefinitionAt>({tu, pp::path_id(file), use});
            check(!front.has_errors() && native.object && inspect(*s, layout == &initial ? 0 : 2) &&
                  site && site->path == header && site->offset == layout->find("key"),
                  "member reads retain integer conversions, physical sites and the current field ordinal");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "integer field edits and repair produce the same object cold and resident");
      }
    }
  }
}

// #4576. N3096 §§6.2.6.1, 6.3.2.1, 6.5.2.3 and 6.7.2.1.
// Independent entry points read only the payload selected by their caller.
void nested_union_reads() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/payload/shape.h";
  const std::string root = "#include \"shape.h\"\n"
      "int direct(const struct Expr *e) { return e->value.number; }\n"
      "int nested(const struct Expr *e) { return e->value.operands.number; }\n";
  const std::string inner = "struct Pair { char pad; int number; };\n";
  const std::string middle = "union Value { int number; struct Pair operands; };\n";
  const std::string outer = "struct Expr { char tag; union Value value; };\n";
  const auto initial = inner + middle + outer;
  const std::string moved =
      "struct Pair { int number; char pad[9]; };\n"
      "union Value { struct Pair operands; int number; };\n"
      "struct Expr { int a; int b; union Value value; };\n";
  const auto no_outer = inner + middle + "struct Expr { char tag; union Value old; };\n";
  const auto no_middle = inner + "union Value { int number; struct Pair old; };\n" + outer;
  const auto no_inner = "struct Pair { char pad; int old; };\n" + middle + outer;
  const auto inspect = [&](pl::Session& s, const std::string& text) {
    const auto& front = s.get<pl::TuFront>(tu);
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const bool reordered = text == moved;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
      const auto value = tree.get<ast::Return>(stmts.front().id).value;
      if (!tree.is<ast::ImplicitConversion>(value.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(value.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer) return false;
      auto id = read.operand.id;
      const auto step = [&](unsigned ordinal, bool arrow, bool scalar, std::size_t declaration) {
        if (!tree.is<ast::Member>(id)) return false;
        const auto field = tree.get<ast::Member>(id);
        id = field.object.id;
        const auto type = in.canonical(field.info.type);
        return field.arrow == arrow && field.field == ordinal && field.info.category == ast::ValueCategory::lvalue &&
               ast::cv_of(type) == ast::Cv::const_ &&
               (scalar ? type == ast::with_cv(integer, ast::Cv::const_) : in.types.is<ast::TClass>(type)) &&
               std::ranges::any_of(front.declared, [&](const auto& decl) {
                 return decl.first == field.member && s.byte_offset(tu, decl.second) == declaration;
               });
      };
      // The terminal spelling is identical, but the declaring types differ.
      if (i == 0) {
        if (!step(reordered ? 1 : 0, false, true, text.rfind("number;"))) return false;
      } else {
        if (!step(reordered ? 0 : 1, false, true, text.find("number;")) ||
            !step(reordered ? 0 : 1, false, false, text.find("operands;"))) return false;
      }
      if (!step(reordered ? 2 : 1, true, false, text.find("value;")) || !tree.is<ast::ImplicitConversion>(id))
        return false;
      const auto receiver = tree.get<ast::ImplicitConversion>(id);
      if (receiver.conversion != ast::ConversionKind::lvalue_to_rvalue ||
          !tree.is<ast::LocalRef>(receiver.operand.id) || tree.get<ast::LocalRef>(receiver.operand.id).local != 0)
        return false;
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      unsigned reads = 0, scalars = 0;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::load) continue;
        ++reads;
        if (graph.value(graph.results_of(n).back()).type == ir::Ty::of(integer)) ++scalars;
      }
      if (reads != 2 || scalars != 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, "/payload/use.c", root, "use.o", {}, config);
      for (auto layout : {&initial, &moved, &no_outer, &no_middle, &no_inner, &moved, &initial}) {
        pl::Session cold;
        cold.set_source(tu, "/payload/use.c", root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &initial || layout == &moved) {
            check(!front.has_errors() && native.object && inspect(*s, *layout),
                  "const member paths retain separate declarations and load only the receiver and selected int");
          } else {
            const auto at = layout == &no_outer ? root.find("value") :
                            layout == &no_middle ? root.find("operands") : root.rfind("number");
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == at && front.messages.front().text.contains("no such C record member"),
                  "each missing component diagnoses its own identifier in the member path");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "union and payload relocation, lookup failure and repair match cold emission");
      }
    }
  }
  pl::Session s;
  for (auto field : {"volatile int number;", "int number : 4;"}) {
    const auto text = "struct Pair { char pad; " + std::string(field) + " };\n" + middle + outer +
                      "int nested(struct Expr *e) { return e->value.operands.number; }";
    source(s, "payload.c", text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind("number"), text);
  }
}

// #4590. N3096 §§6.2.6.1, 6.5.2.3 and 6.5.16.1. Assign only the
// selected scalar. In particular, the second link must not clear the first.
void nested_payload_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/payload-store/expr.h";
  constexpr auto file = "/payload-store/build.c";
  const std::string root = "#include \"expr.h\"\n"
      "int build(void) { struct Expr x, y, sum;\n"
      "  sum.value.operands.left = &x; sum.value.operands.right = &y;\n"
      "  sum.value.number = -2; return 0; }\n"
      "int replace(struct Expr *p) { p->value.number = 7; return 0; }\n";
  const std::string pair = "struct Expr; struct Pair { struct Expr *left; struct Expr *right; };\n";
  const std::string outer = "struct Expr { int tag; union Value value; };\n";
  const auto initial = pair + "union Value { int number; struct Pair operands; };\n" + outer;
  const std::string moved = "struct Expr; struct Pair { struct Expr *right; struct Expr *left; };\n"
      "union Value { struct Pair operands; int number; };\n"
      "struct Expr { char pad[17]; int tag; union Value value; };\n";
  const auto missing = pair + "union Value { int number; struct Pair other; };\n" + outer;
  const auto locked = pair + "union Value { int number; const struct Pair operands; };\n" + outer;
  const auto inspect = [&](pl::Session& s, const std::string& text, bool cpp) {
    const auto& front = s.get<pl::TuFront>(tu);
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const bool reordered = text == moved;
    for (unsigned i = 0; i != 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      unsigned stores = 0;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(n).op;
        if (op != ir::Op::load && op != ir::Op::store) continue;
        const auto address = graph.value(graph.operands_of(n)[1]);
        if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::ptr_member) continue;
        if (op != ir::Op::store) return false;
        ++stores;
      }
      if (stores != (i ? 1u : 3u) ||
          (!cpp && std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) != (i ? 1 : 0)))
        return false;
      if (cpp) continue;
      const auto locals = in.seqs.elements(fn.body.locals);
      if (!tree.is<ast::Compound>(fn.body.tree) || locals.size() != (i ? 1u : 3u)) return false;
      unsigned index = 0;
      for (auto stmt : tree.children(tree.get<ast::Compound>(fn.body.tree).stmts)) {
        if (!tree.is<ast::ExprStmt>(stmt.id)) continue;
        const auto expr = tree.get<ast::ExprStmt>(stmt.id).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
          return false;
        const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
        const bool link = !i && index < 2;
        const auto type = link ? ast::pointer_to(in, locals[2].type) : ast::builtin(in, ast::Builtin::int_);
        if (store.op != ast::AssignOp::assign || store.info.category != ast::ValueCategory::prvalue ||
            in.canonical(store.info.type) != type || !tree.is<ast::Member>(store.lhs.id) ||
            in.canonical(tree.get<ast::Member>(store.lhs.id).info.type) != type) return false;
        auto id = store.lhs.id;
        const auto step = [&](std::string_view spelling, unsigned ordinal, bool arrow) {
          if (!tree.is<ast::Member>(id)) return false;
          const auto field = tree.get<ast::Member>(id);
          id = field.object.id;
          return field.arrow == arrow && field.field == ordinal && field.info.category == ast::ValueCategory::lvalue &&
                 std::ranges::any_of(front.declared, [&](const auto& decl) {
                   return decl.first == field.member && s.byte_offset(tu, decl.second) == text.find(spelling);
                 });
        };
        if (link) {
          if (!step(index ? "right;" : "left;", reordered ? 1 - index : index, false) ||
              !step("operands;", reordered ? 0 : 1, false) || !tree.is<ast::Unary>(store.rhs.id)) return false;
          const auto address = tree.get<ast::Unary>(store.rhs.id);
          if (address.op != ast::UnaryOp::address_of || !tree.is<ast::LocalRef>(address.operand.id) ||
              tree.get<ast::LocalRef>(address.operand.id).local != index) return false;
        } else if (!step("number;", reordered ? 1 : 0, false)) return false;
        if (!step("value;", reordered ? 2 : 1, i != 0)) return false;
        ++index;
      }
      if (index != stores) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "build.o", {}, config);
      for (auto text : {&initial, &moved, &missing, &locked, &moved, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "build.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &initial || text == &moved)
            check(!front.has_errors() && native.object && inspect(*s, *text, false),
                  "qualified nested designators address each leaf without reading intermediate aggregates");
          else
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find(text == &missing ? "operands" : "left"),
                  "unknown intermediate and readonly payload point to the invalid component");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "nested payload edits and repair agree with cold output");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/payload-store/build.cpp", root, "build.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), initial);
      check(inspect(cpp, initial, true), "C++ trivial union assignments also target the selected scalar fields");
    }
  }
  pl::Session s;
  for (auto field : {"volatile int left;", "int left : 3;"}) {
    const auto text = "struct Pair { " + std::string(field) + " }; union Value { struct Pair operands; };\n" + outer +
                      "int f(struct Expr *p) { p->value.operands.left = 0; return 0; }";
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind("left"), text);
  }
}

// #4581. N3096 §§6.3.2.1, 6.3.2.3 and 6.5.2.2–3.
// The caller supplies an expression with the operands member active.
void nested_link_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/nested/expr.h";
  constexpr auto file = "/nested/visit.c";
  const std::string root = "#include \"expr.h\"\nint visit(struct Expr *);\n"
      "int run(const struct Expr *p) { return visit(p->value.operands.left); }\n";
  const std::string prefix = "struct Expr; struct Pair { ";
  const std::string suffix = " }; union Value { int number; struct Pair operands; };\n"
                             "struct Expr { int tag; union Value value; };\n";
  const auto initial = prefix + "struct Expr *left; struct Expr *right;" + suffix;
  const auto moved = prefix + "struct Expr *right; struct Expr *left;" + suffix;
  const auto other = "struct Peer; " + prefix + "struct Peer *left;" + suffix;
  const auto frozen = prefix + "const struct Expr *left;" + suffix;
  const auto missing = [&] {
    auto text = moved;
    text.replace(text.find("operands"), 8, "children");
    return text;
  }();
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto visit = std::ranges::find(unit.entities, std::string_view("visit"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 1 || visit == unit.entities.end()) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 1 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto record = ast::pointee_of(in, locals.front().type);
    const auto pointer = ast::pointer_to(in, ast::without_cv(record));
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::Call>(result.id)) return false;
    const auto call = tree.get<ast::Call>(result.id);
    const auto args = tree.children(call.args);
    if (call.function != visit->id || args.size() != 1 || !tree.is<ast::ImplicitConversion>(args[0].id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(args[0].id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != pointer) return false;
    const auto& front = s.get<pl::TuFront>(tu);
    auto id = read.operand.id;
    constexpr std::array fields{"left;", "operands;", "value;"};
    for (unsigned i = 0; i < fields.size(); ++i) {
      if (!tree.is<ast::Member>(id)) return false;
      const auto member = tree.get<ast::Member>(id);
      const auto type = in.canonical(member.info.type);
      if (member.arrow != (i == 2) || member.field != (i == 0 && layout == initial ? 0u : 1u) ||
          member.info.category != ast::ValueCategory::lvalue || ast::cv_of(type) != ast::Cv::const_ ||
          (i == 0 ? type != ast::with_cv(pointer, ast::Cv::const_) : !in.types.is<ast::TClass>(type)) ||
          !std::ranges::any_of(front.declared, [&](const auto& decl) {
            return decl.first == member.member && s.byte_offset(tu, decl.second) == layout.find(fields[i]);
          })) return false;
      id = member.object.id;
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    // Only the receiver and selected pointer are loaded, never either aggregate.
    if (std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) != 2) return false;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op != ir::Op::call) continue;
      const auto inputs = graph.operands_of(n);
      if (inputs.size() != 2) return false;
      const auto arg = graph.value(inputs[1]);
      if (arg.param || arg.type != ir::Ty::of(pointer) || graph.node(ir::NodeId(arg.def)).op != ir::Op::load)
        return false;
      const auto address = graph.value(graph.operands_of(ir::NodeId(arg.def))[1]);
      return !address.param && graph.node(ir::NodeId(address.def)).op == ir::Op::ptr_member;
    }
    return false;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "visit.o", {}, config);
      std::string mismatch;
      for (auto layout : {&initial, &moved, &other, &frozen, &missing, &moved, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "visit.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &initial || layout == &moved) {
            check(!front.has_errors() && native.object && inspect(*s, *layout),
                  "one nested link load supplies the direct argument through a const receiver");
          } else {
            const auto at = root.find(layout == &missing ? "operands" : "p->");
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == at &&
                  (layout != &missing || front.messages.front().text.contains("no such C record member")),
                  "argument mismatches and unresolved intermediate names retain separate source anchors");
            if (!front.messages.empty()) {
              const auto& message = front.messages.front().text;
              if (layout == &other) mismatch = message;
              if (layout == &frozen)
                check(!mismatch.empty() && !message.empty() && mismatch != message,
                      "loss of pointee const is distinct from incompatible structure tags");
            }
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "nested argument layout, qualification and lookup edits recover to cold output");
      }
    }
  }
  pl::Session s;
  source(s, file, initial + "int walk(const struct Expr *p) { if (!p) return 0; "
                            "return walk(p->value.operands.right); }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "a recursive nested argument may add pointee const");
  source(s, file, prefix + "struct Expr *volatile left;" + suffix +
      "int visit(struct Expr *); int f(struct Expr *p) { return visit(p->value.operands.left); }");
  check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object,
        "a volatile link cannot be silently forwarded as an ordinary load");
}

// #4675. N3096 §§6.3.1.1, 6.3.1.3, 6.7.2.2 and 6.7.10.
// The range edit changes how the same stored bits compare against an int.
void automatic_enum_objects() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/enum-local/use.c";
  constexpr auto header = "/enum-local/status.h";
  const std::string root = "#include \"status.h\"\n"
      "Status initial(void) { Status current = Ready; return current; }\n"
      "int below(int n, int limit) { Status current = n; return current < limit; }\n";
  const std::string negative = "typedef enum { Low = -1, Ready = 4 } Status;\n";
  const std::string positive = "typedef enum { Low = 0, Ready = 4 } Status;\n";
  const std::string renamed = "typedef enum { Low = 0, Waiting = 4 } Status;\n";
  const auto inspect = [](pl::Session& s, bool is_signed) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto& front = s.get<pl::TuFront>(tu);
    if (unit.front_failed || unit.functions.size() != 2 || front.shapes.enums.size() != 1) return false;
    auto& in = s.interners();
    const auto type = ast::builtin(in, is_signed ? ast::Builtin::int_ : ast::Builtin::unsigned_int);
    if (front.shapes.enums.front().underlying != type) return false;
    const auto& fn = unit.functions.back();
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 3 || !in.types.is<ast::TEnum>(in.canonical(slots.back().type))) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto cmp = std::ranges::find(graph.nodes, ir::Op::icmp, &ir::Node::op);
    if (cmp == graph.nodes.end()) return false;
    const auto id = ir::NodeId(cmp - graph.nodes.begin());
    const auto args = graph.operands_of(id);
    const auto pred = graph.imms_of(id);
    return args.size() == 2 && graph.value(args[0]).type == ir::Ty::of(type) &&
           graph.value(args[1]).type == ir::Ty::of(type) && pred.size() == 1 &&
           pred.front() == std::to_underlying(is_signed ? ir::Pred::slt : ir::Pred::ult);
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&negative, &positive, &renamed, &positive, &negative}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &renamed)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("Ready"), "removed enumerator at the local initializer");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &negative),
                  "a nominal enum local compares using the current compatible integer type");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "enum range edits, initializer failure and repair agree with cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      const std::string cpp_enum = "enum Status { Low = -1, Ready = 4 };\n";
      cpp.set_source(tu, "status.cpp", cpp_enum +
          "Status initial() { Status current = Ready; return current; }\n"
          "int below(int limit) { Status current = Low; return current < limit; }\n", "status.o", {}, config);
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ initializes the same local from its enumerators");
      cpp.set_source(tu, "status.cpp", cpp_enum + "int f(int n) { Status current = n; return current; }",
                     "status.o", {}, config);
      check(cpp.get<pl::TuFront>(tu).has_errors() && !cpp.get<pl::Tu>({tu}).object,
            "C++ still requires an explicit conversion from int to enum");
    }
  }
}

// #4678. N3096 §§6.3.1.3, 6.5.15, 6.5.16.1 and 6.7.2.2.
// Select an int first, convert once to Result and then read the same local.
void automatic_enum_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/enum-assign/use.c";
  constexpr auto header = "/enum-assign/result.h";
  const std::string root = "#include \"result.h\"\n"
      "int below(int flags, int limit) { Result state = OK; state = (flags & 1) ? MORE : BAD; return state < limit; }\n"
      "Result shadow(int MORE) { Result state = OK; state = MORE; return state; }\n";
  const std::string negative = "typedef enum { OK, MORE = 2, BAD = -3 } Result;\n";
  const std::string positive = "\ntypedef enum { OK, MORE = 2, BAD = 7 } Result;\n";
  const std::string missing = "\ntypedef enum { OK, WAIT = 2, BAD = 7 } Result;\n";
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto common = layout == negative ? integer : ast::builtin(in, ast::Builtin::unsigned_int);
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 3 - i || !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto type = in.canonical(slots.back().type);
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (!in.types.is<ast::TEnum>(type) || stmts.size() != 3 || !tree.is<ast::ExprStmt>(stmts[1].id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmts[1].id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
      if (store.op != ast::AssignOp::assign || store.info.category != ast::ValueCategory::prvalue ||
          in.canonical(store.info.type) != type || in.canonical(store.computation) != type ||
          !tree.is<ast::LocalRef>(store.lhs.id) || !tree.is<ast::ImplicitConversion>(store.rhs.id)) return false;
      const auto lhs = tree.get<ast::LocalRef>(store.lhs.id);
      const auto cast = tree.get<ast::ImplicitConversion>(store.rhs.id);
      const auto at = fn.body_offset + stmts[1].at + expr.at + discard.operand.at;
      if (lhs.local != 2 - i || lhs.info.category != ast::ValueCategory::lvalue || in.canonical(lhs.info.type) != type ||
          cast.conversion != ast::ConversionKind::integral || in.canonical(cast.info.type) != type ||
          s.byte_offset(tu, {fn.item, at + store.lhs.at}) != root.find(i ? "state = MORE" : "state = (")) return false;
      if (!i) {
        if (!tree.is<ast::Conditional>(cast.operand.id)) return false;
        const auto choice = tree.get<ast::Conditional>(cast.operand.id);
        if (choice.info.type != integer || !tree.is<ast::Literal>(choice.then_.id) ||
            !tree.is<ast::Literal>(choice.else_.id) ||
            tree.get<ast::Literal>(choice.then_.id).value != ast::int_value(in, target, integer, 2) ||
            tree.get<ast::Literal>(choice.else_.id).value != ast::int_value(in, target, integer, layout == negative ? -3 : 7))
          return false;
        for (auto name : {"MORE", "BAD"}) {
          const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find(name))});
          if (!site || site->path != header || site->offset != layout.find(name)) return false;
        }
      } else {
        if (!tree.is<ast::ImplicitConversion>(cast.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
            !tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;
      }
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      std::vector<ir::ValueId> writes;
      bool compared = false;
      for (ast::u32 n = 0; n < graph.nodes.size(); ++n) {
        const auto id = ir::NodeId(n);
        const auto args = graph.operands_of(id);
        if (graph.node(id).op == ir::Op::store && graph.value(args.back()).type == ir::Ty::of(type))
          writes.push_back(args[1]);
        if (graph.node(id).op != ir::Op::icmp || args.size() != 2) continue;
        const auto pred = graph.imms_of(id);
        if (pred.size() == 1 && pred.front() == std::to_underlying(layout == negative ? ir::Pred::slt : ir::Pred::ult))
          compared = graph.value(args[0]).type == ir::Ty::of(common) && graph.value(args[1]).type == ir::Ty::of(common);
      }
      if (writes.size() != 2 || writes[0] != writes[1] || (!i && !compared)) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&negative, &positive, &missing, &positive, &negative}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("MORE"), "removed enumerator in the conditional arm");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, *layout),
                  "conditional and shadowing parameter write the nominal local with its current promotion");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "enum store edits and repair agree with cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      const std::string prefix = "enum Result { OK, MORE = 2, BAD = -3 }; int f(int n) { Result state = OK; ";
      cpp.set_source(tu, "store.cpp", prefix + "state = n ? MORE : BAD; return state; }", "store.o", {}, config);
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ accepts a conditional of the same enum type");
      cpp.set_source(tu, "store.cpp", prefix + "state = n; return state; }", "store.o", {}, config);
      check(cpp.get<pl::TuFront>(tu).has_errors() && !cpp.get<pl::Tu>({tu}).object,
            "C++ rejects implicit assignment of an int to the enum");
    }
  }
  pl::Session s;
  for (const auto& [body, site] : std::array{
           std::pair{"int f(void) { const Result state = OK; state = MORE; return 0; }", "state = MORE"},
           std::pair{"int f(void) { volatile Result state = OK; state = MORE; return 0; }", "volatile"},
           std::pair{"int f(void) { Result state = OK; state += 1; return 0; }", "state +="},
           std::pair{"int f(int *p) { Result state = OK; state = p; return 0; }", "p;"}}) {
    const auto text = negative + body;
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(site), text);
  }
}

// #4705. N3096 §§6.2.4, 6.3.2.1, 6.5.16.1, 6.7.2.2 and 6.7.10.
void uninitialized_enum_declarations() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/enum-decl/use.c";
  constexpr auto header = "/enum-decl/state.h";
  const std::string include = "#include \"state.h\"\n";
  const auto root = include +
      "State forward(int i) { State result; result = i; return result; }\n"
      "int below(int limit) { State value; value = Low; return value < limit; }\n";
  const std::string negative = "typedef enum { Low = -5, High = 4 } State;\n";
  const std::string positive = "\ntypedef enum { Low = 2, High = 4 } State;\n";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const ast::Target& target, bool is_signed) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto common = is_signed ? integer : ast::builtin(in, ast::Builtin::unsigned_int);
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || !tree.is<ast::LocalVar>(slots[1].decl) ||
          !(slots[1].flags & ast::local_flag::indeterminate) ||
          tree.get<ast::LocalVar>(slots[1].decl).init.id != ast::NodeId::none ||
          !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto type = in.canonical(slots[1].type);
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (!in.types.is<ast::TEnum>(type) || stmts.size() != 3 || !tree.is<ast::ExprStmt>(stmts[1].id) ||
          !tree.is<ast::Return>(stmts[2].id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmts[1].id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
      const auto at = fn.body_offset + stmts[1].at + expr.at + discard.operand.at;
      if (store.op != ast::AssignOp::assign || in.canonical(store.info.type) != type ||
          !tree.is<ast::LocalRef>(store.lhs.id) || tree.get<ast::LocalRef>(store.lhs.id).local != 1 ||
          !tree.is<ast::ImplicitConversion>(store.rhs.id) ||
          s.byte_offset(tu, {fn.item, at + store.lhs.at}) != root.find(i ? "value =" : "result =")) return false;
      const auto cast = tree.get<ast::ImplicitConversion>(store.rhs.id);
      if (cast.conversion != ast::ConversionKind::integral || in.canonical(cast.info.type) != type) return false;
      if (i) {
        if (!tree.is<ast::Literal>(cast.operand.id) ||
            tree.get<ast::Literal>(cast.operand.id).value != ast::int_value(in, target, integer, is_signed ? -5 : 2))
          return false;
      } else {
        const auto result = tree.get<ast::Return>(stmts[2].id).value;
        if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
        const auto convert = tree.get<ast::ImplicitConversion>(result.id);
        if (convert.conversion != ast::ConversionKind::integral || in.canonical(convert.info.type) != type ||
            !tree.is<ast::ImplicitConversion>(convert.operand.id)) return false;
        const auto promote = tree.get<ast::ImplicitConversion>(convert.operand.id);
        if (promote.conversion != ast::ConversionKind::integral || promote.info.type != common ||
            !tree.is<ast::ImplicitConversion>(promote.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(promote.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != type ||
            !tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 1) return false;
      }

      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      std::optional<ir::ValueId> address;
      std::vector<ir::Op> uses;
      bool compared = false;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(node).op;
        const auto args = graph.operands_of(node);
        const auto imms = graph.imms_of(node);
        if (op == ir::Op::alloc && !imms.empty() && imms.front() == std::to_underlying(type)) {
          if (address || imms.size() < 3 || imms[1] != std::to_underlying(ir::Storage::automatic) ||
              (imms[2] & 0xffu) != std::to_underlying(ir::Init::indeterminate)) return false;
          address = graph.results_of(node).back();
        }
        if (address && std::ranges::contains(args, *address)) {
          uses.push_back(op);
          if (op == ir::Op::store && graph.value(args.back()).type != ir::Ty::of(type)) return false;
          if (op == ir::Op::load && graph.value(graph.results_of(node).back()).type != ir::Ty::of(type)) return false;
        }
        if (op == ir::Op::icmp && args.size() == 2 && imms.size() == 1)
          compared = imms.front() == std::to_underlying(is_signed ? ir::Pred::slt : ir::Pred::ult) &&
              graph.value(args.front()).type == ir::Ty::of(common);
      }
      if (uses != std::vector{ir::Op::obj__begin, ir::Op::store, ir::Op::load, ir::Op::obj__end, ir::Op::dealloc} ||
          (i && !compared)) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty())
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.rfind(error), text);
          else if (text == root)
            check(object(*s) && inspect(*s, *target, layout == negative), layout);
          else
            check(object(*s).has_value(), text);
        }
        check(object(warm) == object(fresh), "enum declaration edits agree cold and resident");
      };
      verify(root, negative);
      const auto before = object(warm);
      verify(root, positive);
      check(before && object(warm) != before, "changing the enum range changes the stored constant and comparison");
      verify(root, "typedef enum { Other = 2, High = 4 } State;\n", "Low");
      verify(include + "int f(int State) { State result; result = Low; return result; }", negative, "result; result = Low");
      verify(include + "int f(int i) { const State result; result = i; return result; }", negative, "result =");
      verify(include + "int f(int i) { State result; result = i; { State result; result = Low; "
             "i = result; } return result < i; }", negative);
      verify(root, negative);
      check(before && object(warm) == before, "repair restores the signed enum and its single assignment");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      const std::string start = "enum State { Low = -5, High = 4 }; State f(int i) { State result; result = ";
      cpp.set_source(tu, "step.cpp", start + "Low; return result; }", "step.o", {}, config);
      check(object(cpp).has_value(), "C++ can assign an enumerator after declaring the object");
      cpp.set_source(tu, "step.cpp", start + "i; return result; }", "step.o", {}, config);
      check(cpp.get<pl::TuFront>(tu).has_errors() && !object(cpp), "C++ preserves the int-to-enum restriction");
    }
  }
}

// #4712. N3096 §§6.2.7, 6.5.2.2, 6.5.16.1 and 6.7.2.2.
void enum_call_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/enum-call-store/use.c";
  constexpr auto header = "/enum-call-store/status.h";
  const std::string types = "typedef enum { Failed = -3, Done = 7 } Status;\n";
  const auto decl = types + "Status simple(int);\n";
  const auto aliases = types + "typedef Status Reply; typedef int Code;\n"
      "Reply simple(Code);\nStatus simple(int);\n";
  const auto mixed = decl + "Status simple(Status);\n";
  const auto distinct = types + "typedef enum { OtherLow = -3, OtherHigh = 7 } Other;\nOther simple(int);\n";
  const auto alternate = decl + "Status next(int);\n";
  const std::string include = "#include \"status.h\"\n";
  const auto root = include + "int probe(int n) { Status s; s = simple(n); return s; }";
  const auto edited = include + "int probe(int n) { Status s; s = next(n); return s; }";
  const auto hidden = include + "int probe(int simple) { Status s; s = simple(1); return s; }";
  const auto frozen = include + "int probe(int n) { const Status s = Done; s = simple(n); return s; }";
  const auto trailing = include + "int probe(int n) { Status s; s = simple(n) + 1; return s; }";
  const auto nested = include + "int probe(int n) { Status s = Done; { Status s; s = simple(n); } return s; }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& text, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const std::string_view name = text == edited ? "next" : "simple";
    const auto callee = std::ranges::find(unit.entities, name, &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 1 || callee == unit.entities.end()) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 2 || !(slots[1].flags & ast::local_flag::indeterminate) ||
        !tree.is<ast::Compound>(fn.body.tree) || !in.types.is<ast::TFunction>(in.canonical(callee->type))) return false;
    const auto prototype = in.types.get<ast::TFunction>(in.canonical(callee->type));
    const auto nominal = in.canonical(prototype.ret);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto params = in.seqs.elements(prototype.params);
    if (!in.types.is<ast::TEnum>(nominal) || nominal != in.canonical(slots[1].type) ||
        prototype.linkage != ast::LangLinkage::c || prototype.variadic ||
        params.size() != 1 || in.canonical(params.front()) != integer) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 3 || !tree.is<ast::ExprStmt>(stmts[1].id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts[1].id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (store.op != ast::AssignOp::assign || in.canonical(store.info.type) != nominal ||
        in.canonical(store.computation) != nominal || !tree.is<ast::LocalRef>(store.lhs.id) ||
        tree.get<ast::LocalRef>(store.lhs.id).local != 1 || !tree.is<ast::Call>(store.rhs.id)) return false;
    const auto call = tree.get<ast::Call>(store.rhs.id);
    const auto args = tree.children(call.args);
    if (call.function != callee->id || in.canonical(call.info.type) != nominal ||
        call.info.category != ast::ValueCategory::prvalue || args.size() != 1 ||
        !tree.is<ast::ImplicitConversion>(args.front().id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(args.front().id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
        !tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;
    const auto base = fn.body_offset + stmts[1].at + expr.at + discard.operand.at;
    const auto at = [&](ast::u32 delta) { return s.byte_offset(tu, {fn.item, base + delta}); };
    const auto use = text.find(name);
    const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
    if (!site || site->path != header || site->offset != layout.find(name) ||
        at(store.lhs.at) != text.find("s =") || at(store.rhs.at) != use ||
        at(store.rhs.at + args.front().at) != text.find("n)", use) ||
        at(store.rhs.at + tree.width(store.rhs.id) - 1) != text.find(')', use)) return false;

    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    if (std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
    const auto id = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
    const auto inputs = graph.operands_of(id);
    const auto results = graph.results_of(id);
    if (inputs.size() != 2 || results.size() != 2 || graph.imms_of(id).empty() ||
        graph.imms_of(id).front() != std::to_underlying(callee->id) ||
        graph.value(inputs.back()).type != ir::Ty::of(integer) ||
        graph.value(results.back()).type != ir::Ty::of(nominal)) return false;
    std::optional<ir::ValueId> address;
    unsigned reads = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      const auto op = graph.node(node).op;
      const auto operands = graph.operands_of(node);
      if (op == ir::Op::store && graph.value(operands.back()).type == ir::Ty::of(nominal)) {
        if (address || operands.back() != results.back()) return false;
        address = operands[1];
      }
      if (op == ir::Op::load && graph.value(graph.results_of(node).back()).type == ir::Ty::of(nominal)) {
        if (!address || operands.back() != *address) return false;
        ++reads;
      }
    }
    return reads == 1;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty()) {
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.rfind(error), text);
            if (layout == mixed && !front.messages.empty()) {
              const auto& diagnostic = front.messages.front();
              check(diagnostic.text == "C enum call requires identical adjusted prototypes" &&
                    diagnostic.notes.size() == 1 && diagnostic.notes.front().source &&
                    diagnostic.notes.front().source->file == header &&
                    diagnostic.notes.front().source->first.line == 3 &&
                    diagnostic.notes.front().source->first.column == 8, "the conflicting declaration is identified");
            }
          } else if (text == nested)
            check(object(*s).has_value(), text);
          else
            check(object(*s) && inspect(*s, text, layout), layout);
        }
        check(object(warm) == object(cold), "enum call stores agree cold and resident across declaration edits");
      };
      verify(root, decl);
      const auto before = object(warm);
      verify(root, aliases);
      verify(edited, alternate);
      check(before && before != object(warm), "the store receives the result from the edited provider");
      verify(nested, decl);
      verify(root, mixed, "simple");
      verify(root, distinct, "simple");
      verify(root, "typedef enum { Failed = 3, Done = 7 } Status; Status simple(int);", "simple");
      verify(hidden, decl, "simple");
      verify(frozen, decl, "s =");
      verify(trailing, decl, "+ 1");
      verify(root, decl);
      check(before && before == object(warm), "repair restores the nominal result, store and read");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), decl);
      cpp.set_source(tu, "/enum-call-store/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ accepts a call returning the same enum type as the destination");
    }
  }
}

// #4718. N3096 §§6.3.1.3, 6.5.2.2, 6.5.4 and 6.7.2.2.
void explicit_enum_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/enum-actual/use.c";
  constexpr auto header = "/enum-actual/api.h";
  const std::string types =
      "typedef enum { Stop = 0, Go = 2 } Action;\n"
      "typedef enum { Error = -1, OK = 1 } Result;\n";
  const std::string calls = "void send(Action); Result submit(Action);\n";
  const auto first = types + calls;
  const auto aliases = types + "typedef Action Command;\nvoid send(Command); Result submit(Command);\n" + calls;
  const auto wrong = types + "typedef enum { Idle = 0, Run = 2 } Other;\nvoid send(Other); Result submit(Action);";
  const std::string include = "#include \"api.h\"\n";
  const auto root = include +
      "void forward(int x) { send((Action)x); }\n"
      "int checked(int x) { Result r; r = submit((Action)x); return r; }\n";
  const auto hidden = include + "void forward(int x, int Action) { send((Action)x); }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto& shapes = s.get<pl::TuFront>(tu).shapes.enums;
    const auto compatible = [&](ast::QualType type, ast::Builtin kind) {
      return in.types.is<ast::TEnum>(type) && std::ranges::any_of(shapes, [&](const auto& shape) {
        return shape.entity == in.types.get<ast::TEnum>(type).entity && shape.underlying == ast::builtin(in, kind);
      });
    };
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const std::string_view name = i ? "submit" : "send";
      const auto callee = std::ranges::find(unit.entities, name, &pl::Entity::name);
      if (callee == unit.entities.end() || !tree.is<ast::Compound>(fn.body.tree) ||
          !in.types.is<ast::TFunction>(in.canonical(callee->type))) return false;
      const auto prototype = in.types.get<ast::TFunction>(in.canonical(callee->type));
      const auto params = in.seqs.elements(prototype.params);
      if (params.size() != 1 || prototype.linkage != ast::LangLinkage::c || prototype.variadic) return false;
      const auto action = in.canonical(params.front());
      const auto result = in.canonical(prototype.ret);
      if (!compatible(action, ast::Builtin::unsigned_int) ||
          (i ? !compatible(result, ast::Builtin::int_) : result != ast::builtin(in, ast::Builtin::void_))) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != (i ? 3u : 1u) || !tree.is<ast::ExprStmt>(stmts[i].id)) return false;
      auto expr = tree.get<ast::ExprStmt>(stmts[i].id).expr;
      auto base = fn.body_offset + stmts[i].at + expr.at;
      if (i) {
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (!tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
        const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
        if (in.canonical(store.info.type) != result) return false;
        expr = store.rhs;
        base += discard.operand.at + expr.at;
      }
      if (!tree.is<ast::Call>(expr.id)) return false;
      const auto call = tree.get<ast::Call>(expr.id);
      const auto args = tree.children(call.args);
      if (call.function != callee->id || in.canonical(call.info.type) != result || args.size() != 1 ||
          !tree.is<ast::ImplicitConversion>(args.front().id)) return false;
      const auto cast = tree.get<ast::ImplicitConversion>(args.front().id);
      const auto written = root.find("(Action)", root.find(name));
      const auto at = base + args.front().at;
      if (cast.conversion != ast::ConversionKind::integral || in.canonical(cast.info.type) != action ||
          cast.operand.at != 3 || tree.width(args.front().id) != 4 || !tree.is<ast::ImplicitConversion>(cast.operand.id) ||
          s.byte_offset(tu, {fn.item, at}) != written ||
          s.byte_offset(tu, {fn.item, at + cast.operand.at}) != written + 8) return false;
      const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
          !tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;
      const auto use = static_cast<ast::u32>(root.find(name));
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), use});
      if (!site || site->path != header || site->offset != layout.find(name)) return false;
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
      const auto id = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
      const auto inputs = graph.operands_of(id);
      const auto outputs = graph.results_of(id);
      if (inputs.size() != 2 || outputs.size() != 1 + i || graph.imms_of(id).empty() ||
          graph.imms_of(id).front() != std::to_underlying(callee->id) ||
          (i && graph.value(outputs.back()).type != ir::Ty::of(result))) return false;
      const auto arg = graph.value(inputs.back());
      if (arg.type != ir::Ty::of(action) || arg.param || graph.node(ir::NodeId(arg.def)).op != ir::Op::iconv)
        return false;
      const auto x = graph.value(graph.operands_of(ir::NodeId(arg.def)).front());
      if (x.param || x.type != ir::Ty::of(integer) || graph.node(ir::NodeId(x.def)).op != ir::Op::load) return false;
      if (i && std::ranges::count_if(graph.nodes_of(ir::BlockId{0}), [&](auto node) {
        return graph.node(node).op == ir::Op::store && graph.operands_of(node).back() == outputs.back();
      }) != 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, bool reject = false) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (reject)
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.find("(Action)") + 1, text);
          else
            check(object(*s) && inspect(*s, layout), layout);
        }
        check(object(warm) == object(cold), "explicit enum argument edits agree cold and resident");
      };
      verify(root, first);
      const auto before = object(warm);
      verify(root, aliases);
      verify(root, wrong, true);
      verify(hidden, first, true);
      verify(root, first);
      check(before && object(warm) == before, "repair restores both nominal argument conversions");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first);
      cpp.set_source(tu, "/enum-actual/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ accepts explicit casts to the matching enum parameter");
    }
  }
}

// #4719. N3096 §§6.2.4, 6.5.2.2 and 6.7.10. A const slot can be
// initialized by the same nominal return value as its writable counterpart.
void enum_call_initializers() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/enum-local-call/use.c";
  constexpr auto header = "/enum-local-call/api.h";
  const std::string types = "typedef enum { Error = -5, Done = 2 } Result;\n";
  const auto original = types + "Result get(int);\n";
  const auto alias = types + "typedef Result Reply; Reply get(int); Result get(int);\n";
  const auto distinct = types + "typedef enum { Bad = -5, Good = 2 } Other; Other get(int);\n";
  const auto mixed = original + "Result get(Result);\n";
  const std::string include = "#include \"api.h\"\n";
  const auto root = include +
      "int read(int x) { Result r = get(x); return r; }\n"
      "int fixed(int x) { const Result r = get(x); return r; }\n";
  const auto hidden = include + "int f(int x) { Result get = get(x); return 0; }";
  const auto frozen = include + "int f(int x) { const Result r = get(x); r = Done; return r; }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto get = std::ranges::find(unit.entities, std::string_view("get"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 2 || get == unit.entities.end()) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    if (!in.types.is<ast::TFunction>(in.canonical(get->type))) return false;
    const auto nominal = in.canonical(in.types.get<ast::TFunction>(in.canonical(get->type)).ret);
    if (!in.types.is<ast::TEnum>(nominal) || ast::cv_of(nominal) != ast::Cv::none) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || (slots[1].flags & ast::local_flag::indeterminate) ||
          in.canonical(slots[1].type) != ast::with_cv(nominal, i ? ast::Cv::const_ : ast::Cv::none) ||
          !tree.is<ast::Compound>(fn.body.tree) || !tree.is<ast::LocalVar>(slots[1].decl)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 2 || !tree.is<ast::DeclStmt>(stmts.front().id) || !tree.is<ast::Return>(stmts.back().id))
        return false;
      const auto decls = tree.children(tree.get<ast::DeclStmt>(stmts.front().id).decls);
      const auto init = tree.get<ast::LocalVar>(slots[1].decl).init;
      if (decls.size() != 1 || decls.front().id != slots[1].decl || !tree.is<ast::Call>(init.id)) return false;
      const auto call = tree.get<ast::Call>(init.id);
      const auto args = tree.children(call.args);
      if (call.function != get->id || in.canonical(call.info.type) != nominal ||
          call.info.category != ast::ValueCategory::prvalue || args.size() != 1 ||
          !tree.is<ast::ImplicitConversion>(args.front().id)) return false;
      const auto input = tree.get<ast::ImplicitConversion>(args.front().id);
      if (input.conversion != ast::ConversionKind::lvalue_to_rvalue || input.info.type != integer ||
          !tree.is<ast::LocalRef>(input.operand.id) || tree.get<ast::LocalRef>(input.operand.id).local != 0) return false;
      const auto at = fn.body_offset + stmts.front().at + decls.front().at + init.at;
      const auto use = i ? root.rfind("get") : root.find("get");
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      if (!site || site->path != header || site->offset != layout.find("get") ||
          s.byte_offset(tu, {fn.item, at}) != use || s.byte_offset(tu, {fn.item, at + args.front().at}) != use + 4)
        return false;

      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
      const auto node = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
      const auto outputs = graph.results_of(node);
      if (outputs.size() != 2 || graph.imms_of(node).empty() ||
          graph.imms_of(node).front() != std::to_underlying(get->id) ||
          graph.value(outputs.back()).type != ir::Ty::of(nominal)) return false;
      std::optional<ir::ValueId> address;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        const auto inputs = graph.operands_of(n);
        if (graph.node(n).op != ir::Op::store || inputs.back() != outputs.back()) continue;
        if (address) return false;
        address = inputs[1];
      }
      if (!address) return false;
      std::vector<ir::Op> uses;
      for (auto n : graph.nodes_of(ir::BlockId{0}))
        if (std::ranges::contains(graph.operands_of(n), *address)) uses.push_back(graph.node(n).op);
      // The initializer writes storage before obj.begin. A later assignment follows it.
      if (uses != std::vector{ir::Op::store, ir::Op::obj__begin, ir::Op::load, ir::Op::obj__end, ir::Op::dealloc})
        return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (error.empty()) check(object(*s) && inspect(*s, layout), layout);
          else check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                     front.messages.front().offset == text.find(error), text);
        }
        check(object(warm) == object(fresh), "enum initializers agree cold and resident after prototype edits");
      };
      verify(root, original);
      const auto before = object(warm);
      verify(root, alias);
      verify(root, distinct, "get(");
      verify(root, mixed, "get(");
      verify(root, "typedef enum { Error = 1, Done = 2 } Result; Result get(int);", "get(");
      verify(hidden, original, "get(");
      verify(frozen, original, "r = Done");
      verify(root, original);
      check(before && object(warm) == before, "repair restores ordinary and const initialization from one call each");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), original);
      cpp.set_source(tu, "/enum-local-call/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ initializes both locals with the matching enum result");
    }
  }
}

// #4555. N3096 §§6.3.1.1, 6.3.2.1, 6.5.2.3, 6.7.2.2 and 6.8.4.2.
void enum_field_promotions() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/enum-field/layout.h";
  constexpr auto file = "/enum-field/use.c";
  const std::string root = "#include \"layout.h\"\n"
      "int dispatch(const struct Expr *p) { switch (p->op) { case Low: return 11; case High: return 22; } return 33; }\n"
      "int match(const struct Expr *p) { return (*p).op == High; }\n"
      "int width(const struct Expr *p) { return sizeof(p->op + 1); }\n";
  const std::string first = "enum Op { Low = 0, High = 42 }; struct Expr { char pad; enum Op op; };\n";
  const std::string negative = "enum Op { Low = -3, High = 42 }; struct Expr { char pad; enum Op op; };\n";
  const std::string moved = "enum Op { Low = 0, High = 42 }; struct Expr { int a; int b; enum Op op; };\n";
  const std::string unstable = "enum Op { Low = 0, High = 42 }; struct Expr { char pad; volatile enum Op op; };\n";
  const auto inspect = [&](pl::Session& s, const auto& target, const std::string& text) {
    const auto& front = s.get<pl::TuFront>(tu);
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 3 || front.declared.empty()) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.empty() || !tree.is<ast::Switch>(stmts.front().id)) return false;
    const auto sw = tree.get<ast::Switch>(stmts.front().id);
    if (!tree.is<ast::ImplicitConversion>(sw.condition.id) || !tree.is<ast::Compound>(sw.body.id)) return false;
    const auto promoted = tree.get<ast::ImplicitConversion>(sw.condition.id);
    const auto type = ast::builtin(in, text == negative ? ast::Builtin::int_ : ast::Builtin::unsigned_int);
    if (front.shapes.enums.size() != 1 || front.shapes.enums.front().underlying != type) return false;
    if (promoted.conversion != ast::ConversionKind::integral || promoted.info.type != type ||
        !tree.is<ast::ImplicitConversion>(promoted.operand.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(promoted.operand.id);
    const auto nominal = in.canonical(read.info.type);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !in.types.is<ast::TEnum>(nominal) ||
        ast::cv_of(nominal) != ast::Cv::none || in.types.get<ast::TEnum>(nominal).entity != front.declared.front().first ||
        !tree.is<ast::Member>(read.operand.id)) return false;
    const auto field = tree.get<ast::Member>(read.operand.id);
    if (!field.arrow || field.field != (text == moved ? 2u : 1u) || field.info.category != ast::ValueCategory::lvalue ||
        in.canonical(field.info.type) != ast::with_cv(nominal, ast::Cv::const_) ||
        !std::ranges::any_of(front.declared, [&](const auto& decl) {
          return decl.first == field.member && s.byte_offset(tu, decl.second) == text.find("op;");
        })) return false;
    const auto labels = tree.children(tree.get<ast::Compound>(sw.body.id).stmts);
    if (labels.size() != 2 || !tree.is<ast::Case>(labels[0].id) || !tree.is<ast::Case>(labels[1].id) ||
        tree.get<ast::Case>(labels[0].id).value != ast::int_value(in, target, type, text == negative ? -3 : 0) ||
        tree.get<ast::Case>(labels[1].id).value != ast::int_value(in, target, type, 42)) return false;
    for (unsigned i = 0; i < 3; ++i) {
      const auto& ir_fn = s.get<pl::FunctionIr>({tu, unit.functions[i].entity});
      if (!ir_fn.body || !ir::verify(*ir_fn.body) ||
          std::ranges::count(ir_fn.body->nodes, ir::Op::ptr_member, &ir::Node::op) != (i == 2 ? 0 : 1)) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&first, &negative, &moved, &unstable, &moved, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &unstable)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("op)") && front.messages.front().notes.size() == 1 &&
                  front.messages.front().notes.front().source &&
                  front.messages.front().notes.front().source->first.column == text->find("op;") + 1,
                  "volatile enum member points to the read and the declaration");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, *text),
                  "qualified enum member retains its tag before promotion and case conversion");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "enum range, layout, error and restoration match cold compilation");
      }
      for (const auto gap : {" ", "\n    ", " "}) {
        const auto duplicate = first + "int f(struct Expr *p) { switch(p->op) {" + gap +
            "case -1: return 1; case 4294967295U: return 2; } return 0; }";
        warm.set_source(tu, file, duplicate, "use.o", {}, config);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && !warm.get<pl::Tu>({tu}).object && !front.messages.empty() &&
              front.messages.front().offset == duplicate.find("case 429") &&
              front.messages.front().text.contains("duplicate converted C case value"),
              "the second label duplicates -1 after conversion to unsigned int");
        if (front.messages.empty()) continue;
        const auto& notes = front.messages.front().notes;
        const auto at = duplicate.find("case -1");
        check(notes.size() == 1 && notes.front().text == "previous case label is here" &&
              notes.front().source && notes.front().source->file == file &&
              notes.front().source->first.line == (gap[0] == '\n' ? 3u : 2u) &&
              notes.front().source->first.column == at - duplicate.rfind('\n', at),
              "the previous case note follows the first case keyword through relocation and restoration");
      }
    }
  }
}

// #4563. N3096 §§6.3.1.1, 6.3.1.3, 6.5.2.3 and 6.7.10.
void short_member_reads() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/narrow/read.c";
  constexpr auto header = "/narrow/layout.h";
  const std::string root = "#include \"layout.h\"\n"
      "int indexed(const struct Row *p, int i) { unsigned int freq = p[i].key; return freq; }\n"
      "int promote(const struct Row *p) { return p->key + 1; }\n";
  const std::string first = "typedef short Key; struct Row { char pad; Key key; char tail; };\n";
  const std::string high = "typedef unsigned short Key; struct Row { char pad; Key key; char tail; };\n";
  const std::string moved = "typedef unsigned short Key; struct Row { char pad; int extra; Key key; char tail; };\n";
  const std::string unstable = "typedef unsigned short Key; struct Row { char pad; volatile Key key; char tail; };\n";
  const auto inspect = [](pl::Session& s, bool uns, unsigned ordinal, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto narrow = ast::builtin(in, uns ? ast::Builtin::unsigned_short : ast::Builtin::short_);
    for (const auto& fn : unit.functions) {
      if (!cpp) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        const auto locals = in.seqs.elements(fn.body.locals);
        const bool arrow = locals.size() == 1;
        if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
        auto id = tree.get<ast::Return>(stmts.back().id).value.id;
        if (arrow) {
          if (!tree.is<ast::Binary>(id)) return false;
          id = tree.get<ast::Binary>(id).lhs.id;
        } else {
          if (locals.size() != 3 || !tree.is<ast::LocalVar>(locals[2].decl)) return false;
          id = tree.get<ast::LocalVar>(locals[2].decl).init.id;
        }
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto cast = tree.get<ast::ImplicitConversion>(id);
        const auto result = ast::builtin(in, arrow ? ast::Builtin::int_ : ast::Builtin::unsigned_int);
        if (cast.conversion != ast::ConversionKind::integral || cast.info.type != result ||
            !tree.is<ast::ImplicitConversion>(cast.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != narrow ||
            !tree.is<ast::Member>(read.operand.id)) return false;
        const auto member = tree.get<ast::Member>(read.operand.id);
        if (member.arrow != arrow || member.field != ordinal || member.info.category != ast::ValueCategory::lvalue ||
            member.info.type != ast::with_cv(narrow, ast::Cv::const_)) return false;
      }
      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      const auto& lowered = s.get<pl::Lower>(key);
      if (!generated.body || !ir::verify(*generated.body) || !lowered.body) return false;
      const auto& body = lowered.body->f;
      unsigned extensions = 0;
      for (ast::u32 i = 0; i < body.nodes.size(); ++i) {
        const auto id = ir::NodeId(i);
        if (body.node(id).op != (uns ? l2::Op::zext : l2::Op::sext) || body.operands_of(id).size() != 1) continue;
        const auto value = body.operands_of(id).front();
        if (body.type(value) == l2::Type::i16 && body.type(body.result(id)) == l2::Type::i32 &&
            !body.value(value).param && body.nodes[body.value(value).def].op == l2::Op::load) ++extensions;
      }
      if (extensions != 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      warm.set_source(tu, file, root, "read.o", {}, config);
      for (auto text : {&first, &high, &moved, &unstable, &moved, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "read.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &unstable) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("key") &&
                  front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
                  front.messages.front().notes.front().source->first.column == text->find("key") + 1,
                  "volatile short read points to the indexed field and its declaration");
          } else {
            const auto site = s->get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.rfind("key"))});
            check(!front.has_errors() && native.object && inspect(*s, text != &first, text == &moved ? 2 : 1, false) &&
                  site && site->path == header && site->offset == text->find("key"),
                  "qualified short lvalues retain signedness through promotion and unsigned initialization");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "signedness and layout edits, failure and repair match cold native emission");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/narrow/read.cpp", root, "read.o", {}, config);
      for (auto text : {&first, &high}) {
        cpp.db().set<pp::FileContent>(pp::path_id(header), *text);
        check(inspect(cpp, text == &high, 1, true), "C++ extends the same signed and unsigned halfword loads");
      }
    }
  }
  pl::Session s;
  source(s, file, high + "int f(struct Row *p) { p->key++; return 0; }");
  check(!s.get<pl::TuFront>(tu).has_errors() && s.get<pl::Tu>({tu}).object,
        "postfix update accepts an unsigned short field through its typedef");
  source(s, file, high + "int f(struct Row *p) { p->key -= 1; return 0; }");
  check(!s.get<pl::TuFront>(tu).has_errors() && s.get<pl::Tu>({tu}).object,
        "narrow compound subtraction follows the unsigned short typedef");
}

// #4583. N3096 §§6.3.1.3, 6.5.2.1, 6.5.2.3 and 6.5.16.1.
void short_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/half/store.c";
  constexpr auto header = "/half/key.h";
  const std::string root = "#include \"key.h\"\n"
      "int put(struct Row *p, int i, int n) { p->key = n; p[i].key = n; return i; }\n";
  const std::string first = "typedef short Key; struct Row { char pad; Key key; char tail; };\n";
  const std::string high = "typedef unsigned short Key; struct Row { char pad; Key key; char tail; };\n";
  const std::string moved = "typedef unsigned short Key; struct Row { char pad; int extra; Key key; char tail; };\n";
  const std::string locked = "struct Row { char pad; const unsigned short key; };\n";
  const std::string unstable = "struct Row { char pad; volatile short key; };\n";
  const auto inspect = [&](pl::Session& s, const std::string& layout, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    if (!cpp) {
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 3) return false;
      const auto type = ast::builtin(in, layout == first ? ast::Builtin::short_ : ast::Builtin::unsigned_short);
      for (unsigned i = 0; i != 2; ++i) {
        if (!tree.is<ast::ExprStmt>(stmts[i].id)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmts[i].id).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
          return false;
        const auto assign = tree.get<ast::ScalarAssign>(discard.operand.id);
        if (assign.op != ast::AssignOp::assign || assign.info.category != ast::ValueCategory::prvalue ||
            in.canonical(assign.info.type) != type || in.canonical(assign.computation) != type ||
            !tree.is<ast::Member>(assign.lhs.id) || !tree.is<ast::ImplicitConversion>(assign.rhs.id)) return false;
        const auto field = tree.get<ast::Member>(assign.lhs.id);
        const auto cast = tree.get<ast::ImplicitConversion>(assign.rhs.id);
        if (field.arrow != (i == 0) || field.field != (layout == moved ? 2u : 1u) ||
            in.canonical(field.info.type) != type || field.info.category != ast::ValueCategory::lvalue ||
            cast.conversion != ast::ConversionKind::integral || in.canonical(cast.info.type) != type ||
            !tree.is<ast::ImplicitConversion>(cast.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != ast::builtin(in, ast::Builtin::int_) ||
            !tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 2) return false;
      }
    }
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    const auto& lowered = s.get<pl::Lower>(key);
    if (!generated.body || !ir::verify(*generated.body) || !lowered.body) return false;
    const auto& body = lowered.body->f;
    unsigned stores = 0;
    for (ast::u32 i = 0; i < body.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      if (body.node(id).op != l2::Op::store) continue;
      const auto value = body.operands_of(id).back();
      if (body.type(value) != l2::Type::i16) continue;
      if (body.value(value).param) return false;
      const auto cast = ir::NodeId(body.value(value).def);
      if (body.node(cast).op != l2::Op::trunc || body.type(body.operands_of(cast).front()) != l2::Type::i32)
        return false;
      ++stores;
    }
    return stores == 2;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      warm.set_source(tu, file, root, "store.o", {}, config);
      for (auto layout : {&first, &high, &moved, &locked, &unstable, &moved, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "store.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &locked || layout == &unstable) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("key =") && front.messages.front().notes.size() == 1 &&
                  front.messages.front().notes.front().source &&
                  front.messages.front().notes.front().source->first.column == layout->find("key;") + 1,
                  "unsupported or readonly halfword store cites the field use and declaration");
          } else {
            check(!front.has_errors() && native.object && inspect(*s, *layout, false),
                  "arrow and indexed short assignments narrow to the current declared type before storing");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "short field signedness, relocation, rejection and repair match cold output");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/half/store.cpp", root, "store.o", {}, config);
      for (auto layout : {&first, &high}) {
        cpp.db().set<pp::FileContent>(pp::path_id(header), *layout);
        check(inspect(cpp, *layout, true), "C++ also truncates the two stores to halfword width");
      }
    }
  }
  pl::Session s;
  source(s, file, high + "int f(struct Row *p, int i) { struct Row a; a.key = -1; "
                         "p->key = 1; p[i++].key = 65537U; return i; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "dot, arrow and updated-index short assignments accept integer literals");
  const auto bad = first + "int f(const struct Row *p) { p[1].key = -7; return 0; }";
  source(s, file, bad);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == bad.rfind("key") &&
        front.messages.front().text == "C assignment requires a modifiable struct member",
        "const from the indexed receiver prevents a short store");
}

// #4592. N3096 §§6.3.1.1, 6.3.1.8 and 6.5.16.2. The index
// advances once even if the source and destination select the same field.
void short_member_additions() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/half/add.c";
  constexpr auto header = "/half/row.h";
  const std::string root = "#include \"row.h\"\n"
      "int add(struct Row *p, int i) { p[i++].key += p[1].key; p->key += 3U; return i; }\n";
  const std::string first = "struct Row { short key; short neighbor; };\n";
  const std::string moved = "struct Row { int guard; unsigned short key; short neighbor; };\n";
  const std::string locked = "struct Row { const short key; };\n";
  const auto inspect = [](pl::Session& s, bool uns, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto narrow = ast::builtin(in, uns ? ast::Builtin::unsigned_short : ast::Builtin::short_);
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 3) return false;
    for (unsigned i = 0; i < 2; ++i) {
      if (!tree.is<ast::ExprStmt>(stmts[i].id)) return false;
      auto expr = tree.get<ast::ExprStmt>(stmts[i].id).expr;
      const auto matches = [&](const auto& update) {
        if (update.op != ast::AssignOp::add || update.info.type != narrow ||
            update.info.category != (cpp ? ast::ValueCategory::lvalue : ast::ValueCategory::prvalue) ||
            update.computation != ast::builtin(in, i ? ast::Builtin::unsigned_int : ast::Builtin::int_) ||
            !tree.is<ast::Member>(update.lhs.id)) return false;
        const auto member = tree.get<ast::Member>(update.lhs.id);
        return member.info.type == narrow && member.info.category == ast::ValueCategory::lvalue &&
               member.field == (uns ? 1u : 0u) && member.arrow == (i != 0);
      };
      if (cpp) {
        if (!tree.is<ast::Assign>(expr.id) || !matches(tree.get<ast::Assign>(expr.id))) return false;
      } else {
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id) ||
            !matches(tree.get<ast::ScalarAssign>(discard.operand.id))) return false;
      }
    }
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    const auto& lowered = s.get<pl::Lower>(key);
    if (!generated.body || !ir::verify(*generated.body) || !lowered.body) return false;
    const auto& graph = *generated.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    // C groups the assignment operands and, inside the LHS, p versus i++.
    // C++ sequences both operations.
    if (count(ir::Op::ptr_add) != 2 || count(ir::Op::ptr_member) != 3) return false;
    for (auto marker : {ir::Op::useq__begin, ir::Op::useq__next, ir::Op::useq__end})
      if (count(marker) != (cpp ? 0 : 2)) return false;
    unsigned increments = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op != ir::Op::store) continue;
      const auto value = graph.value(graph.operands_of(node).back());
      if (!value.param && value.type == ir::Ty::of(ast::builtin(in, ast::Builtin::int_)) &&
          graph.node(ir::NodeId(value.def)).op == ir::Op::add) ++increments;
    }
    if (increments != 1) return false;
    unsigned writes = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op != ir::Op::ptr_member) continue;
      const auto address = graph.results_of(node).front();
      unsigned reads = 0, stores = 0;
      for (auto use : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(use).op;
        if (op != ir::Op::load && op != ir::Op::store) continue;
        const auto args = graph.operands_of(use);
        if (args[1] != address) continue;
        if (op == ir::Op::load) ++reads;
        else {
          if (reads != 1 || graph.value(args.back()).type != ir::Ty::of(narrow)) return false;
          ++stores;
        }
      }
      if (reads != 1 || stores > 1) return false;
      writes += stores;
    }
    const auto& body = lowered.body->f;
    unsigned extensions = 0, truncations = 0;
    for (ast::u32 i = 0; i < body.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      const auto op = body.node(id).op;
      if (op == (uns ? l2::Op::zext : l2::Op::sext) && body.type(body.operands_of(id).front()) == l2::Type::i16 &&
          body.type(body.result(id)) == l2::Type::i32) ++extensions;
      if (op != l2::Op::store) continue;
      const auto value = body.operands_of(id).back();
      if (body.type(value) != l2::Type::i16) continue;
      if (body.value(value).param || body.nodes[body.value(value).def].op != l2::Op::trunc) return false;
      ++truncations;
    }
    return writes == 2 && extensions == 3 && truncations == 2;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "add.o", {}, config);
      for (auto layout : {&first, &moved, &locked, &moved, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "add.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &locked)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("key"), "readonly indexed += at member");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &moved, false),
                  "C short += reads each field once, promotes, adds and narrows at the original address");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "short addition edits and repair agree with cold output");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/half/add.cpp", root, "add.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
      check(inspect(cpp, true, true), "C++ shares halfword computations but sequences the right operand first");
    }
  }
  pl::Session s;
  for (auto layout : {&first, &moved}) {
    source(s, file, *layout + "int f(void) { struct Row r; r.key = 2; r.key += 4; return r.key; }");
    check(s.get<pl::Tu>({tu}).object.has_value(), "discarded direct short member addition");
  }
  source(s, file, "struct Row { volatile short key; }; int f(struct Row *p) { p[0].key += 1; return 0; }");
  check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object, "volatile short += remains deferred");
  source(s, file, first + "int f(struct Row *p) { p[0].key += p; return 0; }");
  check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object, "short += rejects a pointer operand");
  // Indexed int uses the same member selection, without narrowing.
  const std::string row = "struct Row { int key; int neighbor; }; int f(struct Row *p, int i) { ";
  source(s, file, row + "p[i++].key += p[1].key; return i; }");
  const auto indexed = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::ptr_add) != 2 || count(ir::Op::ptr_member) != 2 ||
        count(ir::Op::add) != 2 || count(ir::Op::useq__begin) != 2 ||
        count(ir::Op::useq__next) != 2 || count(ir::Op::useq__end) != 2) return false;
    unsigned writes = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op != ir::Op::store) continue;
      const auto args = graph.operands_of(n);
      const auto ptr = graph.value(args[1]);
      if (ptr.param || graph.node(ir::NodeId(ptr.def)).op != ir::Op::ptr_member) continue;
      const auto value = graph.value(args.back());
      if (value.param || graph.node(ir::NodeId(value.def)).op != ir::Op::add ||
          value.type != ir::Ty::of(ast::builtin(s.interners(), ast::Builtin::int_))) return false;
      ++writes;
    }
    return writes == 1;
  };
  check(indexed() && s.get<pl::Tu>({tu}).object, "indexed int += increments once and stores the int sum once");
  source(s, file, row + "p[i].key -= 1; return i; }");
  check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object,
        "indexed int -= remains outside the supported subset");
}

// #4549. N3096 §§6.5.2.1, 6.5.2.3, 6.5.3.2 and 6.5.6.
void record_subscript_initializers() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/stride/use.c";
  constexpr auto header = "/stride/record.h";
  const std::string root = "#include \"record.h\"\n"
      "int read(const struct Entry *p, int i) { unsigned int freq = p[i].key; return freq; }\n"
      "int same(struct Entry *table, int index) { struct Entry *slot = &table[index]; return slot == table; }\n";
  const std::string initial = "struct Entry { char prefix[1]; int key; char tail; };\n";
  const std::string wider = "struct Entry { char prefix[9]; int key; char tail; };\n";
  const std::string missing = "struct Entry { char prefix[9]; int old; char tail; };\n";
  const auto inspect = [](pl::Session& s, unsigned stride) {
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto locals = in.seqs.elements(fn.body.locals);
      if (locals.size() != 3 || !tree.is<ast::LocalVar>(locals[2].decl)) return false;
      const auto pointer = in.canonical(locals[0].type);
      if (!ast::is_pointer(in, pointer)) return false;
      const auto record = in.canonical(ast::pointee_of(in, pointer));
      if (!in.types.is<ast::TClass>(record) || ast::cv_of(record) != (i ? ast::Cv::none : ast::Cv::const_)) return false;
      auto id = tree.get<ast::LocalVar>(locals[2].decl).init.id;
      if (i == 0) {
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto cast = tree.get<ast::ImplicitConversion>(id);
        if (cast.conversion != ast::ConversionKind::integral || cast.info.type != ast::builtin(in, ast::Builtin::unsigned_int) ||
            !tree.is<ast::ImplicitConversion>(cast.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != ast::builtin(in, ast::Builtin::int_) ||
            !tree.is<ast::Member>(read.operand.id)) return false;
        const auto field = tree.get<ast::Member>(read.operand.id);
        if (field.arrow || field.field != 1 || field.info.category != ast::ValueCategory::lvalue ||
            field.info.type != ast::builtin(in, ast::Builtin::int_, ast::Cv::const_)) return false;
        id = field.object.id;
      } else {
        if (!tree.is<ast::Unary>(id)) return false;
        const auto address = tree.get<ast::Unary>(id);
        if (address.op != ast::UnaryOp::address_of || address.info.type != pointer || address.operand.at != 1) return false;
        id = address.operand.id;
      }
      if (!tree.is<ast::Unary>(id) || tree.width(id) != 4) return false;
      const auto element = tree.get<ast::Unary>(id);
      if (element.op != ast::UnaryOp::deref || element.info.type != record ||
          element.info.category != ast::ValueCategory::lvalue || !tree.is<ast::Binary>(element.operand.id)) return false;
      const auto add = tree.get<ast::Binary>(element.operand.id);
      if (add.op != ast::BinaryOp::add || add.info.type != pointer || add.lhs.at != 0 || add.rhs.at != 2) return false;

      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != 1 ||
          std::ranges::count(graph.nodes, ir::Op::ptr_member, &ir::Node::op) != (i ? 0 : 1)) return false;
      // No element value is loaded in either case. The first reads only the
      // selected int, the second takes an address even for a one-past index.
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::load) continue;
        const auto address = graph.value(graph.operands_of(n)[1]);
        if (!address.param && graph.node(ir::NodeId(address.def)).op == ir::Op::ptr_add) return false;
      }
      const auto& lowered = s.get<pl::Lower>(key);
      if (!lowered.body) return false;
      const auto& native = lowered.body->f;
      bool scaled = false;
      for (ast::u32 n = 0; n < native.nodes.size(); ++n) {
        if (native.nodes[n].op != l2::Op::mul) continue;
        for (auto arg : native.operands_of(ir::NodeId(n))) {
          const auto value = native.value(arg);
          if (value.param || native.nodes[value.def].op != l2::Op::const_) continue;
          const auto imms = native.imms_of(ir::NodeId(value.def));
          if (!imms.empty() && imms.front() == stride) scaled = true;
        }
      }
      if (!scaled) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&initial, &wider, &missing, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("key"), "missing indexed member diagnosed after the dot");
          else
            check(!front.has_errors() && native.object && inspect(*s, text == &wider ? 20 : 12),
                  "qualified element, address and integer conversion use the padded record stride");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "record subscript edit, removal and restoration match cold compilation");
      }
    }
  }
}

// #4570, #4618. N3096 §§6.3.2.1, 6.5.2.1, 6.5.3.2, 6.5.16 and 6.5.16.1.
// A const pointee does not make the pointer field itself immutable.
void indexed_record_copy(bool dereferenced_output) {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/copy/layout.h";
  const std::string root = std::string("#include \"layout.h\"\n") +
      (dereferenced_output ? "int move_one(struct Row *dst, const Source *src, int j) { *dst = src[j++]; return j; }\n"
                           : "int move_one(struct Row *dst, const Source *src, int i, int j) { dst[i++] = src[j]; return i; }\n");
  const std::string row = "struct Row { char lead; struct Data data; const int *ref; };\n";
  const std::string alias = "typedef struct Row Source;\n";
  const std::string data = "struct Data { int keys[2]; };\n";
  const auto initial = data + row + alias;
  const auto larger = "struct Data { int keys[9]; };\n" + row + alias;
  const auto locked = "struct Data { const int keys[2]; };\n" + row + alias;
  const auto unstable = "struct Data { volatile int keys[2]; };\n" + row + alias;
  const auto other = data + row + "typedef struct Peer { char lead; struct Data data; const int *ref; } Source;\n";
  constexpr auto immutable = "C structure assignment requires a modifiable destination";
  constexpr auto mismatch = "C structure assignment requires compatible structure types";
  constexpr auto unsupported = "volatile C structure assignment is not supported";
  const auto inspect = [&](pl::Session& s) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != (dereferenced_output ? 3u : 4u) || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto record = in.canonical(ast::pointee_of(in, locals[0].type));
    const auto qualified = ast::with_cv(record, ast::Cv::const_);
    if (!in.types.is<ast::TClass>(record) || ast::cv_of(record) != ast::Cv::none ||
        in.canonical(ast::pointee_of(in, in.canonical(locals[1].type))) != qualified) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto copy = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (copy.op != ast::AssignOp::trivial_class_copy || copy.info.category != ast::ValueCategory::prvalue ||
        in.canonical(copy.info.type) != record || !tree.is<ast::ImplicitConversion>(copy.rhs.id)) return false;
    const auto value = tree.get<ast::ImplicitConversion>(copy.rhs.id);
    if (value.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(value.info.type) != record) return false;
    const auto element = [&](ast::NodeId id, ast::QualType expected, bool direct) {
      if (!tree.is<ast::Unary>(id)) return false;
      const auto deref = tree.get<ast::Unary>(id);
      if (deref.op != ast::UnaryOp::deref || deref.info.category != ast::ValueCategory::lvalue ||
          in.canonical(deref.info.type) != expected) return false;
      if (!direct) return tree.is<ast::Binary>(deref.operand.id) &&
                          tree.get<ast::Binary>(deref.operand.id).op == ast::BinaryOp::add;
      if (deref.operand.at != 1 || !tree.is<ast::ImplicitConversion>(deref.operand.id)) return false;
      const auto address = tree.get<ast::ImplicitConversion>(deref.operand.id);
      return address.conversion == ast::ConversionKind::lvalue_to_rvalue &&
             tree.is<ast::LocalRef>(address.operand.id) && tree.get<ast::LocalRef>(address.operand.id).local == 0;
    };
    const auto start = fn.body_offset + stmts.front().at + expr.at + discard.operand.at;
    if (!element(copy.lhs.id, record, dereferenced_output) || !element(value.operand.id, qualified, false) ||
        s.byte_offset(tu, {fn.item, start + copy.lhs.at}) != root.find(dereferenced_output ? "*dst =" : "dst[") ||
        s.byte_offset(tu, {fn.item, start + copy.rhs.at}) != root.find("src[")) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& nodes = generated.body->nodes;
    return std::ranges::count(nodes, ir::Op::ptr_add, &ir::Node::op) == (dereferenced_output ? 1 : 2) &&
           std::ranges::count(nodes, ir::Op::add, &ir::Node::op) == 1 &&
           std::ranges::count(nodes, ir::Op::copy, &ir::Node::op) == 1;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, "/copy/one.c", root, "one.o", {}, config);
      for (auto text : {&initial, &larger, &locked, &unstable, &other, &larger, &initial}) {
        pl::Session cold;
        cold.set_source(tu, "/copy/one.c", root, "one.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &initial || text == &larger) {
            check(!front.has_errors() && native.object && inspect(*s),
                  "copy from a const element into a writable padded structure containing a fixed array");
          } else {
            const auto expected = text == &other ? mismatch : text == &locked ? immutable : unsupported;
            check(front.has_errors() && !native.object && !front.messages.empty() && front.messages.front().text == expected &&
                  front.messages.front().offset == root.find(text == &other ? "src[" : "="),
                  "nested array qualification and nominal mismatch identify the offending operand");
            if (text != &other && !front.messages.empty()) {
              const auto& notes = front.messages.front().notes;
              check(notes.size() == 1 && notes.front().source && notes.front().source->file == header &&
                    notes.front().source->first.line == 1 &&
                    notes.front().source->first.column == text->find("keys") + 1,
                    "the qualification note locates the nested array, not the enclosing data field");
            }
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "record stride edits, rejection and repair match cold compilation");
      }
    }
  }
  pl::Session s;
  for (const auto& [params, marker, diagnostic] : std::array{
           std::tuple{"const Source *dst, Source *src", "=", immutable},
           std::tuple{"volatile Source *dst, Source *src", "=", unsupported},
           std::tuple{"Source *dst, volatile Source *src", "src[", unsupported}}) {
    const auto text = initial + std::format("int f({}) {{ {} = src[2]; return 0; }}", params,
                                            dereferenced_output ? "*dst" : "dst[1]");
    source(s, "copy.c", text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.find(marker) && front.messages.front().text == diagnostic, text);
  }
  if (dereferenced_output) {
    const std::string opaque = "struct Row; struct Item { int x; }; "
                               "int f(struct Row *dst, struct Item *src) { *dst = src[0]; return 0; }";
    source(s, "copy.c", opaque);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == opaque.find("*dst =") &&
          front.messages.front().text == "C structure assignment requires a complete destination type",
          "incomplete output type diagnosed at the dereference");
    source(s, "copy.c", "struct Row { int x; }; int f(struct Row *p) { struct Row *out = p; "
                        "struct Row value = {7}; *out = value; return (*p).x; }");
    check(s.get<pl::Tu>({tu}).object.has_value(), "copy a local through an initialized pointer and read the field");
    source(s, "copy.c", initial + "int f(Source *p) { *p = p[0]; return 0; }");
  } else {
    source(s, "copy.c", initial + "int f(Source *p, int i) { p[i] = p[i]; return i; }");
  }
  check(s.get<pl::Tu>({tu}).object.has_value(), "exact self-assignment is permitted");
}

// #4619. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3, 6.5.6 and 6.5.16.1.
// The member lvalue supplies the array, not a pointer loaded from the first slot.
void record_slot_copies() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/record-slots/use.c";
  constexpr auto header = "/record-slots/shelf.h";
  const std::string root = "#include \"shelf.h\"\n"
      "int take(struct Shelf *dst, const struct Shelf *src, int i, int j) {\n"
      "  dst->slots[i++] = src->slots[j]; return i; }\n";
  const std::string item = "struct Item { int key; char value; };\n";
  const std::string shelf = "struct Shelf { int before; struct Item slots[3]; int after; };\n";
  const auto initial = item + shelf;
  const auto wide = "struct Item { int key; int extra; char value; };\n" + shelf;
  const auto frozen = item + "struct Shelf { int before; const struct Item slots[3]; int after; };\n";
  const auto inspect = [&](pl::Session& s, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    if (!cpp) {
      auto& in = s.interners();
      const auto& tree = in.ast;
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto copy = tree.get<ast::ScalarAssign>(discard.operand.id);
      const auto record = in.canonical(copy.info.type);
      if (copy.op != ast::AssignOp::trivial_class_copy || !in.types.is<ast::TClass>(record) ||
          !tree.is<ast::ImplicitConversion>(copy.rhs.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(copy.rhs.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != record) return false;
      const auto slot = [&](ast::NodeId id, ast::QualType type) {
        if (!tree.is<ast::Unary>(id)) return false;
        const auto cell = tree.get<ast::Unary>(id);
        if (cell.op != ast::UnaryOp::deref || cell.info.category != ast::ValueCategory::lvalue ||
            in.canonical(cell.info.type) != type || !tree.is<ast::Binary>(cell.operand.id)) return false;
        const auto offset = tree.get<ast::Binary>(cell.operand.id);
        if (offset.op != ast::BinaryOp::add || !tree.is<ast::ImplicitConversion>(offset.lhs.id)) return false;
        const auto decay = tree.get<ast::ImplicitConversion>(offset.lhs.id);
        if (decay.conversion != ast::ConversionKind::array_to_pointer ||
            in.canonical(decay.info.type) != ast::pointer_to(in, type) || !tree.is<ast::Member>(decay.operand.id))
          return false;
        const auto field = tree.get<ast::Member>(decay.operand.id);
        return field.arrow && field.field == 1 && field.info.category == ast::ValueCategory::lvalue &&
               in.types.is<ast::TArray>(in.canonical(field.info.type));
      };
      const auto start = fn.body_offset + stmts.front().at + expr.at + discard.operand.at;
      if (!slot(copy.lhs.id, record) || !slot(read.operand.id, ast::with_cv(record, ast::Cv::const_)) ||
          s.byte_offset(tu, {fn.item, start + copy.lhs.at}) != root.find("dst->") ||
          s.byte_offset(tu, {fn.item, start + copy.rhs.at}) != root.find("src->")) return false;
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& nodes = generated.body->nodes;
    const auto count = [&](ir::Op op) { return std::ranges::count(nodes, op, &ir::Node::op); };
    return count(ir::Op::copy) == 1 && count(ir::Op::ptr_add) == 2 && count(ir::Op::add) == 1;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&initial, &wide, &frozen, &wide, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &frozen)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find('=') &&
                  front.messages.front().text == "C structure assignment requires a modifiable destination",
                  "const element qualification survives decay and prohibits a write");
          else
            check(!front.has_errors() && native.object && inspect(*s, false),
                  "member selection and a single index update feed a qualified record copy");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "record stride edits and repair agree with cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/record-slots/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), wide);
      check(cpp.get<pl::Tu>({tu}).object && inspect(cpp, true), "C++ copies one element and increments once");
    }
  }
  pl::Session s;
  source(s, file, initial + "int f(struct Item *out) { struct Shelf a = {}; struct Item v = {9}; "
                            "a.slots[1] = v; a.slots[1] = a.slots[1]; *out = a.slots[1]; return out->key; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "dot access supports stores, self-copy and an output pointer");
  // N3096 §6.7.10/14. The selected element can also initialize an independent local.
  source(s, file, initial + "int f(const struct Shelf *q, int i) { struct Item v = q->slots[i]; return v.key; }");
  const auto initializes = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    return generated.body && ir::verify(*generated.body) &&
           std::ranges::count(generated.body->nodes, ir::Op::copy, &ir::Node::op) == 1;
  };
  check(s.get<pl::Tu>({tu}).object && initializes(), "initialize a local from one const array member element");
  // #4682. A single index selects a scalar from the short array.
  const std::string scalar = "struct Shelf { short nums[3]; }; "
                             "int f(struct Shelf *q, int i, int v) { q->nums[i] = v; return v; }";
  source(s, file, scalar);
  check(s.get<pl::Tu>({tu}).object.has_value(), "assignment converts the int to the selected short element type");
  const std::string matrix = "struct Shelf { short nums[3][2]; }; "
                             "int f(struct Shelf *q, int i, int v) { q->nums[i][0] = v; return v; }";
  source(s, file, matrix);
  check(s.get<pl::Tu>({tu}).object.has_value(), "two indices select a short element for assignment");
  for (const auto& params : {"const struct Shelf *q", "volatile struct Shelf *q"}) {
    const auto text = initial + std::format("int f({}) {{ struct Item v = {{7}}; q->slots[0] = v; return 0; }}", params);
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind('='), text);
  }
}

// #4630. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3 and 6.5.16.1.
void int_array_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/int-slots/use.c";
  constexpr auto header = "/int-slots/shelf.h";
  const std::string root =
      "#include \"shelf.h\"\n"
      "int put(struct Shelf *p, int i, long v) { p->nums[i++] = v; return i; }\n"
      "int local(int i, long v) { struct Shelf a; a.nums[i++] = v; return i; }\n";
  const std::string initial = "struct Shelf { int before; int nums[3]; int after; };\n";
  const std::string moved = "struct Shelf { int before[4]; int nums[3]; int after; };\n";
  const std::string frozen = "struct Shelf { int before[4]; const int nums[3]; int after; };\n";
  const auto inspect = [](pl::Session& s) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    const auto integer = ir::Ty::of(ast::builtin(s.interners(), ast::Builtin::int_));
    for (const auto& fn : unit.functions) {
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
      if (count(ir::Op::copy) || count(ir::Op::add) != 1 || count(ir::Op::ptr_add) != 1) return false;
      unsigned stores = 0;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(n).op;
        if (op != ir::Op::load && op != ir::Op::store) continue;
        const auto args = graph.operands_of(n);
        const auto address = graph.value(args[1]);
        if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::ptr_add) continue;
        if (op != ir::Op::store || graph.value(args.back()).type != integer) return false;
        ++stores;
      }
      if (stores != 1) return false;
    }
    return true;
  };
  pl::Session warm;
  source(warm, file, root);
  for (auto text : {&initial, &moved, &frozen, &initial}) {
    pl::Session cold;
    source(cold, file, root);
    for (auto s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(pp::path_id(header), *text);
      const auto& front = s->get<pl::TuFront>(tu);
      const auto& native = s->get<pl::Tu>({tu});
      if (text == &frozen) {
        check(front.has_errors() && !native.object && !front.messages.empty() &&
              front.messages.front().offset == root.find('='),
              "a const element edit rejects the first assignment at its operator");
      } else {
        check(!front.has_errors() && native.object && inspect(*s),
              "dot and arrow each increment once and store one converted int without reading the slot");
      }
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "array member store offsets agree with cold emission across layout edits and repair");
  }
  // Both stores are valid C. Volatile access through either qualifier is outside this subset.
  for (const auto text : {
           "struct Shelf { int nums[3]; }; int put(volatile struct Shelf *p) { p->nums[1] = 7; return 0; }",
           "struct Shelf { volatile int nums[3]; }; int put(struct Shelf *p) { p->nums[1] = 7; return 0; }"}) {
    pl::Session s;
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && !s.get<pl::Tu>({tu}).object, text);
  }
}

// #4682. N3096 §§6.3.1.3, 6.5.2.1, 6.5.2.3 and 6.5.16.
// Changing the element width also changes the computation type for +=.
void integer_array_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/array-store/use.c";
  constexpr auto header = "/array-store/packet.h";
  const std::string root = "#include \"packet.h\"\n"
      "int put(struct Packet *p, int i, int v) { p->bytes[i++] = v & 511; return i; }\n"
      "int add(struct Packet *p, int i, int v) { p->bytes[i++] += v; return i; }\n";
  const std::string narrow = "struct Packet { int before; unsigned char bytes[5]; int after; };\n";
  const std::string wide = "struct Packet { int before[4]; unsigned long bytes[5]; int after; };\n";
  const std::string frozen = "struct Packet { int before; const unsigned char bytes[5]; int after; };\n";
  const auto inspect = [](pl::Session& s, bool byte, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto element = ast::builtin(in, byte ? ast::Builtin::unsigned_char : ast::Builtin::unsigned_long);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!cpp) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
          return false;
        const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
        if (store.op != (i ? ast::AssignOp::add : ast::AssignOp::assign) || store.info.type != element ||
            store.info.category != ast::ValueCategory::prvalue || store.computation != (i && byte ? integer : element) ||
            !tree.is<ast::Unary>(store.lhs.id)) return false;
        const auto slot = tree.get<ast::Unary>(store.lhs.id);
        if (slot.op != ast::UnaryOp::deref || slot.info.type != element ||
            slot.info.category != ast::ValueCategory::lvalue || !tree.is<ast::Binary>(slot.operand.id)) return false;
        const auto add = tree.get<ast::Binary>(slot.operand.id);
        if (add.op != ast::BinaryOp::add || !tree.is<ast::Unary>(add.rhs.id) ||
            tree.get<ast::Unary>(add.rhs.id).op != ast::UnaryOp::post_inc) return false;
        if (!i) {
          if (!tree.is<ast::ImplicitConversion>(store.rhs.id)) return false;
          const auto cast = tree.get<ast::ImplicitConversion>(store.rhs.id);
          if (cast.conversion != ast::ConversionKind::integral || cast.info.type != element ||
              !tree.is<ast::Binary>(cast.operand.id) || tree.get<ast::Binary>(cast.operand.id).info.type != integer)
            return false;
        }
      }
      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != 1 ||
          std::ranges::count(graph.nodes, ir::Op::add, &ir::Node::op) != 1 + i) return false;
      unsigned reads = 0, writes = 0;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(n).op;
        if (op != ir::Op::load && op != ir::Op::store) continue;
        const auto args = graph.operands_of(n);
        const auto addr = graph.value(args[1]);
        if (addr.param || graph.node(ir::NodeId(addr.def)).op != ir::Op::ptr_add) continue;
        if (op == ir::Op::load) {
          if (graph.value(graph.results_of(n).back()).type != ir::Ty::of(element)) return false;
          ++reads;
        } else {
          if (reads != i || graph.value(args.back()).type != ir::Ty::of(element)) return false;
          ++writes;
        }
      }
      if (reads != i || writes != 1) return false;
      if (!byte) continue;
      const auto& lowered = s.get<pl::Lower>(key);
      if (!lowered.body) return false;
      const auto& body = lowered.body->f;
      unsigned bytes = 0;
      for (ast::u32 n = 0; n < body.nodes.size(); ++n) {
        if (body.nodes[n].op != l2::Op::store) continue;
        const auto value = body.operands_of(ir::NodeId(n)).back();
        if (body.type(value) != l2::Type::i8) continue;
        if (body.value(value).param) return false;
        const auto cast = ir::NodeId(body.value(value).def);
        if (body.node(cast).op != l2::Op::trunc || body.type(body.operands_of(cast).front()) != l2::Type::i32)
          return false;
        ++bytes;
      }
      if (bytes != 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&narrow, &wide, &frozen, &wide, &narrow}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &frozen)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find('='), "const byte destination at the assignment operator");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &narrow, false),
                  "one index update, one correctly sized store and an element read only for +=");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "width, layout, qualification and repair match cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/array-store/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), narrow);
      check(cpp.get<pl::Tu>({tu}).object && inspect(cpp, true, true), "C++ writes the same byte after narrowing");
    }
  }
  pl::Session s;
  source(s, file, narrow + "int f(int i) { struct Packet a = {}; a.bytes[i] = 511; return a.bytes[i]; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "dot assignment narrows the value before the next byte read");
  for (const auto text : {
           "struct P { unsigned char b[2]; }; int f(const struct P *p) { p->b[0] += 1; return 0; }",
           "struct P { volatile unsigned char b[2]; }; int f(struct P *p) { p->b[0] = 1; return 0; }",
           "struct P { unsigned long b[2]; }; int f(volatile struct P *p) { p->b[0] += 1; return 0; }"}) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && !s.get<pl::Tu>({tu}).object, text);
  }
}

// #4658. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3 and 6.5.6.
// The outer mark must never satisfy lookup on an indexed Entry.
void indexed_record_member_reads() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/entries/use.c";
  constexpr auto header = "/entries/table.h";
  const std::string root = "#include \"table.h\"\n"
      "int arrow(const struct Table *p, int i) { unsigned int x = p->entries[i++].mark; return x; }\n"
      "int dot(int i) { struct Table t = {}; unsigned int x = t.entries[i++].mark; return x; }\n";
  const std::string initial = "struct Entry { int pad; unsigned int mark; };\n"
                              "struct Table { int mark; struct Entry entries[3]; };\n";
  const std::string moved = "struct Entry { int pad; int extra; unsigned int mark; };\n"
                            "struct Table { int mark; int tag; struct Entry entries[3]; };\n";
  const auto missing = std::string(moved).replace(moved.find("mark"), 4, "other");
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    const auto& front = s.get<pl::TuFront>(tu);
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto selected = [&](const ast::Member& member, std::string_view name) {
      return member.field == (layout == moved ? 2u : 1u) && std::ranges::any_of(front.declared, [&](const auto& decl) {
        return decl.first == member.member && s.byte_offset(tu, decl.second) == layout.find(name);
      });
    };
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto cv = i == 0 ? ast::Cv::const_ : ast::Cv::none;
      const auto locals = in.seqs.elements(fn.body.locals);
      if (locals.size() != 3 || !tree.is<ast::LocalVar>(locals.back().decl)) return false;
      const auto init = tree.get<ast::LocalVar>(locals.back().decl).init;
      if (!tree.is<ast::ImplicitConversion>(init.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(init.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
          read.info.category != ast::ValueCategory::prvalue || !tree.is<ast::Member>(read.operand.id)) return false;
      const auto mark = tree.get<ast::Member>(read.operand.id);
      if (mark.arrow || !selected(mark, "mark") || mark.info.type != ast::with_cv(integer, cv) ||
          mark.info.category != ast::ValueCategory::lvalue || !tree.is<ast::Unary>(mark.object.id)) return false;
      const auto entry = tree.get<ast::Unary>(mark.object.id);
      if (entry.op != ast::UnaryOp::deref || entry.info.category != ast::ValueCategory::lvalue ||
          !in.types.is<ast::TClass>(entry.info.type) || ast::cv_of(entry.info.type) != cv ||
          !tree.is<ast::Binary>(entry.operand.id)) return false;
      const auto add = tree.get<ast::Binary>(entry.operand.id);
      if (add.op != ast::BinaryOp::add || !tree.is<ast::ImplicitConversion>(add.lhs.id)) return false;
      const auto decay = tree.get<ast::ImplicitConversion>(add.lhs.id);
      if (decay.conversion != ast::ConversionKind::array_to_pointer ||
          decay.info.type != ast::pointer_to(in, entry.info.type) || !tree.is<ast::Member>(decay.operand.id)) return false;
      const auto entries = tree.get<ast::Member>(decay.operand.id);
      if (entries.arrow != (i == 0) || !selected(entries, "entries")) return false;

      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
      if (count(ir::Op::add) != 1 || count(ir::Op::ptr_add) != 1 || count(ir::Op::copy) != 0) return false;
      unsigned reads = 0;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::load) continue;
        auto addr = graph.value(graph.operands_of(n)[1]);
        if (addr.param || graph.node(ir::NodeId(addr.def)).op != ir::Op::ptr_member) continue;
        // Follow the loaded mark back through the subscript, decay to
        // &entries[0] and entries itself. Ignore unrelated initialization.
        for (auto op : {ir::Op::ptr_add, ir::Op::ptr_member, ir::Op::ptr_member}) {
          addr = graph.value(graph.operands_of(ir::NodeId(addr.def)).front());
          if (addr.param || graph.node(ir::NodeId(addr.def)).op != op) return false;
        }
        if (graph.value(graph.results_of(n).back()).type != ir::Ty::of(integer)) return false;
        ++reads;
      }
      if (reads != 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (const auto* layout : {&initial, &moved, &missing, &moved, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("mark"), "missing Entry field diagnosed after the dot");
          else
            check(!front.has_errors() && native.object && inspect(*s, *layout),
                  "dot and arrow preserve element cv and load the unsigned field after one index update");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "nested field layout edits, removal and repair agree with a cold compile");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/entries/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ reads both indexed fields with the edited layout");
    }
  }
  pl::Session s;
  source(s, file, initial + "struct Table table = {}; int read(int i) { return table.entries[i].mark; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "dot reads the indexed field of a file-scope table");
  const std::string prefix = "struct Entry { int mark; int *link; }; struct Table { struct Entry entries[3]; }; "
                             "int f(struct Table *p, int i) { ";
  // N3096 §6.5.9. An integer pointer can compare with nullptr.
  source(s, file, prefix + "return p->entries[i].link == nullptr; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "an indexed integer pointer compares with nullptr");
  for (const auto body : {"p->entries[i].mark = 2; return 0;", "return p->entries[i].link == 1;"}) {
    const auto text = prefix + body + " }";
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    const auto start = text.find("p->");
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset >= start && front.messages.front().offset < text.find(';', start), text);
  }
}

// #4667. N3096 §§6.5.2.1, 6.5.2.3 and 6.5.9.
void indexed_record_link_equality() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/links/check.c";
  constexpr auto header = "/links/list.h";
  const std::string root = "#include \"list.h\"\n"
      "static struct List saved = {};\n"
      "int published(int i) { return saved.items[i++].next != 0; }\n"
      "int fresh(int i) { struct List local = {}; return local.items[i++].next == 0; }\n";
  const std::string initial = "struct Entry { struct Entry *next; int key; };\n"
                              "struct List { struct Entry items[2]; int count; };\n";
  const std::string moved = "struct Entry { int a; int b; int key; struct Entry *next; };\n"
                            "struct List { int count; struct Entry items[2]; };\n";
  const auto missing = std::string(moved).replace(moved.find("next"), 4, "prev");
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto use = i ? root.rfind("next") : root.find("next");
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      if (!site || site->path != header || site->offset != layout.find("next")) return false;
      const auto& generated = s.get<pl::FunctionIr>({tu, unit.functions[i].entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
      if (count(ir::Op::add) != 1 || count(ir::Op::ptr_add) != 1 || count(ir::Op::copy) != 0) return false;
      unsigned links = 0;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::load) continue;
        const auto address = graph.value(graph.operands_of(n)[1]);
        if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::ptr_member) continue;
        const auto path = graph.imms_of(ir::NodeId(address.def));
        if (path.size() != 3 || path[2] != ir::encode({ir::Step::field, layout == moved ? 3u : 0u})) return false;
        ++links;
      }
      if (links != 1) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "check.o", {}, config);
      for (auto layout : {&initial, &moved, &missing, &moved, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "check.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("next"), "the removed link is diagnosed at its use");
          else
            check(!front.has_errors() && native.object && inspect(*s, *layout),
                  "static and automatic links each use the current field, one update and one load");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "link movement, removal and repair match cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/links/check.cpp", root, "check.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ compares indexed links with zero");
    }
  }
  pl::Session s;
  const auto unstable = std::string(moved).insert(moved.find("next"), "volatile ");
  const auto text = unstable + "int f(struct List *saved) { return saved->items[0].next != 0; }";
  source(s, file, text);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == text.rfind("next"), "volatile links remain outside ordinary pointer reads");

  // #4667. A long but shallow index must not change how the suffix
  // after ']' is parsed. Check only the front end, without running a link walk.
  std::string sum = "0";
  for (unsigned terms = 1; terms < 128; terms *= 2) sum = "(" + sum + " + " + sum + ")";
  const std::string declarations =
      "typedef int (*Step)(int); struct Node { struct Node *next; Step step; }; "
      "struct Table { struct Node items[2]; }; ";
  for (const auto& index : {std::string("0"), sum}) {
    const auto prefix = declarations + "int test(struct Table *p) { return p->items[" + index + "].next->";
    source(s, file, prefix + "next == 0; }");
    check(!s.get<pl::TuFront>(tu).has_errors(), prefix + "next == 0");
    for (auto suffix : {"next + 1 == 0", "step + 1 == 0"}) {
      source(s, file, prefix + suffix + "; }");
      check(s.get<pl::TuFront>(tu).has_errors(), prefix + suffix);
    }
  }
}

// #4692. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3, 6.5.3.2 and 6.5.16.1.
// A const table or pointer still permits a store through the loaded int *.
void indexed_pointer_field_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/ports/use.c";
  constexpr auto header = "/ports/table.h";
  const std::string root = "#include \"table.h\"\nint write_port(void) { *table.ports[0].target = 19; return 0; }\n";
  const auto layout = [](std::string_view field, bool moved = false, bool frozen = false) {
    return std::format("struct Port {{ {}{}; }};\nstruct Table {{ {}struct Port ports[2]; }};\n"
                       "extern {}struct Table table;\n",
                       moved ? "int pad; " : "", field, moved ? "int count; " : "", frozen ? "const " : "");
  };
  const auto first = layout("int *target");
  const auto moved = layout("int *target", true);
  const auto inspect = [&](pl::Session& s, const std::string& records, unsigned ordinal, ast::Cv cv) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto table = std::ranges::find(unit.entities, std::string_view("table"), &pl::Entity::name);
    if (unit.front_failed || table == unit.entities.end() || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, integer);
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (store.op != ast::AssignOp::assign || store.info.type != integer || !tree.is<ast::Unary>(store.lhs.id) ||
        !tree.is<ast::Literal>(store.rhs.id) ||
        ast::int_bits(in, tree.get<ast::Literal>(store.rhs.id).value) != ast::Bits128{19, 0})
      return false;
    const auto lhs = tree.get<ast::Unary>(store.lhs.id);
    if (lhs.op != ast::UnaryOp::deref || lhs.info.type != integer || lhs.info.category != ast::ValueCategory::lvalue ||
        !tree.is<ast::ImplicitConversion>(lhs.operand.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(lhs.operand.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != pointer ||
        !tree.is<ast::Member>(read.operand.id)) return false;
    const auto target = tree.get<ast::Member>(read.operand.id);
    if (target.arrow || target.field != ordinal || target.member == ast::EntityId::none ||
        target.info.category != ast::ValueCategory::lvalue || target.info.type != ast::with_cv(pointer, cv) ||
        !tree.is<ast::Unary>(target.object.id)) return false;
    const auto port = tree.get<ast::Unary>(target.object.id);
    if (port.op != ast::UnaryOp::deref || !tree.is<ast::Binary>(port.operand.id)) return false;
    const auto add = tree.get<ast::Binary>(port.operand.id);
    if (add.op != ast::BinaryOp::add || !tree.is<ast::ImplicitConversion>(add.lhs.id)) return false;
    const auto decay = tree.get<ast::ImplicitConversion>(add.lhs.id);
    if (decay.conversion != ast::ConversionKind::array_to_pointer || !tree.is<ast::Member>(decay.operand.id))
      return false;
    const auto ports = tree.get<ast::Member>(decay.operand.id);
    if (ports.arrow || ports.field != ordinal || !tree.is<ast::DeclRef>(ports.object.id) ||
        tree.get<ast::DeclRef>(ports.object.id).entity != table->id) return false;
    const auto base = fn.body_offset + stmts.front().at + expr.at + discard.operand.at;
    const auto at = [&](ast::u32 offset) { return s.byte_offset(tu, {fn.item, base + offset}); };
    if (at(store.lhs.at) != root.find('*') || at(store.lhs.at + lhs.operand.at) != root.find("table.ports") ||
        at(store.rhs.at) != root.find("19")) return false;
    for (auto name : {"ports", "target"}) {
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find(name))});
      if (!site || site->path != header || site->offset != records.find(name)) return false;
    }

    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::load) != 1 || count(ir::Op::store) != 1 || count(ir::Op::ptr_add) != 1 ||
        count(ir::Op::copy)) return false;
    const auto write = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::store, &ir::Node::op) - graph.nodes.begin());
    const auto args = graph.operands_of(write);
    if (args.size() != 3 || graph.value(args[1]).type != ir::Ty::of(pointer) ||
        graph.value(args[2]).type != ir::Ty::of(integer)) return false;
    const auto load = ir::NodeId(graph.value(args[1]).def);
    if (graph.node(load).op != ir::Op::load || graph.operands_of(load).size() != 2 ||
        ((graph.node(load).flags | graph.node(write).flags) & ir::bit(ir::Flag::volatile_))) return false;
    auto address = graph.operands_of(load)[1];
    const auto project = [&](auto expected) {
      const auto node = ir::NodeId(graph.value(address).def);
      const auto path = graph.imms_of(node);
      if (graph.node(node).op != ir::Op::ptr_member || path.size() != 3 || path[2] != expected) return false;
      address = graph.operands_of(node).front();
      return true;
    };
    if (!project(ir::encode({ir::Step::field, ordinal}))) return false;
    const auto index = ir::NodeId(graph.value(address).def);
    if (graph.node(index).op != ir::Op::ptr_add) return false;
    address = graph.operands_of(index).front();
    if (!project(ir::encode({ir::Step::elem, 0})) || !project(ir::encode({ir::Step::field, ordinal}))) return false;
    const auto global = ir::NodeId(graph.value(address).def);
    return graph.node(global).op == ir::Op::global && graph.imms_of(global).size() == 1 &&
           graph.imms_of(global).front() == std::to_underlying(table->id);
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "ports.o", {}, config);
      const auto verify = [&](const std::string& records, unsigned ordinal, ast::Cv cv, std::string_view error = {}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "ports.o", {}, config);
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), records);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (error.empty())
            check(!front.has_errors() && native.object && inspect(*s, records, ordinal, cv), records);
          else
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find(error), records);
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "the indirect store agrees cold and resident after header edits");
      };
      verify(first, 0, ast::Cv::none);
      const auto before = warm.get<pl::Tu>({tu}).object;
      verify(moved, 1, ast::Cv::none);
      check(before && warm.get<pl::Tu>({tu}).object != before, "moving both fields changes the target address");
      verify(layout("int *const target"), 0, ast::Cv::const_);
      verify(layout("int *target", false, true), 0, ast::Cv::const_);
      verify(layout("const int *target"), 0, ast::Cv::none, "=");
      for (auto field : {"int *volatile target", "volatile int *target", "int target", "int *other"})
        verify(layout(field), 0, ast::Cv::none, "target");
      verify(first, 0, ast::Cv::none);
      check(before && warm.get<pl::Tu>({tu}).object == before, "repair restores the original indirect store");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/ports/use.cpp", root, "ports.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), layout("int *target", true, true));
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ also permits storing through a const table");
    }
  }
  pl::Session s;
  source(s, file, "struct Port { int *target; }; struct Table { struct Port ports[2]; }; "
                  "static int gate; static struct Table table = { .ports[0].target = &gate }; "
                  "int main(void) { *table.ports[0].target = 19; return gate != 19; }");
  check(image(s).has_value(), "link the static initializer relocation, indirect store and read of its destination");
  const auto hidden = first + "int f(int table) { *table.ports[0].target = 19; return 0; }";
  source(s, file, hidden);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == hidden.rfind("table."), "a parameter hides the file-scope table");
}

// #4683. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3 and 6.5.3.2.
// &a[i] computes a pointer even when i is the one-past index.
void indexed_member_addresses() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/field-address/use.c";
  constexpr auto header = "/field-address/grid.h";
  const std::string root =
      "#include \"grid.h\"\n"
      "int locate(const struct Grid *p, int r, int c) {\n"
      "  const unsigned short *slot = &p->keys[r++][c++]; return slot == 0; }\n"
      "struct Line { int tag; int cells[3]; };\n"
      "int past(void) { struct Line a; int *end = &a.cells[3]; return end == 0; }\n";
  const std::string first = "struct Grid { int tag; unsigned short keys[2][3]; };\n";
  const std::string moved = "struct Grid { int pad; int tag; unsigned short keys[2][7]; };\n";
  const std::string missing = "struct Grid { int pad; int tag; unsigned short other[2][7]; };\n";
  const auto inspect = [&](pl::Session& s, unsigned stride, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!cpp) {
        const auto slots = in.seqs.elements(fn.body.locals);
        const auto element = i ? ast::builtin(in, ast::Builtin::int_) :
                                 ast::builtin(in, ast::Builtin::unsigned_short, ast::Cv::const_);
        const auto pointer = ast::pointer_to(in, element);
        if (slots.size() != (i ? 2u : 4u) || slots.back().type != pointer ||
            !tree.is<ast::LocalVar>(slots.back().decl)) return false;
        const auto init = tree.get<ast::LocalVar>(slots.back().decl).init;
        if (!tree.is<ast::Unary>(init.id)) return false;
        const auto address = tree.get<ast::Unary>(init.id);
        if (address.op != ast::UnaryOp::address_of || address.info.type != pointer || address.operand.at != 1 ||
            !tree.is<ast::Unary>(address.operand.id)) return false;
        const auto slot = tree.get<ast::Unary>(address.operand.id);
        if (slot.op != ast::UnaryOp::deref || slot.info.category != ast::ValueCategory::lvalue ||
            slot.info.type != element || !tree.is<ast::Binary>(slot.operand.id)) return false;
        const auto add = tree.get<ast::Binary>(slot.operand.id);
        if (add.op != ast::BinaryOp::add || add.info.type != pointer || !tree.is<ast::ImplicitConversion>(add.lhs.id))
          return false;
        const auto decay = tree.get<ast::ImplicitConversion>(add.lhs.id);
        if (decay.conversion != ast::ConversionKind::array_to_pointer || decay.info.type != pointer) return false;
        if (!i) {
          if (!tree.is<ast::Unary>(decay.operand.id) || tree.get<ast::Unary>(decay.operand.id).op != ast::UnaryOp::deref)
            return false;
          const auto field = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find("keys"))});
          if (!field || field->path != header || field->offset != (stride == 6 ? first : moved).find("keys")) return false;
        } else if (!tree.is<ast::Member>(decay.operand.id) || tree.get<ast::Member>(decay.operand.id).arrow)
          return false;
      }
      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != (i ? 1 : 2) ||
          std::ranges::count(graph.nodes, ir::Op::add, &ir::Node::op) != (i ? 0 : 2)) return false;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::load) continue;
        const auto addr = graph.value(graph.operands_of(n)[1]);
        if (!addr.param && graph.node(ir::NodeId(addr.def)).op == ir::Op::ptr_add) return false;
      }
      if (i) continue;
      const auto& lowered = s.get<pl::Lower>(key);
      if (!lowered.body) return false;
      const auto& body = lowered.body->f;
      bool scaled = false;
      for (ast::u32 n = 0; n < body.nodes.size(); ++n) {
        const auto id = ir::NodeId(n);
        if (body.node(id).op == l2::Op::load && body.type(body.result(id)) == l2::Type::i16) return false;
        if (body.node(id).op != l2::Op::mul) continue;
        for (auto arg : body.operands_of(id)) {
          const auto value = body.value(arg);
          if (value.param || body.nodes[value.def].op != l2::Op::const_) continue;
          const auto imms = body.imms_of(ir::NodeId(value.def));
          if (!imms.empty() && imms.front() == stride) scaled = true;
        }
      }
      if (!scaled) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&first, &moved, &missing, &moved, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("keys"), "missing matrix at the address operand");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &first ? 6 : 14, false),
                  "indexed addresses preserve const, row stride and one update per index without an element load");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "matrix layout, removal and repair match cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/field-address/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
      check(cpp.get<pl::Tu>({tu}).object && inspect(cpp, 14, true), "C++ computes both addresses without reading");
    }
  }
  pl::Session s;
  const std::string line = "struct Line { int cells[3]; }; ";
  source(s, file, line + "int read(const int *); int f(struct Line *p) { return read(&p->cells[1]); }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "qualification conversion applies to a selected element address");
  for (const auto& [text, anchor] : {
           std::pair{line + "int f(const struct Line *p) { int *q = &p->cells[0]; return 0; }", '&'},
           std::pair{first + "int f(struct Grid *p) { unsigned short *q = &p->keys[1]; return 0; }", '['}}) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(anchor), text);
  }
}

// #4635. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3 and 6.5.6.
// The first subscript selects an entire row. Only the second reads a byte.
void integer_array_member_reads() {
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/lookup/use.c";
  constexpr auto header = "/lookup/grid.h";
  const std::string root =
      "#include \"grid.h\"\n"
      "int lookup(const struct Grid *p, int *values, int r, int c) { return values[p->keys[r++][c++]]; }\n";
  const std::string initial = "struct Grid { int tag; unsigned char keys[2][3]; };\n";
  const std::string wider = "struct Grid { int tag; unsigned char keys[2][7]; };\n";
  const std::string missing = "struct Grid { int tag; unsigned char other[2][7]; };\n";
  const auto inspect = [](pl::Session& s, unsigned stride) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const pl::FnKey key{tu, unit.functions.front().entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    if (std::ranges::count(graph.nodes, ir::Op::add, &ir::Node::op) != 2 ||
        std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != 3) return false;
    const auto& lowered = s.get<pl::Lower>(key);
    if (!lowered.body) return false;
    const auto& body = lowered.body->f;
    unsigned bytes = 0, extensions = 0;
    bool scaled = false;
    for (unsigned i = 0; i < body.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      const auto op = body.node(id).op;
      if (op == l2::Op::load && body.type(body.result(id)) == l2::Type::i8) ++bytes;
      if (op == l2::Op::zext) {
        const auto arg = body.operands_of(id).front();
        const auto value = body.value(arg);
        if (body.type(arg) == l2::Type::i8 && !value.param && body.nodes[value.def].op == l2::Op::load)
          ++extensions;
      }
      if (op != l2::Op::mul) continue;
      for (auto arg : body.operands_of(id)) {
        const auto value = body.value(arg);
        if (value.param || body.nodes[value.def].op != l2::Op::const_) continue;
        const auto imms = body.imms_of(ir::NodeId(value.def));
        if (!imms.empty() && imms.front() == stride) scaled = true;
      }
    }
    return scaled && bytes == 1 && extensions == 1;
  };
  pl::Session warm;
  source(warm, file, root);
  for (auto text : {&initial, &wider, &missing, &wider, &initial}) {
    pl::Session cold;
    source(cold, file, root);
    for (auto s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(pp::path_id(header), *text);
      const auto& front = s->get<pl::TuFront>(tu);
      const auto& native = s->get<pl::Tu>({tu});
      if (text == &missing)
        check(front.has_errors() && !native.object && !front.messages.empty() &&
              front.messages.front().offset == root.find("keys"), "missing matrix diagnosed at its name");
      else
        check(!front.has_errors() && native.object && inspect(*s, text == &wider ? 7 : 3),
              "each index advances once and one zero-extended byte from the selected row indexes values");
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "row stride edits, member removal and repair match cold compilation");
  }
  pl::Session s;
  source(s, file, "struct Row { short cells[3]; }; int read(int i) { struct Row a = {}; return a.cells[i]; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "dot reads a narrow integer array element");
  source(s, file, initial + "int read(const struct Grid *p) { return (p->keys[1][2]); }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "parenthesizing the fully indexed element preserves the read");
  source(s, file, "struct Grid { int keys[2][3]; }; int f(struct Grid *p) { p->keys[1][2] = 9; return 0; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "an ungrouped double subscript selects a writable int");
  // Row decay on a pointer assignment RHS does not extend grouped element access.
  // Grouping an intermediate row must not bypass the restrictions on matrix writes.
  for (const auto text : {
           "struct Grid { unsigned char keys[2][3]; }; int f(const struct Grid *p) { return (p->keys[1])[2]; }",
           "struct Grid { unsigned char keys[2][3]; }; int f(volatile struct Grid *p) { return p->keys[1][2]; }",
           "struct Grid { volatile unsigned char keys[2][3]; }; int f(struct Grid *p) { return p->keys[1][2]; }",
           "struct Grid { int keys[2][3]; }; int f(volatile struct Grid *p) { return (p->keys[1])[2]; }",
           "struct Grid { int keys[2][3]; }; int f(struct Grid *p) { (p->keys[1])[2] = 9; return 0; }",
           "struct Grid { int keys[2][3]; }; int f(struct Grid *p) { (p->keys[1])[2]++; return 0; }",
           "struct Grid { int keys[2][3]; }; int f(struct Grid *p) { (p->keys[1])[2] += 9; return 0; }"}) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && !s.get<pl::Tu>({tu}).object, text);
  }
  // N3096 §6.7.6.2 requires a complete element type for the outer array.
  source(s, file, "struct Grid { int keys[2][]; }; int f(struct Grid *p) { return p->keys[1][2]; }");
  check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object,
        "a matrix with an incomplete row cannot supply an element");
}

// #4713. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3 and 6.5.16.1–2.
void integer_matrix_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/matrix-store/use.c";
  constexpr auto header = "/matrix-store/grid.h";
  const std::string include = "#include \"grid.h\"\n";
  const auto root = include +
      "void put(struct Grid *p, int i, int j, int v) { p->cells[i++][--j] = (unsigned char)v; }\n"
      "void add(struct Grid *p, int i, int j, int v) { p->cells[i++][--j] += v; }\n";
  const std::string first = "struct Grid { unsigned char cells[5][5]; };\n";
  const std::string moved = "struct Grid { int pad; unsigned char cells[5][9]; };\n";
  const auto frozen = include + "void f(const struct Grid *p) { p->cells[0][0] += 1; }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto cols = layout == first ? 5u : 9u;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!cpp) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.size() != 1 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
          return false;
        const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
        if (store.op != (i ? ast::AssignOp::add : ast::AssignOp::assign) || store.info.type != byte ||
            store.info.category != ast::ValueCategory::prvalue || store.computation != (i ? integer : byte) ||
            !tree.is<ast::Unary>(store.lhs.id)) return false;
        const auto cell = tree.get<ast::Unary>(store.lhs.id);
        if (cell.op != ast::UnaryOp::deref || cell.info.type != byte ||
            cell.info.category != ast::ValueCategory::lvalue || !tree.is<ast::Binary>(cell.operand.id)) return false;
        const auto column = tree.get<ast::Binary>(cell.operand.id);
        if (column.op != ast::BinaryOp::add || !tree.is<ast::Unary>(column.rhs.id) ||
            tree.get<ast::Unary>(column.rhs.id).op != ast::UnaryOp::pre_dec ||
            !tree.is<ast::ImplicitConversion>(column.lhs.id)) return false;
        const auto decay = tree.get<ast::ImplicitConversion>(column.lhs.id);
        if (decay.conversion != ast::ConversionKind::array_to_pointer || decay.info.type != ast::pointer_to(in, byte) ||
            !tree.is<ast::Unary>(decay.operand.id)) return false;
        const auto row = tree.get<ast::Unary>(decay.operand.id);
        if (row.op != ast::UnaryOp::deref || !in.types.is<ast::TArray>(row.info.type) ||
            !tree.is<ast::Binary>(row.operand.id)) return false;
        const auto array = in.types.get<ast::TArray>(row.info.type);
        const auto select = tree.get<ast::Binary>(row.operand.id);
        if (array.elem != byte || ast::int_bits(in, array.bound) != ast::Bits128{cols, 0} ||
            select.op != ast::BinaryOp::add || !tree.is<ast::Unary>(select.rhs.id) ||
            tree.get<ast::Unary>(select.rhs.id).op != ast::UnaryOp::post_inc ||
            !tree.is<ast::ImplicitConversion>(select.lhs.id)) return false;
        const auto matrix = tree.get<ast::ImplicitConversion>(select.lhs.id);
        if (matrix.conversion != ast::ConversionKind::array_to_pointer || !tree.is<ast::Member>(matrix.operand.id) ||
            tree.get<ast::Member>(matrix.operand.id).field != (layout == first ? 0u : 1u)) return false;
        const auto written = i ? root.rfind("p->cells") : root.find("p->cells");
        const auto at = fn.body_offset + stmts.front().at + expr.at + discard.operand.at + store.lhs.at;
        const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(written + 3)});
        if (!site || site->path != header || site->offset != layout.find("cells") ||
            s.byte_offset(tu, {fn.item, at}) != written ||
            s.byte_offset(tu, {fn.item, at + tree.width(store.lhs.id) - 1}) != root.find("j]", written) + 1)
          return false;
      }

      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
      if (count(ir::Op::ptr_add) != 2 || count(ir::Op::copy) || count(ir::Op::add) != 1 + i ||
          count(ir::Op::sub) != 1) return false;
      const auto groups = count(ir::Op::useq__begin);
      if ((cpp ? groups != 0 : groups == 0) || groups != count(ir::Op::useq__next) ||
          groups != count(ir::Op::useq__end)) return false;
      unsigned reads = 0, writes = 0;
      std::optional<ir::ValueId> address;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(node).op;
        if (op != ir::Op::load && op != ir::Op::store) continue;
        const auto operands = graph.operands_of(node);
        const auto destination = graph.value(operands[1]);
        if (destination.param || graph.node(ir::NodeId(destination.def)).op != ir::Op::ptr_add) continue;
        if (destination.type != ir::Ty::of(ast::pointer_to(in, byte))) return false;
        if (op == ir::Op::load) {
          if (writes || graph.value(graph.results_of(node).back()).type != ir::Ty::of(byte)) return false;
          address = operands[1];
          ++reads;
        } else {
          if (reads != i || (address && *address != operands[1]) ||
              graph.value(operands.back()).type != ir::Ty::of(byte)) return false;
          ++writes;
        }
      }
      if (reads != i || writes != 1) return false;
      const auto& lowered = s.get<pl::Lower>(key);
      if (!lowered.body) return false;
      const auto& native = lowered.body->f;
      bool scaled = false, narrowed = false;
      for (ast::u32 n = 0; n < native.nodes.size(); ++n) {
        const auto node = ir::NodeId(n);
        if (native.node(node).op == l2::Op::store) {
          const auto value = native.operands_of(node).back();
          if (native.type(value) != l2::Type::i8 || native.value(value).param) continue;
          const auto cast = ir::NodeId(native.value(value).def);
          narrowed = native.node(cast).op == l2::Op::trunc &&
              native.type(native.operands_of(cast).front()) == l2::Type::i32;
        }
        if (native.node(node).op != l2::Op::mul) continue;
        for (auto operand : native.operands_of(node)) {
          const auto value = native.value(operand);
          if (value.param || native.nodes[value.def].op != l2::Op::const_) continue;
          const auto imms = native.imms_of(ir::NodeId(value.def));
          if (!imms.empty() && imms.front() == cols) scaled = true;
        }
      }
      if (!scaled || !narrowed) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (error.empty()) check(object(*s) && inspect(*s, layout, false), layout);
          else check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                     front.messages.front().offset == text.find(error), text);
        }
        check(object(warm) == object(fresh), "matrix stores agree cold and resident across layout edits");
      };
      verify(root, first);
      const auto before = object(warm);
      verify(root, moved);
      check(before && before != object(warm), "the byte matrix shifts and its row stride changes");
      verify(root, "struct Grid { unsigned char other[5][5]; };\n", "cells");
      verify(root, "struct Grid { const unsigned char cells[5][5]; };\n", "=");
      verify(root, "struct Grid { volatile unsigned char cells[5][5]; };\n", "cells");
      verify(frozen, first, "+=");
      verify(root, first);
      check(before && before == object(warm), "repair restores both matrix element stores");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first);
      cpp.set_source(tu, "/matrix-store/use.cpp", root, "use.o", {}, config);
      check(object(cpp) && inspect(cpp, first, true), "C++ updates both indices once with sequenced subscripts");
    }
  }
}

// #4689. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3 and 6.5.16.1.
// Selecting a row computes its address. Only the unsigned index field is read.
void integer_matrix_row_assignment() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/row-decay/use.c";
  constexpr auto header = "/row-decay/grid.h";
  const auto program = [](std::string_view receiver, std::string_view element) {
    return std::format("#include \"grid.h\"\nint select_row({}struct Grid *p) {{ "
                       "{} *row; row = p->keys[p->which]; return row == 0; }}\n", receiver, element);
  };
  const auto plain = program("", "short");
  const auto from_const = program("const ", "const short");
  const auto to_const = program("", "const short");
  const std::string first = "struct Grid { unsigned which; short keys[2][3]; };\n";
  const std::string taller = "struct Grid { unsigned which; short keys[5][3]; };\n";
  const std::string wider = "struct Grid { unsigned which; short keys[5][7]; };\n";
  const std::string frozen = "struct Grid { unsigned which; const short keys[5][7]; };\n";
  const std::string unstable = "struct Grid { unsigned which; volatile short keys[5][7]; };\n";
  const std::string missing = "struct Grid { unsigned which; short values[5][7]; };\n";
  const auto inspect = [&](pl::Session& s, const std::string& text, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto cv = text == plain ? ast::Cv::none : ast::Cv::const_;
    const auto element = ast::builtin(in, ast::Builtin::short_, cv);
    const auto pointer = ast::pointer_to(in, element);
    if (slots.size() != 2 || slots[1].type != pointer || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 3 || !tree.is<ast::ExprStmt>(stmts[1].id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts[1].id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (store.op != ast::AssignOp::assign || store.info.type != pointer || !tree.is<ast::LocalRef>(store.lhs.id) ||
        tree.get<ast::LocalRef>(store.lhs.id).local != 1 || !tree.is<ast::ImplicitConversion>(store.rhs.id))
      return false;
    const auto decay = tree.get<ast::ImplicitConversion>(store.rhs.id);
    if (decay.conversion != ast::ConversionKind::array_to_pointer || decay.info.type != pointer ||
        !tree.is<ast::Unary>(decay.operand.id)) return false;
    const auto row = tree.get<ast::Unary>(decay.operand.id);
    if (row.op != ast::UnaryOp::deref || row.info.category != ast::ValueCategory::lvalue ||
        !tree.is<ast::Binary>(row.operand.id)) return false;
    const auto add = tree.get<ast::Binary>(row.operand.id);
    if (add.op != ast::BinaryOp::add || !tree.is<ast::ImplicitConversion>(add.lhs.id)) return false;
    const auto matrix = tree.get<ast::ImplicitConversion>(add.lhs.id);
    if (matrix.conversion != ast::ConversionKind::array_to_pointer || !tree.is<ast::Member>(matrix.operand.id))
      return false;
    const auto field = tree.get<ast::Member>(matrix.operand.id);
    const auto cols = layout == first || layout == taller ? 3u : 7u;
    const auto rows = layout == first ? 2u : 5u;
    if (field.field != 1 || !field.arrow || !in.types.is<ast::TArray>(field.info.type) ||
        !in.types.is<ast::TArray>(row.info.type)) return false;
    const auto outer = in.types.get<ast::TArray>(field.info.type);
    const auto inner = in.types.get<ast::TArray>(row.info.type);
    if (ast::int_bits(in, outer.bound) != ast::Bits128{rows, 0} ||
        ast::int_bits(in, inner.bound) != ast::Bits128{cols, 0}) return false;
    const auto rhs = fn.body_offset + stmts[1].at + expr.at + discard.operand.at + store.rhs.at;
    if (s.byte_offset(tu, {fn.item, rhs}) != text.find("p->keys") ||
        s.byte_offset(tu, {fn.item, rhs + tree.width(store.rhs.id) - 1}) != text.find(']')) return false;
    for (auto name : {"keys", "which"}) {
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(text.find(name))});
      if (!site || site->path != header || site->offset != layout.find(name)) return false;
    }

    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::ptr_add) != 1 || count(ir::Op::copy)) return false;
    unsigned indices = 0, stores = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      const auto op = graph.node(n).op;
      if (op != ir::Op::load && op != ir::Op::store) continue;
      const auto args = graph.operands_of(n);
      if (op == ir::Op::load) {
        const auto address = ir::NodeId(graph.value(args[1]).def);
        if (graph.node(address).op == ir::Op::ptr_add) return false;
        if (graph.node(address).op != ir::Op::ptr_member) continue;
        const auto path = graph.imms_of(address);
        if (path.size() != 3 || path[2] != ir::encode({ir::Step::field, 0}) ||
            graph.value(graph.results_of(n).back()).type != ir::Ty::of(ast::builtin(in, ast::Builtin::unsigned_int)))
          return false;
        ++indices;
      } else if (graph.value(args.back()).type == ir::Ty::of(pointer)) {
        const auto projected = ir::NodeId(graph.value(args.back()).def);
        const auto path = graph.imms_of(projected);
        if (graph.node(projected).op != ir::Op::ptr_member || path.size() != 3 ||
            path[2] != ir::encode({ir::Step::elem, 0})) return false;
        const auto selected = graph.operands_of(projected).front();
        if (graph.node(ir::NodeId(graph.value(selected).def)).op != ir::Op::ptr_add ||
            graph.value(selected).type != ir::Ty::of(add.info.type)) return false;
        ++stores;
      }
    }
    const auto& lowered = s.get<pl::Lower>(key);
    if (indices != 1 || stores != 1 || !lowered.body) return false;
    const auto& body = lowered.body->f;
    bool scaled = false;
    for (ast::u32 i = 0; i < body.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      if (body.node(id).op == l2::Op::load && body.type(body.result(id)) == l2::Type::i16) return false;
      if (body.node(id).op != l2::Op::mul) continue;
      for (auto arg : body.operands_of(id)) {
        const auto value = body.value(arg);
        if (value.param || body.nodes[value.def].op != l2::Op::const_) continue;
        const auto imms = body.imms_of(ir::NodeId(value.def));
        if (!imms.empty() && imms.front() == 2 * cols) scaled = true;
      }
    }
    return scaled;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& s, const std::string& text, const std::string& layout) {
        s.set_source(tu, file, text, "row.o", {}, config);
        s.db().set<pp::FileContent>(pp::path_id(header), layout);
      };
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          install(*s, text, layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (error.empty()) check(!front.has_errors() && native.object && inspect(*s, text, layout), text);
          else check(front.has_errors() && !native.object && !front.messages.empty() &&
                     front.messages.front().offset == text.find(error), text);
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "matrix assignment agrees cold and resident through layout edits and repair");
      };
      verify(plain, first);
      const auto before = warm.get<pl::Tu>({tu}).object;
      verify(plain, taller);
      verify(plain, wider);
      verify(plain, missing, "keys");
      verify(plain, unstable, "keys");
      verify(plain, frozen, "p->keys");
      verify(to_const, frozen);
      verify(from_const, wider);
      verify(program("const ", "short"), wider, "p->keys");
      verify(program("", "unsigned short"), wider, "p->keys");
      verify(plain, first);
      check(before && before == warm.get<pl::Tu>({tu}).object, "repair restores the original row stride and object");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/row-decay/use.cpp", from_const, "row.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), wider);
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ retains qualification when assigning the selected row");
    }
  }
  pl::Session s;
  for (auto update : {" = 9", "++", " += 1"}) {
    const auto text = first + "int f(struct Grid *p) { (p->keys[p->which])[0]" + update + "; return 0; }";
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset >= text.find("(p->keys") &&
          front.messages.front().offset <= text.find(';', text.find("(p->keys")), text);
  }
}

// #4697. N3096 §§6.3.2.1, 6.5.2.1–3 and 6.5.3.4.
void matrix_row_size_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/row-size/grid.h";
  const std::string initial = "struct Grid { short rows[2][3]; };\n";
  const std::string taller = "struct Grid { short rows[5][3]; };\n";
  const std::string wider = "struct Grid { short rows[5][7]; };\n";
  const std::string sink = "void consume(void *, unsigned long);\n";
  const auto program = [](std::string_view row) {
    return std::format("#include \"grid.h\"\nint measure(struct Grid *r, void *out, int i) {{ "
                       "consume(out, sizeof({})); return i; }}", row);
  };
  const auto plain = program("r->rows[0]");
  const auto grouped = program("((r->rows[i++]))");
  const std::string assigned =
      "#include \"grid.h\"\nvoid send(struct Grid *r) { short *p; p = r->rows[0]; consume(p, sizeof(r->rows[0])); }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& text,
                           unsigned bytes, bool converted) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto consumer = std::ranges::find(unit.entities, std::string_view("consume"), &pl::Entity::name);
    if (unit.functions.size() != 1 || consumer == unit.entities.end()) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts[0].id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts[0].id).expr;
    if (!tree.is<ast::Call>(expr.id)) return false;
    const auto call = tree.get<ast::Call>(expr.id);
    const auto args = tree.children(call.args);
    if (call.function != consumer->id || args.size() != 2) return false;
    const auto size_type = ast::builtin(in, target.size_type);
    const auto formal = converted ? ast::builtin(in, ast::Builtin::int_) : size_type;
    auto operand = args[1].id;
    if (converted) {
      if (!tree.is<ast::ImplicitConversion>(operand)) return false;
      const auto cast = tree.get<ast::ImplicitConversion>(operand);
      if (cast.conversion != ast::ConversionKind::integral || cast.info.type != formal) return false;
      operand = cast.operand.id;
    }
    if (!tree.is<ast::Literal>(operand)) return false;
    const auto size = tree.get<ast::Literal>(operand);
    const auto base = fn.body_offset + stmts[0].at + expr.at + args[1].at;
    if (size.info.type != size_type || size.value != ast::int_value(in, target, size_type, bytes) ||
        s.byte_offset(tu, {fn.item, base}) != text.find("sizeof") ||
        s.byte_offset(tu, {fn.item, base + tree.width(args[1].id) - 1}) != text.find("); return") - 1)
      return false;

    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    // Only out and the returned i are read. Neither the receiver nor the index is evaluated.
    if (count(ir::Op::call) != 1 || count(ir::Op::load) != 2 || count(ir::Op::add) ||
        count(ir::Op::ptr_member) || count(ir::Op::ptr_add) || count(ir::Op::useq__begin)) return false;
    const auto node = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
    const auto inputs = graph.operands_of(node);
    if (inputs.size() != 3 || graph.value(inputs[2]).param ||
        graph.value(inputs[2]).type != ir::Ty::of(formal)) return false;
    auto definition = ir::NodeId(graph.value(inputs[2]).def);
    if (converted) {
      const auto source = graph.operands_of(definition);
      if (graph.node(definition).op != ir::Op::iconv || source.size() != 1 ||
          graph.value(source.front()).type != ir::Ty::of(size_type) || graph.value(source.front()).param) return false;
      definition = ir::NodeId(graph.value(source.front()).def);
    }
    const auto imms = graph.imms_of(definition);
    return graph.node(definition).op == ir::Op::const_ && imms.size() == 1 &&
        static_cast<ast::ConstId>(imms.front()) == size.value;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = profile;
      config.standard = ycxx::lex::SourceStandard::c23;
      const auto install = [&](pl::Session& s, const std::string& text, const std::string& declarations) {
        s.db().set<pp::FileContent>(pp::path_id(header), declarations);
        s.set_source(tu, "/row-size/use.c", text, "use.o", {}, config);
      };
      pl::Session warm;
      install(warm, assigned, initial + sink);
      check(object(warm).has_value(), "a row decays in the pointer assignment and keeps its bound under sizeof");
      const auto verify = [&](const std::string& text, const std::string& layout, unsigned bytes,
                              bool converted = false) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          install(*s, text, layout + (converted ? "void consume(void *, int);\n" : sink));
          check(object(*s) && inspect(*s, *target, text, bytes, converted), text);
        }
        check(object(warm) == object(cold), "the edited row size agrees with a fresh compilation");
      };
      verify(plain, initial, 6);
      verify(grouped, initial, 6);
      const auto before = object(warm);
      verify(grouped, taller, 6);
      verify(grouped, wider, 14);
      check(before && before != object(warm), "changing the inner bound changes the forwarded byte count");
      verify(grouped, wider, 14, true);
      const auto reject = [&](const std::string& text, const std::string& layout, std::string_view token) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          install(*s, text, layout + sink);
          const auto& front = s->get<pl::TuFront>(tu);
          check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                front.messages.front().offset == text.rfind(token), text);
        }
      };
      reject(grouped, "struct Grid { short other[5][7]; };\n", "rows");
      reject(program("r->rows[missing]"), initial, "missing");
      reject(program("r->rows[r]"), initial, "r]");
      reject(program("r->rows[out]"), initial, "[out]");
      verify(grouped, initial, 6);
      check(before && object(warm) == before, "repair restores the original unevaluated row argument");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), initial + sink);
      cpp.set_source(tu, "/row-size/use.cpp", grouped, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ accepts the grouped row with an unevaluated increment");
    }
  }
}

// #4706. N3096 §§6.3.2.1, 6.3.2.3, 6.5.2.1–3, 6.5.3.4 and 6.5.16.1.
// The evaluated row decays once. The row under sizeof keeps its entire bound.
void matrix_row_call_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/row-argument/use.c";
  constexpr auto header = "/row-argument/table.h";
  const std::string first = "struct Table { short grid[2][3]; };\n";
  const std::string wider = "struct Table { int pad; short grid[2][7]; };\n";
  const std::string erased = "void zero(void *, int, unsigned long);\n";
  const std::string typed = "void zero(short *, int, unsigned long);\n";
  const auto program = [](std::string_view arg, std::string_view cv = "", std::string_view index = "i") {
    return std::format("#include \"table.h\"\nvoid clear({}struct Table *p, int i) {{ "
                       "zero({}, 0, sizeof(p->grid[{}])); }}", cv, arg, index);
  };
  const auto grouped = program("(p->grid[i])");
  const auto bare = program("p->grid[i]");
  const auto effect = program("(p->grid[i++])", "", "i++");
  const auto missing = program("(p->grid[missing])");
  const auto wrong_index = program("(p->grid[p])");
  const auto frozen = program("(p->grid[i])", "const ");
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& text,
                           const std::string& layout, bool to_void) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto zero = std::ranges::find(unit.entities, std::string_view("zero"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 1 || zero == unit.entities.end()) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
    const bool increment = text == effect;
    if (increment ? !tree.is<ast::UnsequencedCall>(expr.id) : !tree.is<ast::Call>(expr.id)) return false;
    const auto args = tree.children(increment ? tree.get<ast::UnsequencedCall>(expr.id).args
                                             : tree.get<ast::Call>(expr.id).args);
    if (args.size() != 3 || !tree.is<ast::Literal>(args[2].id)) return false;
    const auto size = tree.get<ast::Literal>(args[2].id);
    const auto cols = layout == wider ? 7u : 3u;
    const auto element = ast::builtin(in, ast::Builtin::short_);
    const auto pointer = ast::pointer_to(in, element);
    const auto formal = to_void ? ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_)) : pointer;
    const auto at = fn.body_offset + stmts.front().at + expr.at;
    if (size.info.type != ast::builtin(in, target.size_type) ||
        size.value != ast::int_value(in, target, size.info.type, 2 * cols) ||
        s.byte_offset(tu, {fn.item, at + args[0].at}) != text.find("zero(") + 5 ||
        s.byte_offset(tu, {fn.item, at + args[0].at + tree.width(args[0].id) - 1}) != text.find(", 0") - 1 ||
        s.byte_offset(tu, {fn.item, at + args[2].at}) != text.find("sizeof")) return false;
    auto id = args[0].id;
    if (to_void) {
      if (!tree.is<ast::ImplicitConversion>(id)) return false;
      const auto convert = tree.get<ast::ImplicitConversion>(id);
      if (convert.conversion != ast::ConversionKind::pointer || convert.info.type != formal) return false;
      id = convert.operand.id;
    }
    if (!tree.is<ast::ImplicitConversion>(id)) return false;
    const auto decay = tree.get<ast::ImplicitConversion>(id);
    if (decay.conversion != ast::ConversionKind::array_to_pointer || decay.info.type != pointer) return false;
    id = decay.operand.id;
    if (text != bare) {
      if (!tree.is<ast::Paren>(id)) return false;
      const auto group = tree.get<ast::Paren>(id);
      if (group.info.category != ast::ValueCategory::lvalue || !in.types.is<ast::TArray>(group.info.type))
        return false;
      id = group.operand.id;
    }
    if (!tree.is<ast::Unary>(id)) return false;
    const auto row = tree.get<ast::Unary>(id);
    if (row.op != ast::UnaryOp::deref || !in.types.is<ast::TArray>(row.info.type) ||
        !tree.is<ast::Binary>(row.operand.id)) return false;
    const auto array = in.types.get<ast::TArray>(row.info.type);
    const auto add = tree.get<ast::Binary>(row.operand.id);
    if (array.elem != element || ast::int_bits(in, array.bound) != ast::Bits128{cols, 0} ||
        add.op != ast::BinaryOp::add || !tree.is<ast::ImplicitConversion>(add.lhs.id)) return false;
    const auto matrix = tree.get<ast::ImplicitConversion>(add.lhs.id);
    if (matrix.conversion != ast::ConversionKind::array_to_pointer || !tree.is<ast::Member>(matrix.operand.id) ||
        tree.get<ast::Member>(matrix.operand.id).field != (layout == wider ? 1u : 0u)) return false;
    if (increment && (!tree.is<ast::Unary>(add.rhs.id) ||
                      tree.get<ast::Unary>(add.rhs.id).op != ast::UnaryOp::post_inc)) return false;
    const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(text.find("grid"))});
    if (!site || site->path != header || site->offset != layout.find("grid")) return false;

    const pl::FnKey key{tu, fn.entity};
    const auto& lowered = s.get<pl::FunctionIr>(key);
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::call) != 1 || count(ir::Op::ptr_add) != 1 || count(ir::Op::copy) ||
        count(ir::Op::load) != 2 || count(ir::Op::add) != (increment ? 1 : 0)) return false;
    const auto node = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
    const auto inputs = graph.operands_of(node);
    if (inputs.size() != 4 || graph.imms_of(node).empty() ||
        graph.imms_of(node).front() != std::to_underlying(zero->id) ||
        graph.value(inputs[1]).type != ir::Ty::of(formal) || graph.value(inputs[1]).param) return false;
    auto projection = ir::NodeId(graph.value(inputs[1]).def);
    if (to_void) {
      if (graph.node(projection).op != ir::Op::ptr_cast) return false;
      projection = ir::NodeId(graph.value(graph.operands_of(projection).front()).def);
    }
    const auto path = graph.imms_of(projection);
    if (graph.node(projection).op != ir::Op::ptr_member || path.size() != 3 ||
        path.back() != ir::encode({ir::Step::elem, 0})) return false;
    const auto selected = graph.operands_of(projection).front();
    if (graph.value(selected).type != ir::Ty::of(add.info.type) ||
        graph.node(ir::NodeId(graph.value(selected).def)).op != ir::Op::ptr_add) return false;
    const auto& native = s.get<pl::Lower>(key);
    if (!native.body) return false;
    const auto& body = native.body->f;
    bool scaled = false;
    for (ast::u32 n = 0; n < body.nodes.size(); ++n) {
      const auto op = ir::NodeId(n);
      if (body.node(op).op == l2::Op::load && body.type(body.result(op)) == l2::Type::i16) return false;
      if (body.node(op).op != l2::Op::mul) continue;
      for (auto arg : body.operands_of(op)) {
        const auto value = body.value(arg);
        if (value.param || body.nodes[value.def].op != l2::Op::const_) continue;
        const auto imms = body.imms_of(ir::NodeId(value.def));
        if (!imms.empty() && imms.front() == 2 * cols) scaled = true;
      }
    }
    return scaled;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, const std::string& prototype,
                              std::string_view error = {}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout + prototype);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty())
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.find(error), text);
          else if (text != frozen && (prototype == typed || prototype == erased))
            check(object(*s) && inspect(*s, *target, text, layout, prototype == erased), text);
          else
            check(object(*s).has_value(), text);
        }
        check(object(warm) == object(cold), "row call edits agree in fresh and resident sessions");
      };
      verify(grouped, first, erased);
      const auto before = object(warm);
      verify(grouped, wider, erased);
      check(before && before != object(warm), "moving and widening the matrix changes its row address and size");
      verify(effect, wider, erased);
      verify(bare, first, typed);
      verify(grouped, first, typed);
      for (auto signature : {"void zero(const short *, int, unsigned long);",
                             "void zero(const void *, int, unsigned long);"}) {
        verify(grouped, first, signature);
        verify(frozen, first, signature);
      }
      verify(frozen, first, typed, "(p->grid");
      verify(frozen, first, erased, "(p->grid");
      verify(grouped, first, "void zero(int *, int, unsigned long);", "(p->grid");
      verify(bare, first, "void zero(unsigned short *, int, unsigned long);", "p->grid");
      verify(grouped, "struct Table { short rows[2][3]; };\n", erased, "grid");
      verify(missing, first, erased, "missing");
      verify(wrong_index, first, erased, "p]");
      verify(grouped, first, erased);
      check(before && object(warm) == before, "repair restores the original grouped call and row stride");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first + erased);
      cpp.set_source(tu, "/row-argument/use.cpp", grouped, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ decays the grouped row while preserving its size under sizeof");
    }
  }
}

// #4594. N3096 §§6.2.1, 6.2.4, 6.3.2.1, 6.5.2.1, 6.5.16.1 and 6.7.10.
// The initializer reads the selected object once. Each declaration starts
// a distinct lifetime, while only the last copy is an assignment.
void record_copy_initializers() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/copy-init/use.c";
  constexpr auto header = "/copy-init/row.h";
  const std::string root = "#include \"row.h\"\n"
      "int shift(struct Row *dst, const struct Row *src, int i, int j) {\n"
      "  struct Row row = src[i++]; { struct Row other = row; dst[j] = other; } return i; }\n";
  const std::string initial = "struct Row { int key; int value; };\n";
  const std::string wide = "struct Row { int key; unsigned long value; };\n";
  const std::string locked = "struct Row { int key; const int value; };\n";
  const std::string unstable = "struct Row { int key; volatile int value; };\n";
  const auto inspect = [](pl::Session& s, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 6) return false;
    const auto record = ast::pointee_of(in, locals[0].type);
    const auto qualified = ast::with_cv(record, ast::Cv::const_);
    if (!in.types.is<ast::TClass>(record) || ast::pointee_of(in, locals[1].type) != qualified) return false;
    if (!cpp) {
      for (unsigned i : {4u, 5u}) {
        if (locals[i].type != record || (locals[i].flags & ast::local_flag::indeterminate) ||
            !tree.is<ast::LocalVar>(locals[i].decl)) return false;
        const auto decl = tree.get<ast::LocalVar>(locals[i].decl);
        if (decl.local != i || !tree.is<ast::ImplicitConversion>(decl.init.id)) return false;
        const auto value = tree.get<ast::ImplicitConversion>(decl.init.id);
        if (value.conversion != ast::ConversionKind::lvalue_to_rvalue || value.info.type != record ||
            value.info.category != ast::ValueCategory::prvalue) return false;
        if (i == 4) {
          if (!tree.is<ast::Unary>(value.operand.id)) return false;
          const auto element = tree.get<ast::Unary>(value.operand.id);
          if (element.op != ast::UnaryOp::deref || element.info.type != qualified ||
              element.info.category != ast::ValueCategory::lvalue || !tree.is<ast::Binary>(element.operand.id) ||
              tree.get<ast::Binary>(element.operand.id).op != ast::BinaryOp::add) return false;
        } else if (!tree.is<ast::LocalRef>(value.operand.id) ||
                   tree.get<ast::LocalRef>(value.operand.id).local != 4) return false;
      }
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::ptr_add) != 2 || count(ir::Op::add) != 1 || count(ir::Op::copy) != 3) return false;
    std::vector<ir::ValueId> slots;
    const auto nodes = graph.nodes_of(ir::BlockId{0});
    for (auto n : nodes) {
      if (graph.node(n).op != ir::Op::alloc) continue;
      const auto args = graph.imms_of(n);
      if (!args.empty() && args.front() == std::to_underlying(record)) slots.push_back(graph.results_of(n).back());
    }
    if (slots.size() != 2 || slots[0] == slots[1]) return false;
    unsigned copy = 0;
    for (auto n : nodes) {
      if (graph.node(n).op != ir::Op::copy) continue;
      const auto args = graph.operands_of(n);
      if (std::ranges::contains(args, slots[0]) != (copy != 2) ||
          std::ranges::contains(args, slots[1]) != (copy != 0)) return false;
      ++copy;
    }
    return copy == 3;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&initial, &wide, &locked, &unstable, &wide, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &locked || text == &unstable) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == (text == &locked ? root.rfind('=') : root.find("src[")),
                  "const subobjects block only assignment, volatile subobjects prevent the initial read");
          } else {
            check(!front.has_errors() && native.object && inspect(*s, false),
                  "indexed read, nested local initialization and final assignment preserve distinct storage");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "copy layout and qualification edits agree cold and resident through repair");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/copy-init/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), wide);
      check(inspect(cpp, true), "C++ trivial initialization and assignment use the same three copies");
    }
  }
  pl::Session s;
  source(s, file, locked + "void f(const struct Row *p) { struct Row a = p[0]; { struct Row b = a; } }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "const members can be initialized in both void body scopes");
  const auto reject = [&](const std::string& text, std::string_view site) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(site), text);
  };
  reject(initial + "struct Peer { int key; int value; }; int f(struct Peer *p) { struct Row a = p[0]; return 0; }", "p[");
  reject(initial + "int f(volatile struct Row *p) { struct Row a = p[0]; return 0; }", "p[");
  // Compile-only guard: the inner name is already in scope in its initializer.
  reject(initial + "int f(struct Row *p) { struct Row a = p[0]; { struct Row a = a; } return 0; }", "a;");
}

// #4670. N3096 §§6.3.2.1, 6.5.16 and 6.5.16.1. Initializing a
// const array is permitted, but copying over it must identify the field.
void named_record_assignments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/named-copy/use.c";
  constexpr auto header = "/named-copy/layout.h";
  const std::string root = "#include \"layout.h\"\n"
      "int f(void) { struct F r = {}; struct F s = {17}; r = s; s.key = 42; return r.key; }\n";
  const std::string initial = "struct F { int key; int values[3]; };\n";
  const std::string wide = "struct F { int key; int values[9]; };\n";
  const std::string locked = "struct F { int key; const int values[9]; };\n";
  const auto inspect = [](pl::Session& s) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    const auto locals = s.interners().seqs.elements(fn.body.locals);
    if (locals.size() != 2 || locals[0].type != locals[1].type) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    std::vector<ir::ValueId> slots;
    unsigned copies = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op == ir::Op::alloc) {
        const auto args = graph.imms_of(n);
        if (!args.empty() && args.front() == std::to_underlying(locals[0].type))
          slots.push_back(graph.results_of(n).back());
      }
      if (graph.node(n).op != ir::Op::copy) continue;
      const auto args = graph.operands_of(n);
      if (slots.size() != 2 || slots[0] == slots[1] || args.size() < 3 || args[1] != slots[0] || args[2] != slots[1])
        return false;
      ++copies;
    }
    return copies == 1;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&initial, &wide, &locked, &wide, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &locked) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("= s;") &&
                  front.messages.front().text == "C structure assignment requires a modifiable destination" &&
                  front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
                  front.messages.front().notes.front().source->file == header &&
                  front.messages.front().notes.front().source->first.line == 1 &&
                  front.messages.front().notes.front().source->first.column == locked.find("values") + 1,
                  "named assignment identifies the equals sign and the const array declaration");
          } else {
            check(!front.has_errors() && native.object && inspect(*s),
                  "the whole-object copy writes the first allocation from the second");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "named copies agree with cold compilation after resizing, qualification and repair");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/named-copy/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), wide);
      check(cpp.get<pl::Tu>({tu}).object && inspect(cpp), "C++ copies the same two named objects");
    }
  }
  pl::Session s;
  source(s, file, initial + "int f(void) { struct F r = {17}; r = r; return r.key; }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "an exact alias is a valid source for a named assignment");
  for (const auto& [body, site, diagnostic] : std::array{
           std::tuple{"struct G { int key; int values[3]; }; int f(void) { struct F r = {}; struct G g = {}; r = g; return 0; }",
                      "g;", "C structure assignment requires compatible structure types"},
           std::tuple{"int f(volatile struct F *p) { struct F r = {}; r = p[0]; return 0; }",
                      "p[", "volatile C structure assignment is not supported"}}) {
    const auto text = initial + body;
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(site) && front.messages.front().text == diagnostic, text);
  }
}

// #4607. N3096 §§6.2.4, 6.5.2.2–3, 6.7.6.3 and 6.9.1. Both
// spellings receive a distinct parameter object, separate from the caller.
void integer_record_parameters() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/event/push.c";
  constexpr auto header = "/event/layout.h";
  const std::string root = "#include \"layout.h\"\n"
      "int push(struct Ring *, Packet);\n"
      "int push(struct Ring *r, struct Event e) { e.value = 7; return e.value; }\n"
      "int inspect(struct Event); int inspect(const Packet e) { return e.value; }\n";
  const std::string forward = "struct Ring; struct Event; typedef struct Event Packet;\n";
  const auto one = forward + "struct Event { int value; };\n";
  const auto two = forward + "struct Event { int id; int value; };\n";
  const auto three = forward + "struct Event { int id; int tag; int value; };\n";
  const auto four = forward + "struct Event { int id; int tag; int flag; int value; };\n";
  const auto five = forward + "struct Event { int id; int tag; int flag; int more; int value; };\n";
  const auto inspect = [&](pl::Session& s, unsigned ordinal, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    ast::QualType record{};
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body) || generated.body->byval_params != (i ? 1u : 2u))
        return false;
      if (cpp) continue;
      const auto entity = std::ranges::find(unit.entities, fn.entity, &pl::Entity::id);
      if (entity == unit.entities.end()) return false;
      const auto type = in.canonical(entity->type);
      if (!in.types.is<ast::TFunction>(type)) return false;
      const auto sig = in.types.get<ast::TFunction>(type);
      const auto params = in.seqs.elements(sig.params);
      const auto locals = in.seqs.elements(fn.body.locals);
      if (sig.linkage != ast::LangLinkage::c || sig.ret != integer || params.size() != (i ? 1u : 2u) ||
          locals.size() != params.size() || !in.types.is<ast::TClass>(params.back())) return false;
      if (!i) {
        if (!ast::is_pointer(in, params.front())) return false;
        record = params.back();
      }
      const auto object = i ? ast::with_cv(record, ast::Cv::const_) : record;
      if (params.back() != record || ast::cv_of(record) != ast::Cv::none ||
          in.canonical(locals.back().type) != object || !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != (i ? 1u : 2u) || !tree.is<ast::Return>(stmts.back().id)) return false;
      const auto member = [&](ast::NodeId id) {
        if (!tree.is<ast::Member>(id)) return false;
        const auto field = tree.get<ast::Member>(id);
        if (field.arrow || field.field != ordinal || field.info.category != ast::ValueCategory::lvalue ||
            field.info.type != (i ? ast::with_cv(integer, ast::Cv::const_) : integer) ||
            !tree.is<ast::LocalRef>(field.object.id)) return false;
        const auto base = tree.get<ast::LocalRef>(field.object.id);
        return base.local == (i ? 0u : 1u) && in.canonical(base.info.type) == object;
      };
      const auto result = tree.get<ast::Return>(stmts.back().id).value;
      if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(result.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
          !member(read.operand.id)) return false;
      if (!i) {
        if (!tree.is<ast::ExprStmt>(stmts.front().id)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discarded = tree.get<ast::ImplicitConversion>(expr.id);
        if (discarded.conversion != ast::ConversionKind::to_void ||
            !tree.is<ast::ScalarAssign>(discarded.operand.id) ||
            !member(tree.get<ast::ScalarAssign>(discarded.operand.id).lhs.id)) return false;
      }
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "push.o", {}, config);
      for (auto layout : {&one, &two, &three, &four, &five, &forward, &four, &one}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "push.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &five || layout == &forward) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("Event e") &&
                  (front.messages.front().text == "incomplete by-value record parameter in C function definition") ==
                      (layout == &forward) &&
                  front.messages.front().notes.size() == 1 &&
                  front.messages.front().notes.front().source && front.messages.front().notes.front().source->file == header &&
                  front.messages.front().notes.front().source->first.line == 1 &&
                  front.messages.front().notes.front().source->first.column == forward.find("Event;") + 1,
                  "definition requires validated parameter layout and points back to the visible tag");
          } else {
            const unsigned ordinal = layout == &one ? 0 : layout == &two ? 1 : layout == &three ? 2 : 3;
            check(!front.has_errors() && native.object && inspect(*s, ordinal, false),
                  "by-value mask, writable or const slot and selected ordinal track the visible layout");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object &&
              warm.get<pl::TuFront>(tu).source_declaration_trace == cold.get<pl::TuFront>(tu).source_declaration_trace,
              "parameter edits, invalidation and repair match cold objects and references");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/event/push.cpp", root, "push.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), four);
      check(cpp.get<pl::Tu>({tu}).object && inspect(cpp, 3, true),
            "C++ uses the same incoming record mask after a pointer and in the first position");
    }
  }
  pl::Session s;
  source(s, file, two + "int observe(struct Event *, struct Event *); "
                        "int save(Packet e) { struct Event saved = e; e.value = 9; return observe(&e, &saved); }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "copy and address the initialized parameter independently of its copy");
  const auto shadow = one + "int f(Packet e) { { struct Event e = e; } return 0; }";
  source(s, file, shadow);
  const auto& bad = s.get<pl::TuFront>(tu);
  check(bad.has_errors() && !s.get<pl::Tu>({tu}).object && !bad.messages.empty() &&
        bad.messages.front().offset == shadow.rfind("e;"), "unfinished local hides the initialized parameter");
  const auto frozen = one + "int f(const struct Event e) { e.value = 7; return 0; }";
  source(s, file, frozen);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == frozen.rfind("value"), "preserve top-level const in the parameter object");
}

// #4611. N3096 §§6.2.4, 6.3.2.1, 6.5.2.2 and 6.5.16.1.
// A by-value argument is a separate object even when forwarding a parameter.
void integer_record_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/event-call/use.c";
  constexpr auto header = "/event-call/api.h";
  const std::string root = "#include \"api.h\"\n"
      "int run(void) { struct Ring q = {}; struct Event e = {}; return push(&q, e); }\n"
      "int relay(int i, const Packet input) { return consume(i++, input); }\n";
  const std::string api = "struct Ring { int count; }; struct Event; typedef struct Event Packet;\n"
                          "int push(struct Ring *, Packet); int consume(int, struct Event);\n";
  const auto one = api + "struct Event { int key; };\n";
  const auto four = api + "struct Event { int key; int a; int b; int c; };\n";
  const auto five = api + "struct Event { int key; int a; int b; int c; int d; };\n";
  const auto wrong = "struct Other { int key; };\n" +
      std::string(one).replace(one.find("*, Packet"), 9, "*, struct Other");
  // #4628. The same declaration sees a different complete type at each
  // invocation. A different tag is incompatible even with identical lanes.
  const auto small = api + "struct Event { int lane[2]; };\n";
  const auto large = api + "struct Event { int lane[6]; };\n";
  const auto other = "struct Other { int lane[6]; };\n" +
      std::string(large).replace(large.find("*, Packet"), 9, "*, struct Other");
  const auto inspect = [&](pl::Session& s, bool cpp, unsigned lanes) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!cpp) {
        const auto locals = in.seqs.elements(fn.body.locals);
        if (locals.size() != 2 || !tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto type = in.canonical(locals[1].type);
        const auto record = ast::without_cv(type);
        if (!in.types.is<ast::TClass>(record) || ast::cv_of(type) != (i ? ast::Cv::const_ : ast::Cv::none))
          return false;
        if (!i && lanes) {
          if (!tree.is<ast::LocalVar>(locals[1].decl)) return false;
          const auto init = tree.get<ast::LocalVar>(locals[1].decl).init;
          if (!tree.is<ast::InitList>(init.id)) return false;
          const auto fields = tree.children(tree.get<ast::InitList>(init.id).elems);
          if (fields.size() != 1 || !tree.is<ast::ValueInit>(fields.front().id)) return false;
          const auto field = tree.get<ast::ValueInit>(fields.front().id).info.type;
          if (!in.types.is<ast::TArray>(field)) return false;
          const auto array = in.types.get<ast::TArray>(field);
          if (array.elem != ast::builtin(in, ast::Builtin::int_) || array.bound == ast::ConstId::none ||
              ast::int_bits(in, array.bound) != ast::Bits128{lanes, 0}) return false;
        }
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
        const auto result = tree.get<ast::Return>(stmts.back().id).value;
        if (i ? !tree.is<ast::UnsequencedCall>(result.id) : !tree.is<ast::Call>(result.id)) return false;
        const auto args = tree.children(i ? tree.get<ast::UnsequencedCall>(result.id).args
                                          : tree.get<ast::Call>(result.id).args);
        if (args.size() != 2 || !tree.is<ast::Materialize>(args[1].id)) return false;
        const auto at = fn.body_offset + stmts.back().at + result.at + args[1].at;
        if (s.byte_offset(tu, {fn.item, at}) != root.find(i ? "input);" : "e);")) return false;
        const auto object = tree.get<ast::Materialize>(args[1].id);
        if (object.extended != 2 || object.info.category != ast::ValueCategory::xvalue ||
            in.canonical(object.info.type) != record || !tree.is<ast::ImplicitConversion>(object.operand.id))
          return false;
        const auto value = tree.get<ast::ImplicitConversion>(object.operand.id);
        if (value.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(value.info.type) != record ||
            !tree.is<ast::LocalRef>(value.operand.id)) return false;
        const auto local = tree.get<ast::LocalRef>(value.operand.id);
        if (local.local != 1 || in.canonical(local.info.type) != type) return false;
      }
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (graph.byval_params != (i ? 2u : 0u)) return false;
      const auto& nodes = graph.nodes;
      const auto find = [&](ir::Op op) { return std::ranges::find(nodes, op, &ir::Node::op); };
      const auto call = find(ir::Op::call);
      const auto copy = find(ir::Op::copy);
      if (call == nodes.end() || copy >= call) return false;
      const auto id = ir::NodeId(call - nodes.begin());
      const auto imms = graph.imms_of(id);
      const auto inputs = graph.operands_of(id);
      const auto operands = graph.operands_of(ir::NodeId(copy - nodes.begin()));
      if (imms.size() < 3 || imms[2] != 2 || inputs.size() != 3 || operands.size() < 3 ||
          operands[1] == operands[2] || operands[1] != inputs[2]) return false;
      if (i && !cpp) {
        const auto first = find(ir::Op::useq__begin);
        const auto next = find(ir::Op::useq__next);
        const auto end = find(ir::Op::useq__end);
        if (!(first < next && next < copy && copy < end && end < call) ||
            std::ranges::count(first, next, ir::Op::add, &ir::Node::op) != 1) return false;
      }
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&one, &four, &wrong, &five, &four, &one, &small, &large, &other, &large, &small}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &wrong || text == &other || text == &five)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find(text == &five ? "push(" : "e);"),
                  "nominal mismatch at actual argument or unsupported wide prototype at callee");
          else
            check(!front.has_errors() && native.object && inspect(*s, false, text == &small ? 2 : text == &large ? 6 : 0),
                  "materialize a local and a const parameter in the second call position");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "by-value layout, parameter tag edits and restoration match cold output");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      for (auto layout : {&four, &small, &large}) {
        pl::Session cpp;
        cpp.set_source(tu, "/event-call/use.cpp", root, "use.o", {}, config);
        cpp.db().set<pp::FileContent>(pp::path_id(header), *layout);
        check(cpp.get<pl::Tu>({tu}).object && inspect(cpp, true, 0), "C++ shares the second argument copy and mask");
      }
    }
  }
  pl::Session s;
  std::string params, args;
  for (unsigned i = 0; i < 31; ++i) {
    params += "int, ";
    args += std::format("{}, ", i);
  }
  const auto boundary = [&](bool extra) {
    return one + "int final(" + params + "Packet" + (extra ? ", int" : "") +
           "); int f(void) { struct Event e = {7}; return final(" + args + (extra ? "e, 9" : "e") + "); }";
  };
  source(s, file, boundary(false));
  const auto last_bit = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(n).op != ir::Op::call) continue;
      const auto imms = graph.imms_of(n);
      return graph.operands_of(n).size() == 33 && imms.size() >= 3 && imms[2] == (1u << 31);
    }
    return false;
  };
  check(last_bit() && s.get<pl::Tu>({tu}).object, "record in the final mask position survives register exhaustion");
  const auto reject = [&](const std::string& text, std::string_view site) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(site), text);
  };
  reject(boundary(true), "final(");
  reject(one + "int f(void) { struct Event e = {1}; { int e = 1; return consume(0, e); } }", "e);");
  reject(one + "int f(void) { return consume(1); }", ");");
  reject("struct Event; int use(struct Event); int f(void) { return use(0); } struct Event { int x; };", "use(");
}

// #4575. N3096 §§6.3.2.1, 6.5.2.1, 6.5.2.3 and 6.5.16.1.
void indexed_record_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/indexed/layout.h";
  constexpr auto file = "/indexed/put.c";
  const std::string root = "#include \"layout.h\"\n"
      "int put(struct Entry *table, int i, int n) {\n"
      "  table[i].key = n;\n"
      "  table[i].value = n;\n"
      "  table[i].state = live;\n"
      "  return i;\n}\n";
  const std::string prefix = "enum State { empty, live }; struct Entry { ";
  const std::string initial = prefix + "unsigned key; int value; enum State state; char tail; };\n";
  const std::string moved = prefix + "char pad[9]; unsigned key; int value; enum State state; char tail; };\n";
  const std::string missing = prefix + "unsigned old; int value; enum State state; char tail; };\n";
  const std::string locked = prefix + "const unsigned key; int value; enum State state; char tail; };\n";
  const auto inspect = [&](pl::Session& s, unsigned first) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (!tree.is<ast::Compound>(fn.body.tree) || locals.size() != 3) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 4) return false;
    constexpr std::array names{"key", "value", "state"};
    for (unsigned i = 0; i < 3; ++i) {
      if (!tree.is<ast::ExprStmt>(stmts[i].id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmts[i].id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
      if (store.op != ast::AssignOp::assign || store.info.category != ast::ValueCategory::prvalue ||
          !tree.is<ast::Member>(store.lhs.id)) return false;
      const auto field = tree.get<ast::Member>(store.lhs.id);
      const auto type = in.canonical(field.info.type);
      const auto start = fn.body_offset + stmts[i].at + expr.at + discard.operand.at + store.lhs.at;
      if (field.arrow || field.field != first + i || field.info.category != ast::ValueCategory::lvalue ||
          !tree.is<ast::Unary>(field.object.id) || s.byte_offset(tu, {fn.item, start + 5}) != root.find(names[i]))
        return false;
      const auto element = tree.get<ast::Unary>(field.object.id);
      if (element.op != ast::UnaryOp::deref || element.info.category != ast::ValueCategory::lvalue ||
          element.info.type != ast::pointee_of(in, locals[0].type) || !tree.is<ast::Binary>(element.operand.id))
        return false;
      const auto add = tree.get<ast::Binary>(element.operand.id);
      if (add.op != ast::BinaryOp::add || add.rhs.at != 2 || add.info.type != locals[0].type) return false;
      if (i == 2) {
        const auto& front = s.get<pl::TuFront>(tu);
        if (!in.types.is<ast::TEnum>(type) || front.declared.empty() ||
            in.types.get<ast::TEnum>(type).entity != front.declared.front().first ||
            in.canonical(store.info.type) != type || !tree.is<ast::ImplicitConversion>(store.rhs.id)) return false;
        const auto converted = tree.get<ast::ImplicitConversion>(store.rhs.id);
        if (converted.conversion != ast::ConversionKind::integral || in.canonical(converted.info.type) != type)
          return false;
      } else {
        if (type != ast::builtin(in, i ? ast::Builtin::int_ : ast::Builtin::unsigned_int) ||
            in.canonical(store.info.type) != type || !tree.is<ast::ImplicitConversion>(store.rhs.id)) return false;
        const auto rhs = tree.get<ast::ImplicitConversion>(store.rhs.id);
        if (rhs.info.type != type || rhs.conversion != (i ? ast::ConversionKind::lvalue_to_rvalue
                                                         : ast::ConversionKind::integral)) return false;
      }
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    if (std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != 3 ||
        std::ranges::count(graph.nodes, ir::Op::ptr_member, &ir::Node::op) != 3) return false;
    unsigned stores = 0;
    for (auto n : graph.nodes_of(ir::BlockId{0})) {
      const auto op = graph.node(n).op;
      if (op != ir::Op::store && op != ir::Op::load) continue;
      const auto ptr = graph.value(graph.operands_of(n)[1]);
      if (ptr.param || graph.node(ir::NodeId(ptr.def)).op != ir::Op::ptr_member) continue;
      const auto member = ir::NodeId(ptr.def);
      const auto path = graph.imms_of(member);
      const auto base = graph.value(graph.operands_of(member).front());
      if (op != ir::Op::store || base.param || graph.node(ir::NodeId(base.def)).op != ir::Op::ptr_add ||
          path.size() != 3 || path[2] != ir::encode({ir::Step::field, first + stores})) return false;
      ++stores;
    }
    return stores == 3;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      warm.set_source(tu, file, root, "put.o", {}, config);
      for (auto layout : {&initial, &moved, &missing, &locked, &moved, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "put.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &missing || layout == &locked)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("key"), "missing or const indexed field fails at key");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &moved ? 1 : 0),
                  "indexed fields retain the element lvalue, assignment type and one address per store");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "indexed member relocation, failure and repair match cold output");
      }
    }
  }
}

// #4532. N3096 §§6.5.2.3–4, 6.5.3.1 and [expr.pre.incr].
// The C prefix expression returns the new value, the postfix expression the old one.
void integer_member_updates() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/updates/step.c";
  constexpr auto header = "/updates/meter.h";
  const std::string root =
      "#include \"meter.h\"\n"
      "int step(struct Meter *m) { m->runs--; return ++m->runs; }\n"
      "int local(void) { struct Meter m; m.runs = 7; --m.runs; return m.runs++; }\n";
  const std::string initial = "struct Meter { int before; int runs; int after; };\n";
  const std::string moved = "\nstruct Meter { int before; int after; int runs; };\n";
  // #4684. N3096 §§6.3.1.1, 6.5.2.4 and 6.5.3.1. The field width
  // controls the stored and returned update values before conversion to int.
  const std::string word = "struct Meter { int before; unsigned int runs; int after; };\n";
  const std::string narrow = "struct Meter { int before; int after; unsigned short runs; };\n";
  const std::string missing = "struct Meter { int before; int after; };\n";
  const auto inspect = [&](pl::Session& s, unsigned ordinal, ast::Builtin kind) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto field_type = ast::builtin(in, kind);
    for (unsigned i = 0; i != 2; ++i) {
      const bool arrow = i == 0;
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != (arrow ? 2u : 4u)) return false;
      const auto discarded = stmts[stmts.size() - 2];
      if (!tree.is<ast::ExprStmt>(discarded.id) || !tree.is<ast::Return>(stmts.back().id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(discarded.id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      const auto returned = tree.get<ast::Return>(stmts.back().id).value;
      const auto update = [&](ast::Child child, ast::u32 parent, ast::UnaryOp op, std::string_view spelling) {
        if (field_type != integer && (op == ast::UnaryOp::pre_inc || op == ast::UnaryOp::post_inc)) {
          if (!tree.is<ast::ImplicitConversion>(child.id)) return false;
          const auto cast = tree.get<ast::ImplicitConversion>(child.id);
          if (cast.conversion != ast::ConversionKind::integral || cast.info.type != integer) return false;
          parent += child.at;
          child = cast.operand;
        }
        if (!tree.is<ast::Unary>(child.id)) return false;
        const auto step = tree.get<ast::Unary>(child.id);
        if (step.op != op || step.info.type != field_type || step.info.category != ast::ValueCategory::prvalue ||
            !tree.is<ast::Member>(step.operand.id)) return false;
        const auto member = tree.get<ast::Member>(step.operand.id);
        const auto start = fn.body_offset + parent + child.at;
        if (member.arrow != arrow || member.field != ordinal || member.info.type != field_type ||
            member.info.category != ast::ValueCategory::lvalue ||
            s.byte_offset(tu, {fn.item, start}) != root.find(spelling) ||
            s.byte_offset(tu, {fn.item, start + step.operand.at + 2}) != root.find(spelling) + spelling.find("runs"))
          return false;
        auto base = member.object.id;
        if (arrow) {
          if (!tree.is<ast::ImplicitConversion>(base)) return false;
          const auto read = tree.get<ast::ImplicitConversion>(base);
          if (read.conversion != ast::ConversionKind::lvalue_to_rvalue) return false;
          base = read.operand.id;
        }
        return tree.is<ast::LocalRef>(base) && tree.get<ast::LocalRef>(base).local == 0;
      };
      if (discard.conversion != ast::ConversionKind::to_void ||
          !update(discard.operand, discarded.at + expr.at, arrow ? ast::UnaryOp::post_dec : ast::UnaryOp::pre_dec,
                  arrow ? "m->runs--" : "--m.runs") ||
          !update(returned, stmts.back().at, arrow ? ast::UnaryOp::pre_inc : ast::UnaryOp::post_inc,
                  arrow ? "++m->runs" : "m.runs++")) return false;

      const auto& ir_fn = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!ir_fn.body || !ir::verify(*ir_fn.body)) return false;
      const auto& graph = *ir_fn.body;
      std::vector<ir::ValueId> addresses, reads, writes;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(node).op;
        if (op == ir::Op::ptr_member) {
          const auto path = graph.imms_of(node);
          if (path.size() != 3 || path[2] != ir::encode({ir::Step::field, ordinal})) return false;
          addresses.push_back(graph.results_of(node).front());
        }
        if (op != ir::Op::load && op != ir::Op::store) continue;
        const auto args = graph.operands_of(node);
        if (addresses.empty() || args[1] != addresses.back()) continue;
        if (op == ir::Op::load) reads.push_back(graph.results_of(node).back());
        else writes.push_back(args.back());
      }
      // The dot case has one additional initializing store.
      if (addresses.size() != (arrow ? 2u : 3u) || reads.size() != 2 || writes.size() != addresses.size()) return false;
      for (unsigned j = 0; j < 2; ++j) {
        const auto stored = writes[writes.size() - 2 + j];
        if (graph.value(reads[j]).type != ir::Ty::of(field_type) || graph.value(stored).type != ir::Ty::of(field_type) ||
            graph.value(stored).param) return false;
        auto arithmetic = ir::NodeId(graph.value(stored).def);
        if (kind == ast::Builtin::unsigned_short) {
          if (graph.node(arithmetic).op != ir::Op::iconv) return false;
          const auto sum = graph.value(graph.operands_of(arithmetic).front());
          if (sum.param || sum.type != ir::Ty::of(integer)) return false;
          arithmetic = ir::NodeId(sum.def);
        }
        if (graph.node(arithmetic).op != (j ? ir::Op::add : ir::Op::sub) ||
            (kind == ast::Builtin::unsigned_int && (graph.node(arithmetic).flags & ir::bit(ir::Flag::nsw))))
          return false;
      }
      const auto ret = graph.terminator(ir::BlockId{0});
      if (graph.node(ret).op != ir::Op::ret) return false;
      auto result = graph.operands_of(ret).back();
      if (field_type != integer) {
        const auto value = graph.value(result);
        if (value.param || value.type != ir::Ty::of(integer) || graph.node(ir::NodeId(value.def)).op != ir::Op::iconv)
          return false;
        result = graph.operands_of(ir::NodeId(value.def)).front();
      }
      if (result != (arrow ? writes.back() : reads.back())) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "step.o", {}, config);
      for (auto text : {&initial, &moved, &word, &narrow, &missing, &narrow, &word, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "step.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing)
            check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("runs") &&
                  !native.object, "a removed field is diagnosed at the first update");
          else {
            const auto kind = text == &word ? ast::Builtin::unsigned_int :
                              text == &narrow ? ast::Builtin::unsigned_short : ast::Builtin::int_;
            check(!front.has_errors() && native.object && inspect(*s, text == &moved || text == &narrow ? 2 : 1, kind),
                  "dot and arrow retain C update categories, field sites and one load/store per update");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "member update relocation and recovery agree with cold compilation");
      }
    }
  }
  pl::Session s;
  const auto frozen = initial + "int f(const struct Meter *m) { return ++m->runs; }";
  source(s, file, frozen);
  const auto& bad = s.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().offset == frozen.rfind("runs") &&
        !s.get<pl::Tu>({tu}).object, "the receiver's const qualification forbids an update at the field name");
  for (auto field : {"const unsigned int runs", "volatile unsigned short runs", "unsigned int runs : 3"}) {
    const auto text = std::format("struct Meter {{ {}; }}; int f(struct Meter *m) {{ return m->runs--; }}", field);
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind("runs"), text);
  }
  pp::Config cpp;
  cpp.standard = ycxx::lex::SourceStandard::cxx26;
  s.set_source(tu, "step.cpp", initial + "int step(Meter *m) { return ++m->runs; }", "step.o", {}, cpp);
  const auto cpp_prefix = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& tree = s.interners().ast;
    const auto body = unit.functions.front().body.tree;
    if (!tree.is<ast::Compound>(body)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(body).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(result.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Unary>(read.operand.id)) return false;
    const auto step = tree.get<ast::Unary>(read.operand.id);
    return step.op == ast::UnaryOp::pre_inc && step.info.category == ast::ValueCategory::lvalue;
  };
  check(cpp_prefix(), "C++ still reads an lvalue prefix result");
  s.set_source(tu, "step.cpp", word + "unsigned int step(Meter *m) { return ++m->runs; }", "step.o", {}, cpp);
  check(cpp_prefix() && s.get<pl::Tu>({tu}).object, "C++ reads the unsigned lvalue produced by prefix increment");
}

// #4703. N3096 §§6.3.1.1, 6.5.2.1, 6.5.2.3–4, 6.5.3.1 and 6.5.16.2.
void indexed_integer_member_updates() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/indexed-step/layout.h";
  constexpr auto file = "/indexed-step/step.c";
  const std::string include = "#include \"layout.h\"\n";
  const auto root = include +
      "int up(struct Cell *view, int i) { return ++view[i++].bucket; }\n"
      "int down(struct Cell *view, int i) { return --view[i++].bucket; }\n"
      "int old_up(struct Cell *view, int i) { return view[i++].bucket++; }\n"
      "int old_down(struct Cell *view, int i) { return view[i++].bucket--; }\n";
  const std::string first = "struct Cell { int bucket; int pad; };\n";
  const std::string moved = "struct Cell { int pad; int bucket; };\n";
  const std::string narrow = "struct Cell { int pad; unsigned short bucket; };\n";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 4) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto field = layout == narrow ? ast::builtin(in, ast::Builtin::unsigned_short) : integer;
    const auto ordinal = layout == first ? 0u : 1u;
    constexpr std::array ops{ast::UnaryOp::pre_inc, ast::UnaryOp::pre_dec,
                             ast::UnaryOp::post_inc, ast::UnaryOp::post_dec};
    std::size_t written = 0;
    for (unsigned i = 0; i < ops.size(); ++i) {
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
      auto result = tree.get<ast::Return>(stmts.front().id).value;
      auto at = fn.body_offset + stmts.front().at + result.at;
      if (layout == narrow) {
        if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
        const auto convert = tree.get<ast::ImplicitConversion>(result.id);
        if (convert.conversion != ast::ConversionKind::integral || convert.info.type != integer) return false;
        result = convert.operand;
        at += result.at;
      }
      if (!tree.is<ast::Unary>(result.id)) return false;
      const auto step = tree.get<ast::Unary>(result.id);
      if (step.op != ops[i] || step.info.category != ast::ValueCategory::prvalue || step.info.type != field ||
          !tree.is<ast::Member>(step.operand.id)) return false;
      const auto member = tree.get<ast::Member>(step.operand.id);
      if (member.arrow || member.field != ordinal || member.info.type != field ||
          member.info.category != ast::ValueCategory::lvalue || !tree.is<ast::Unary>(member.object.id)) return false;
      const auto cell = tree.get<ast::Unary>(member.object.id);
      if (cell.op != ast::UnaryOp::deref || !tree.is<ast::Binary>(cell.operand.id)) return false;
      const auto add = tree.get<ast::Binary>(cell.operand.id);
      if (add.op != ast::BinaryOp::add || !tree.is<ast::Unary>(add.rhs.id) ||
          tree.get<ast::Unary>(add.rhs.id).op != ast::UnaryOp::post_inc) return false;
      written = root.find("bucket", written);
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(written)});
      if (!site || site->path != header || site->offset != layout.find("bucket") ||
          s.byte_offset(tu, {fn.item, at}) != root.rfind("return ", written) + 7 ||
          s.byte_offset(tu, {fn.item, at + step.operand.at + tree.width(step.operand.id) - 1}) != written)
        return false;
      ++written;

      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
      if (count(ir::Op::ptr_add) != 1 || count(ir::Op::ptr_member) != 1 ||
          count(ir::Op::add) != (i % 2 ? 1 : 2) || count(ir::Op::sub) != (i % 2 ? 1 : 0)) return false;
      std::optional<ir::ValueId> address, old_value, new_value;
      unsigned index_writes = 0;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(node).op;
        const auto args = graph.operands_of(node);
        if (op == ir::Op::ptr_member) {
          const auto path = graph.imms_of(node);
          if (path.size() != 3 || path.back() != ir::encode({ir::Step::field, ordinal}) ||
              graph.value(args.front()).param ||
              graph.node(ir::NodeId(graph.value(args.front()).def)).op != ir::Op::ptr_add)
            return false;
          address = graph.results_of(node).front();
        }
        if (op != ir::Op::load && op != ir::Op::store) continue;
        if (!address || args[1] != *address) {
          // The only arithmetic store outside the selected field is the index update.
          const auto value = graph.value(args.back());
          if (op == ir::Op::store && !value.param && graph.node(ir::NodeId(value.def)).op == ir::Op::add)
            ++index_writes;
          continue;
        }
        if (op == ir::Op::load) {
          if (old_value) return false;
          old_value = graph.results_of(node).back();
        } else {
          if (!old_value || new_value) return false;
          new_value = args.back();
        }
      }
      if (index_writes != 1 || !old_value || !new_value || graph.value(*old_value).type != ir::Ty::of(field) ||
          graph.value(*new_value).type != ir::Ty::of(field)) return false;
      const auto ret = graph.terminator(ir::BlockId{0});
      if (graph.node(ret).op != ir::Op::ret) return false;
      auto returned = graph.operands_of(ret).back();
      auto arithmetic = *new_value;
      if (layout == narrow) {
        const auto store_cast = ir::NodeId(graph.value(arithmetic).def);
        const auto return_cast = ir::NodeId(graph.value(returned).def);
        if (graph.node(store_cast).op != ir::Op::iconv || graph.node(return_cast).op != ir::Op::iconv) return false;
        arithmetic = graph.operands_of(store_cast).front();
        returned = graph.operands_of(return_cast).front();
      }
      if (graph.value(arithmetic).type != ir::Ty::of(integer) ||
          graph.node(ir::NodeId(graph.value(arithmetic).def)).op != (i % 2 ? ir::Op::sub : ir::Op::add) ||
          returned != (i < 2 ? *new_value : *old_value)) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, bool reject = false) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "step.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (reject)
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.find("bucket"), layout);
          else if (text == root)
            check(object(*s) && inspect(*s, layout), layout);
          else
            check(object(*s).has_value(), text);
        }
        check(object(warm) == object(cold), "indexed updates agree cold and resident after editing the field");
      };
      verify(root, first);
      const auto before = object(warm);
      verify(root, moved);
      const auto relocated = object(warm);
      verify(root, narrow);
      check(before && relocated && before != relocated && relocated != object(warm),
            "both the field offset and narrow arithmetic change the emitted updates");
      const auto local = [&](std::string_view cv) {
        return include + std::format("void bump({0}struct Cell *p) {{ {0}struct Cell *view = p; "
                                     "view[0].bucket++; }}", cv);
      };
      verify(local(""), first);
      verify(local("const "), first, true);
      verify(include + "int bump(int i) { struct Cell a[2] = {}; a[i].bucket--; return ++a[i].bucket; }", first);
      for (auto field : {"int missing", "const int bucket", "volatile int bucket", "unsigned int bucket : 3"})
        verify(local(""), std::format("struct Cell {{ {}; }};\n", field), true);
      verify(root, first);
      check(before && before == object(warm), "repair restores all four indexed prefix and postfix results");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first);
      cpp.set_source(tu, "/indexed-step/step.cpp", root, "step.o", {}, config);
      const auto prefix_lvalue = [&] {
        const auto& unit = cpp.get<pl::TuUnit>(tu);
        if (unit.front_failed || unit.functions.size() != 4) return false;
        const auto& tree = cpp.interners().ast;
        const auto body = unit.functions.front().body.tree;
        if (!tree.is<ast::Compound>(body)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(body).stmts);
        if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
        const auto expr = tree.get<ast::Return>(stmts.front().id).value;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(expr.id);
        return read.conversion == ast::ConversionKind::lvalue_to_rvalue && tree.is<ast::Unary>(read.operand.id) &&
            tree.get<ast::Unary>(read.operand.id).info.category == ast::ValueCategory::lvalue;
      };
      check(object(cpp) && prefix_lvalue(), "C++ reads an lvalue prefix result after indexing");
    }
  }
}

// Recompile one use site across header edits, a failing edit and a repair.
// DefinitionAt queries in inspect use the same file paths for each session.
constexpr auto field_file = "/field-edits/use.c";
constexpr auto field_header = "/field-edits/layout.h";
constexpr auto field_include = "#include \"layout.h\"\n";

template<class Inspect>
void field_edits(const std::string& root, const std::string& first, const std::string& moved,
                 std::initializer_list<std::pair<std::string, std::string_view>> rejected, Inspect inspect) {
  namespace ast = ycxx::ast;
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& layout, std::string_view error = {}) {
        pl::Session cold;
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(field_header), layout);
          s->set_source(tu, field_file, root, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (error.empty()) {
            check(!front.has_errors() && object(*s) && inspect(*s, layout), layout);
          } else {
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == root.find(error), layout);
          }
        }
        check(object(warm) == object(cold), "field edit agrees with a fresh session");
      };
      verify(first);
      const auto before = object(warm);
      verify(moved);
      check(before && object(warm) && before != object(warm), "field offsets affect native code");
      for (const auto& [layout, error] : rejected) verify(layout, error);
      verify(first);
      check(before && before == object(warm), "repair restores the original field accesses");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(field_header), first);
      cpp.set_source(tu, "/field-edits/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), root);
    }
  }
}

// #4722. N3096 §§6.3.1.1, 6.3.1.8, 6.5.7 and 6.5.16.2.
void unsigned_member_compounds() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  const auto root = std::string(field_include) +
      "int update(struct Bits *p, int n) { p->small += n; p->flags -= n; p->flags *= 5U; "
      "p->flags /= 3U; p->flags %= 7U; p->flags &= 255U; p->flags ^= 42U; p->wide |= 3UL; "
      "p->flags <<= 1UL; p->wide >>= n; return n; }";
  const std::string first = "struct Bits { unsigned short small; unsigned flags; unsigned long wide; };\n";
  const std::string moved = "struct Bits { unsigned flags; unsigned long wide; unsigned short small; };\n";
  field_edits(root, first, moved,
      {{"struct Bits { const unsigned short small; unsigned flags; unsigned long wide; };\n", "small"},
       {"struct Bits { unsigned short small; volatile unsigned flags; unsigned long wide; };\n", "flags"},
       {"struct Bits { unsigned short small; unsigned flags : 5; unsigned long wide; };\n", "flags"}},
      [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    using enum ast::AssignOp;
    constexpr std::array ops{add, sub, mul, div, rem, bit_and, bit_xor, bit_or, shl, shr};
    constexpr std::array names{"small", "flags", "wide"};
    const std::array types{ast::builtin(in, ast::Builtin::unsigned_short), ast::builtin(in, ast::Builtin::unsigned_int),
                           ast::builtin(in, ast::Builtin::unsigned_long)};
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (stmts.size() != ops.size() + 1 || !generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    unsigned i = 0;
    std::size_t cursor = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op != ir::Op::ptr_member) continue;
      if (i >= ops.size() || !tree.is<ast::ExprStmt>(stmts[i].id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmts[i].id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto step = tree.get<ast::ScalarAssign>(discard.operand.id);
      const unsigned field = !i ? 0 : (i == 7 || i == 9 ? 2 : 1);
      const auto ordinal = layout == first ? field : (field + 2) % 3;
      if (step.op != ops[i] || step.info.type != types[field] || step.info.category != ast::ValueCategory::prvalue ||
          step.computation != (field ? types[field] : integer) || !tree.is<ast::Member>(step.lhs.id)) return false;
      const auto member = tree.get<ast::Member>(step.lhs.id);
      const auto use = root.find(names[field], cursor);
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(field_file), static_cast<ast::u32>(use)});
      const auto at = fn.body_offset + stmts[i].at + expr.at + discard.operand.at + step.lhs.at;
      if (!member.arrow || member.field != ordinal || member.info.type != types[field] ||
          !site || site->path != field_header || site->offset != layout.find(names[field]) ||
          s.byte_offset(tu, {fn.item, at + 2}) != use) return false;
      cursor = use + 1;
      if (i == 8 && (!tree.is<ast::Literal>(step.rhs.id) ||
                     tree.get<ast::Literal>(step.rhs.id).info.type != types[2])) return false;
      if (i == 9 && (!tree.is<ast::ImplicitConversion>(step.rhs.id) ||
                     tree.get<ast::ImplicitConversion>(step.rhs.id).info.type != integer)) return false;
      const auto path = graph.imms_of(node);
      if (path.size() != 3 || path.back() != ir::encode({ir::Step::field, ordinal})) return false;
      const auto address = graph.results_of(node).front();
      unsigned reads = 0, writes = 0;
      for (auto use_node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(use_node).op;
        const auto args = graph.operands_of(use_node);
        if ((op != ir::Op::load && op != ir::Op::store) || args[1] != address) continue;
        const auto value = op == ir::Op::load ? graph.results_of(use_node).back() : args.back();
        if (graph.value(value).type != ir::Ty::of(types[field])) return false;
        if (op == ir::Op::load) ++reads;
        else {
          if (reads != 1 || (!i && graph.node(ir::NodeId(graph.value(value).def)).op != ir::Op::iconv))
            return false;
          ++writes;
        }
      }
      if (reads != 1 || writes != 1) return false;
      ++i;
    }
    return i == ops.size();
  });
}

// #4723. N3096 §§6.2.4, 6.5.1, 6.5.2.3, 6.5.3.2 and 6.5.16.1.
void addressed_record_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  const auto root = std::string(field_include) +
      "int update(int x) { struct Data obj; (&obj)->key = 0; "
      "{ struct Data obj; (&obj)->key = x; } return obj.key; }";
  const std::string first = "struct Data { int key; int pad; };\n";
  const std::string moved = "struct Data { int pad; unsigned key; };\n";
  field_edits(root, first, moved,
      {{"struct Data { int pad; };\n", "key"}, {"struct Data { const int key; };\n", "key"}},
      [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 3 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto record = in.canonical(slots[1].type);
    if (!in.types.is<ast::TClass>(record) || in.canonical(slots[2].type) != record) return false;
    const auto type = ast::builtin(in, layout == first ? ast::Builtin::int_ : ast::Builtin::unsigned_int);
    const auto ordinal = layout == first ? 0u : 1u;
    const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (body.size() != 4 || !tree.is<ast::Compound>(body[2].id)) return false;
    const auto inner = tree.children(tree.get<ast::Compound>(body[2].id).stmts);
    if (inner.size() != 2) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto stmt = i ? inner[1] : body[1];
      if (!(slots[i + 1].flags & ast::local_flag::indeterminate) || !tree.is<ast::ExprStmt>(stmt.id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmt.id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
      if (store.op != ast::AssignOp::assign || store.info.type != type || !tree.is<ast::Member>(store.lhs.id))
        return false;
      const auto member = tree.get<ast::Member>(store.lhs.id);
      if (!member.arrow || member.field != ordinal || member.info.type != type ||
          !tree.is<ast::Paren>(member.object.id)) return false;
      const auto group = tree.get<ast::Paren>(member.object.id);
      if (!tree.is<ast::Unary>(group.operand.id)) return false;
      const auto addr = tree.get<ast::Unary>(group.operand.id);
      if (addr.op != ast::UnaryOp::address_of || in.canonical(addr.info.type) != ast::pointer_to(in, record) ||
          !tree.is<ast::LocalRef>(addr.operand.id) || tree.get<ast::LocalRef>(addr.operand.id).local != i + 1)
        return false;
      const auto start = fn.body_offset + (i ? body[2].at : 0) + stmt.at + expr.at + discard.operand.at + store.lhs.at;
      const auto use = i ? root.rfind("(&obj)") : root.find("(&obj)");
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(field_file), static_cast<ast::u32>(use + 8)});
      if (!site || site->path != field_header || site->offset != layout.find("key") ||
          s.byte_offset(tu, {fn.item, start}) != use ||
          s.byte_offset(tu, {fn.item, start + member.object.at + group.operand.at + addr.operand.at}) != use + 2)
        return false;
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    std::vector<ir::ValueId> records;
    std::vector<ir::Op> lifetime;
    std::optional<ir::ValueId> field;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      const auto op = graph.node(node).op;
      const auto args = graph.operands_of(node);
      const auto imms = graph.imms_of(node);
      if (op == ir::Op::alloc && imms.front() == std::to_underlying(record))
        records.push_back(graph.results_of(node).back());
      if (!records.empty() && std::ranges::contains(args, records.back())) {
        lifetime.push_back(op);
        if (op == ir::Op::ptr_member) {
          if (imms.back() != ir::encode({ir::Step::field, ordinal})) return false;
          field = graph.results_of(node).front();
        }
        if (op == ir::Op::dealloc) records.pop_back();
      }
      if (field && (op == ir::Op::load || op == ir::Op::store) && args[1] == *field) lifetime.push_back(op);
    }
    using enum ir::Op;
    return records.empty() && lifetime == std::vector{obj__begin, ptr_member, store, obj__begin, ptr_member,
        store, obj__end, dealloc, ptr_member, load, obj__end, dealloc};
  });
}

// #4547. N3096 §§6.3.1.8, 6.5.2.3 and 6.5.16.2.
void integer_member_compound_assignments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/compound/step.c";
  constexpr auto header = "/compound/layout.h";
  const std::string root = "#include \"layout.h\"\n"
      "int step(struct Meter *m, int input) { m->total += input; return m->total ^= 3U; }\n";
  const std::string initial = "struct Meter { int total; int guard; };\n";
  const std::string moved = "\nstruct Meter { int guard; int total; };\n";
  const std::string missing = "struct Meter { int guard; };\n";
  const auto inspect = [&](pl::Session& s, unsigned ordinal) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id) || !tree.is<ast::Return>(stmts.back().id))
      return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    const auto returned = tree.get<ast::Return>(stmts.back().id).value;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto update = [&](ast::Child child, ast::u32 parent, bool used) {
      if (!tree.is<ast::ScalarAssign>(child.id)) return false;
      const auto assign = tree.get<ast::ScalarAssign>(child.id);
      const auto computation = used ? ast::builtin(in, ast::Builtin::unsigned_int) : integer;
      if (assign.op != (used ? ast::AssignOp::bit_xor : ast::AssignOp::add) ||
          assign.info.category != ast::ValueCategory::prvalue || assign.info.type != integer ||
          assign.computation != computation || !tree.is<ast::Member>(assign.lhs.id)) return false;
      const auto member = tree.get<ast::Member>(assign.lhs.id);
      const auto start = fn.body_offset + parent + child.at;
      if (!member.arrow || member.field != ordinal || member.info.type != integer ||
          member.info.category != ast::ValueCategory::lvalue ||
          s.byte_offset(tu, {fn.item, start + assign.lhs.at + 2}) != (used ? root.rfind("total") : root.find("total")) ||
          s.byte_offset(tu, {fn.item, start + assign.rhs.at}) != (used ? root.find("3U") : root.rfind("input")))
        return false;
      if (used) return tree.is<ast::Literal>(assign.rhs.id) && tree.get<ast::Literal>(assign.rhs.id).info.type == computation;
      if (!tree.is<ast::ImplicitConversion>(assign.rhs.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(assign.rhs.id);
      return read.conversion == ast::ConversionKind::lvalue_to_rvalue && tree.is<ast::LocalRef>(read.operand.id) &&
             tree.get<ast::LocalRef>(read.operand.id).local == 1;
    };
    if (discard.conversion != ast::ConversionKind::to_void ||
        !update(discard.operand, stmts.front().at + expr.at, false) || !update(returned, stmts.back().at, true))
      return false;
    const auto& ir_fn = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!ir_fn.body || !ir::verify(*ir_fn.body)) return false;
    const auto& graph = *ir_fn.body;
    std::vector<ir::ValueId> writes;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op != ir::Op::ptr_member) continue;
      const auto path = graph.imms_of(node);
      if (path.size() != 3 || path[2] != ir::encode({ir::Step::field, ordinal})) return false;
      const auto address = graph.results_of(node).front();
      unsigned reads = 0, stores = 0;
      for (auto use : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(use).op;
        if (op != ir::Op::store && op != ir::Op::load) continue;
        const auto args = graph.operands_of(use);
        if (args[1] != address) continue;
        if (op == ir::Op::load) ++reads;
        else {
          if (reads != 1 || graph.value(args.back()).type != ir::Ty::of(integer)) return false;
          writes.push_back(args.back());
          ++stores;
        }
      }
      if (reads != 1 || stores != 1) return false;
    }
    const auto ret = graph.terminator(ir::BlockId{0});
    return writes.size() == 2 && graph.node(ret).op == ir::Op::ret && graph.operands_of(ret).back() == writes.back();
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "step.o", {}, config);
      for (auto text : {&initial, &moved, &missing, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "step.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("total"), "removed field fails at the first compound use");
          } else {
            const auto site = s->get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.rfind("total"))});
            check(!front.has_errors() && native.object && inspect(*s, text == &moved ? 1 : 0) &&
                  site && site->path == header && site->offset == text->find("total"),
                  "compound assignment reads and writes each field once and returns the converted value");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "compound field relocation and repair agree with cold compilation");
      }
    }
  }
  pl::Session s;
  for (const auto op : {"+=", "-=", "*=", "/=", "%=", "&=", "^=", "|=", "<<=", ">>="}) {
    const auto text = initial + std::format(
        "int f(struct Meter *m) {{ struct Meter a; a.total = 6; a.total {0} 2U; return (*m).total {0} 1; }}", op);
    source(s, file, text);
    check(!s.get<pl::TuFront>(tu).has_errors() && s.get<pl::Tu>({tu}).object, text);
  }
  const auto frozen = initial + "int f(const struct Meter *m) { return m->total += 1; }";
  source(s, file, frozen);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == frozen.rfind("total"), "readonly compound target diagnosed at field name");
  // Valid C outside this subset. Do not silently omit volatile effects,
  // treat a bit-field as a full int, or evaluate an effectful base twice.
  for (const auto& text : {std::string("struct M { volatile int n; }; int f(struct M *m) { return m->n += 1; }"),
                           std::string("struct M { signed int n : 4; }; int f(struct M *m) { return m->n += 1; }"),
                           initial + "int f(struct Meter *m) { return (m++)->total += 1; }"}) {
    source(s, file, text);
    check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object, text);
  }
  pp::Config cpp;
  cpp.standard = ycxx::lex::SourceStandard::cxx26;
  s.set_source(tu, "step.cpp", initial + "void step(Meter *m) { m->total ^= 3U; }", "step.o", {}, cpp);
  const auto cpp_assignment = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto body = unit.functions.front().body.tree;
    if (!tree.is<ast::Compound>(body)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(body).stmts);
    if (stmts.empty() || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
    if (!tree.is<ast::Assign>(expr.id)) return false;
    const auto assign = tree.get<ast::Assign>(expr.id);
    return assign.info.category == ast::ValueCategory::lvalue && assign.op == ast::AssignOp::bit_xor &&
           assign.info.type == ast::builtin(in, ast::Builtin::int_) &&
           assign.computation == ast::builtin(in, ast::Builtin::unsigned_int);
  };
  check(cpp_assignment(), "C++ shares unsigned computation and int destination but preserves the lvalue result");
}

// #4519. N3096 §§6.3.1.2, 6.3.2.1 and 6.5.13–14. Compare both
// languages at the branch guarding the one load through a record pointer.
void record_link_truth() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  const std::string record = "struct Link { struct Link *next; };\n";
  const auto inspect = [](pl::Session& s, bool both, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    if (!cpp) {
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 2 || !tree.is<ast::Return>(stmts.back().id)) return false;
      const auto value = tree.get<ast::Return>(stmts.back().id).value;
      if (!tree.is<ast::ImplicitConversion>(value.id)) return false;
      const auto result = tree.get<ast::ImplicitConversion>(value.id);
      if (result.conversion != ast::ConversionKind::integral || result.info.type != ast::builtin(in, ast::Builtin::int_) ||
          !tree.is<ast::OrderedBinary>(result.operand.id)) return false;
      const auto logical = tree.get<ast::OrderedBinary>(result.operand.id);
      if (logical.op != (both ? ast::OrderedOp::logical_and : ast::OrderedOp::logical_or) ||
          logical.info.type != ast::builtin(in, ast::Builtin::bool_)) return false;
      for (const bool left : {true, false}) {
        const auto id = left ? logical.lhs.id : logical.rhs.id;
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto truth = tree.get<ast::ImplicitConversion>(id);
        if (truth.conversion != ast::ConversionKind::boolean || !tree.is<ast::ImplicitConversion>(truth.operand.id))
          return false;
        const auto read = tree.get<ast::ImplicitConversion>(truth.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !ast::is_pointer(in, read.info.type) ||
            ast::cv_of(read.info.type) != ast::Cv::none) return false;
        if (left) {
          if (!tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 2)
            return false;
        } else if (!tree.is<ast::Member>(read.operand.id) || !tree.get<ast::Member>(read.operand.id).arrow)
          return false;
      }
    }
    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto branch = graph.terminator(ir::BlockId{0});
    const auto edges = graph.succs_of(branch);
    if (graph.node(branch).op != ir::Op::cond_br || edges.size() != 2 || edges[0].target == edges[1].target ||
        std::ranges::count(graph.nodes, ir::Op::ptr_member, &ir::Node::op) != 1) return false;
    const auto taken = graph.nodes_of(edges[both ? 0 : 1].target);
    const auto member = std::ranges::find(taken, ir::Op::ptr_member, [&](auto n) { return graph.node(n).op; });
    if (member == taken.end()) return false;
    const auto address = graph.results_of(*member).front();
    return std::ranges::count_if(taken, [&](auto n) {
      return graph.node(n).op == ir::Op::load && graph.operands_of(n)[1] == address;
    }) == 1;
  };
  for (bool both : {true, false}) {
    for (bool cpp : {false, true}) {
      pl::Session s;
      pp::Config config;
      config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      const auto text = record + (cpp ? "extern \"C\" " : "") +
          "int test(struct Link *start, struct Link *fallback) { struct Link *const p = start; return " +
          (both ? "p && p->next" : "p || fallback->next") + "; }";
      s.set_source(tu, cpp ? "truth.cpp" : "truth.c", text, "truth.o", {}, config);
      check(s.get<pl::Tu>({tu}).object && inspect(s, both, cpp), text);
    }
  }
  pl::Session s;
  const std::string unstable = "struct Link { struct Link *volatile next; };\nint f(struct Link *p) { return p && p->next; }";
  source(s, "truth.c", unstable);
  const auto& bad = s.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().offset == unstable.rfind("next") &&
        bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
        bad.messages.front().notes.front().source->first.column == unstable.find("next") + 1 &&
        !s.get<pl::Tu>({tu}).object, "refuse a volatile link read and cite the field declaration");
  const auto uninitialized = record + "int f(void) { struct Link *p; return 0 && p; }";
  source(s, "truth.c", uninitialized);
  const auto& raw = s.get<pl::TuFront>(tu);
  check(raw.has_errors() && !raw.messages.empty() && raw.messages.front().offset == uninitialized.rfind("p;") &&
        !s.get<pl::Tu>({tu}).object, "a skipped right operand still goes through the uninitialized-slot guard");
}

// #4501. N3096 §§6.5.2.3, 6.5.9, 6.5.14, 6.5.16.1 and 6.8.5.3.
// The body rebinds the same initialized slot that anchors both comparisons.
void record_cursor_edits() {
  namespace ast = ycxx::ast;
  constexpr auto header = "/walk/list.h";
  const std::string initial = "struct Node { int id; struct Node *prev; struct Node *next; };\n";
  const std::string moved = "struct Node { struct Node *next; int id; struct Node *prev; };\n";
  const std::string broken = "struct Node { struct Node *other; int id; struct Node *prev; };\n";
  const std::string root =
      "#include \"list.h\"\n"
      "int walk(struct Node *start) { struct Node *p = start;\n"
      "  for (int i = 0; i < 3; ++i) {\n"
      "    if (p == 0 || p->prev == 0 || p != p->prev->next) return 0;\n"
      "    p = p->prev;\n"
      "  }\n"
      "  if (p == 0 || p->prev == 0) return 0;\n"
      "  return p->prev->next == p; }\n";
  const auto inspect = [](pl::Session& s, unsigned prev, unsigned next) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 3 || slots[1].type != slots[0].type || !ast::is_pointer(in, slots[1].type) ||
        (slots[1].flags & ast::local_flag::indeterminate)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 4 || !tree.is<ast::For>(stmts[1].id)) return false;
    const auto loop = tree.get<ast::For>(stmts[1].id);
    const auto body = tree.children(tree.get<ast::Compound>(loop.body.id).stmts);
    if (body.size() != 2 || !tree.is<ast::ExprStmt>(body.back().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(body.back().id).expr;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
    const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
    const auto cursor = [&](ast::NodeId id) {
      return id != ast::NodeId::none && tree.is<ast::LocalRef>(id) && tree.get<ast::LocalRef>(id).local == 1;
    };
    const auto read = [&](ast::NodeId id) {
      if (!tree.is<ast::ImplicitConversion>(id)) return ast::NodeId::none;
      const auto cast = tree.get<ast::ImplicitConversion>(id);
      return cast.conversion == ast::ConversionKind::lvalue_to_rvalue && cast.info.type == slots[1].type
                 ? cast.operand.id : ast::NodeId::none;
    };
    const auto receiver = [&](ast::NodeId id, unsigned ordinal) {
      const auto field = read(id);
      if (field == ast::NodeId::none || !tree.is<ast::Member>(field)) return ast::NodeId::none;
      const auto link = tree.get<ast::Member>(field);
      return link.arrow && link.field == ordinal && link.info.type == slots[1].type &&
             link.info.category == ast::ValueCategory::lvalue ? link.object.id : ast::NodeId::none;
    };
    if (store.op != ast::AssignOp::assign || store.info.type != slots[1].type || !cursor(store.lhs.id)) return false;
    const auto step = receiver(store.rhs.id, prev);
    if (step == ast::NodeId::none || !cursor(read(step))) return false;
    const auto result = tree.get<ast::Return>(stmts.back().id).value;
    const auto cast = tree.get<ast::ImplicitConversion>(result.id);
    const auto cmp = tree.get<ast::Binary>(cast.operand.id);
    const auto chain = receiver(cmp.lhs.id, next);
    if (chain == ast::NodeId::none || cmp.op != ast::BinaryOp::eq || !cursor(read(cmp.rhs.id))) return false;
    const auto base = receiver(chain, prev);
    return base != ast::NodeId::none && cursor(read(base));
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, "/walk/use.c", root, "walk.o", {}, config);
      for (const auto* layout : {&initial, &moved, &broken, &initial}) {
        pl::Session cold;
        cold.set_source(tu, "/walk/use.c", root, "walk.o", {}, config);
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &broken)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("next"), "locate the missing terminal member");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &initial ? 1 : 2,
                                                                layout == &initial ? 2 : 0),
                  "one cursor slot and ordinary typed members survive a layout change");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object, "cursor edits agree cold and resident");
      }
    }
  }
  pl::Session session;
  const auto reject = [&](const std::string& text, std::string_view site) {
    source(session, "cursor.c", text);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(site) &&
          !session.get<pl::Tu>({tu}).object, text);
  };
  const auto start = initial + "int f(struct Node *n) { ";
  reject(start + "struct Node *const p = n; p = n->prev; return 0; }", "p = n->prev");
  reject(start + "struct Node *p; p = n->prev; return 0; }", "p = n->prev");
  reject(start + "struct Node *p; if (0) return p->prev->next == n; return 0; }", "p->prev");
  reject(start + "struct Node *p = n; const struct Node *q = n; p = q; return 0; }", "q;");
  reject("struct Other; struct Node { struct Other *prev; }; "
         "int f(struct Node *n) { struct Node *p = n; p = n->prev; return 0; }", "n->prev");
  reject("struct Other; struct Node { struct Other *prev; }; "
         "int f(struct Node *p) { return p->prev->next == p; }", "->next");
  for (unsigned depth : {100u, 140u}) {
    auto chain = start + "return n";
    for (unsigned i = 0; i < depth; ++i) chain += "->next";
    chain += " == n; }";
    source(session, "cursor.c", chain);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (depth == 100)
      check(!front.has_errors() && native.object, "an in-budget chain retains all pointer reads");
    else
      check(front.has_errors() && !native.object && !front.messages.empty() &&
            front.messages.front().text == "C expression nested too deeply" &&
            front.messages.front().offset && chain.substr(*front.messages.front().offset, 4) == "next", "bound the comparison chain at a member");
  }
}

// #4493. N3096 §§6.3.2.1, 6.5.2.3, 6.5.3.2 and 6.5.9.
// Both forms read one link. Only the arrow needs a read of the receiver.
void record_link_equality() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/equal/check.c";
  constexpr auto header = "/equal/node.h";
  const std::string root =
      "#include \"node.h\"\n"
      "int matches(const struct Node *node, struct Node *expect) { return node->next == expect; }\n"
      "int local(void) { struct Node a, b; a.next = &b; return a.next != &a; }\n";
  const std::string initial = "struct Node { int id; struct Node *next; };\n";
  const std::string moved = "struct Node { struct Node *next; int id; };\n";
  const std::string renamed = "struct Node { int id; struct Node *prev; };\n";
  const std::string wrong = "struct Peer; struct Node { int id; struct Peer *next; };\n";
  const auto inspect = [&](pl::Session& session, bool arrow, const std::string& layout) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    const auto& fn = unit.functions[arrow ? 0 : 1];
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
    const auto value = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::ImplicitConversion>(value.id)) return false;
    const auto result = tree.get<ast::ImplicitConversion>(value.id);
    if (result.conversion != ast::ConversionKind::integral || result.info.type != ast::builtin(in, ast::Builtin::int_) ||
        !tree.is<ast::Binary>(result.operand.id)) return false;
    const auto cmp = tree.get<ast::Binary>(result.operand.id);
    if (cmp.op != (arrow ? ast::BinaryOp::eq : ast::BinaryOp::ne) ||
        cmp.info.type != ast::builtin(in, ast::Builtin::bool_) || !tree.is<ast::ImplicitConversion>(cmp.lhs.id))
      return false;
    const auto read = tree.get<ast::ImplicitConversion>(cmp.lhs.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Member>(read.operand.id)) return false;
    const auto member = tree.get<ast::Member>(read.operand.id);
    if (member.arrow != arrow || member.field != (layout == moved ? 0u : 1u) ||
        member.info.category != ast::ValueCategory::lvalue || !ast::is_pointer(in, read.info.type) ||
        member.info.type != ast::with_cv(read.info.type, arrow ? ast::Cv::const_ : ast::Cv::none)) return false;
    if (arrow) {
      for (auto id : {member.object.id, cmp.rhs.id})
        if (!tree.is<ast::ImplicitConversion>(id) ||
            tree.get<ast::ImplicitConversion>(id).conversion != ast::ConversionKind::lvalue_to_rvalue) return false;
    } else {
      if (!tree.is<ast::LocalRef>(member.object.id) || !tree.is<ast::Unary>(cmp.rhs.id)) return false;
      const auto address = tree.get<ast::Unary>(cmp.rhs.id);
      if (address.op != ast::UnaryOp::address_of || address.info.type != read.info.type ||
          !tree.is<ast::LocalRef>(address.operand.id) || tree.get<ast::LocalRef>(address.operand.id).local != 0)
        return false;
    }
    const auto use = arrow ? root.find("next ==") : root.find("next !=");
    const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
    if (!site || site->path != header || site->offset != layout.find("next")) return false;
    const auto& generated = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    unsigned links = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op != ir::Op::load) continue;
      const auto address = graph.value(graph.operands_of(node)[1]);
      if (!address.param && graph.node(ir::NodeId(address.def)).op == ir::Op::ptr_member) ++links;
      if (!arrow && graph.value(graph.results_of(node).back()).type != ir::Ty::of(read.info.type)) return false;
    }
    return links == 1 && (arrow || std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) == 1);
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& s) { s.set_source(tu, file, root, "check.o", {}, config); };
      pl::Session warm;
      open(warm);
      for (const auto* layout : {&initial, &moved, &renamed, &wrong, &initial}) {
        pl::Session cold;
        open(cold);
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &renamed || layout == &wrong) {
            const auto operand = root.find(layout == &renamed ? "next ==" : "expect;");
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == operand,
                  "the invalidated comparison diagnoses the field or incompatible operands and removes stale output");
          } else {
            check(!front.has_errors() && native.object && inspect(*s, true, *layout) && inspect(*s, false, *layout),
                  "one field load, typed pointer comparison and C int result retain the current declaration site");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "cold and resident record link comparisons agree across edits and repair");
      }
    }
  }
  // Current subset boundaries. Dead branches avoid evaluating uninitialized data.
  pl::Session session;
  const auto prefix = initial + "int test(struct Node *p) { struct Node a, *q; if (0) return ";
  for (std::string_view expr : {"p == &a + 1", "p == q", "a == a"}) {
    const auto text = prefix + std::string(expr) + "; return 0; }";
    source(session, "boundary.c", text);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && !session.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset >= prefix.size() && front.messages.front().offset < prefix.size() + expr.size(),
          text);
  }
}

// #4586. N3096 §§6.5.2.1, 6.5.3.2 and 6.5.9. No element load is
// required, including when the address denotes one past the local array.
void indexed_address_equality() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/compare/links.c";
  constexpr auto header = "/compare/layout.h";
  const std::string indexed = "#include \"layout.h\"\n"
      "int same(struct Node *node, const struct Node *p, int i) { return node->next == &p[i++]; }\n";
  const auto root = indexed +
      "int past(struct Node *node) { struct Node items[3] = {}; return &items[3] != node->next; }\n";
  const std::string initial = "struct Node { int key; struct Node *next; };\n";
  const std::string moved = "struct Node { struct Node *next; char pad[17]; };\n";
  const std::string wrong = "struct Peer; struct Node { struct Peer *next; int key; };\n";
  const auto inspect = [&](pl::Session& s, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != (cpp ? 1u : 2u)) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    for (unsigned i = 0; i < unit.functions.size(); ++i) {
      const auto& fn = unit.functions[i];
      if (!cpp) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
        const auto value = tree.get<ast::Return>(stmts.back().id).value;
        if (!tree.is<ast::ImplicitConversion>(value.id)) return false;
        const auto result = tree.get<ast::ImplicitConversion>(value.id);
        if (result.conversion != ast::ConversionKind::integral || result.info.type != ast::builtin(in, ast::Builtin::int_) ||
            !tree.is<ast::Binary>(result.operand.id)) return false;
        const auto cmp = tree.get<ast::Binary>(result.operand.id);
        const auto operand = i ? cmp.lhs : cmp.rhs;
        const auto at = fn.body_offset + stmts.back().at + value.at + result.operand.at + operand.at;
        if (cmp.op != (i ? ast::BinaryOp::ne : ast::BinaryOp::eq) || !tree.is<ast::Unary>(operand.id) ||
            s.byte_offset(tu, {fn.item, at}) != root.find(i ? "&items" : "&p[")) return false;
        const auto address = tree.get<ast::Unary>(operand.id);
        if (address.op != ast::UnaryOp::address_of || !tree.is<ast::Unary>(address.operand.id)) return false;
        const auto element = tree.get<ast::Unary>(address.operand.id);
        if (element.op != ast::UnaryOp::deref || element.info.category != ast::ValueCategory::lvalue ||
            ast::cv_of(element.info.type) != (i ? ast::Cv::none : ast::Cv::const_) ||
            address.info.type != ast::pointer_to(in, element.info.type) ||
            !tree.is<ast::Binary>(element.operand.id)) return false;
        const auto add = tree.get<ast::Binary>(element.operand.id);
        if (add.op != ast::BinaryOp::add || add.rhs.at != 2 || add.info.type != address.info.type) return false;
        if (i == 0 && (!tree.is<ast::Unary>(add.rhs.id) ||
                       tree.get<ast::Unary>(add.rhs.id).op != ast::UnaryOp::post_inc)) return false;
      }
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != 1 ||
          std::ranges::count(graph.nodes, ir::Op::add, &ir::Node::op) != (i ? 0 : 1)) return false;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(n).op != ir::Op::load) continue;
        const auto ptr = graph.value(graph.operands_of(n)[1]);
        if (!ptr.param && graph.node(ir::NodeId(ptr.def)).op == ir::Op::ptr_add) return false;
      }
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      warm.set_source(tu, file, root, "links.o", {}, config);
      for (auto layout : {&initial, &moved, &wrong, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "links.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &wrong)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("&p["), "incompatible link at the indexed address");
          else
            check(!front.has_errors() && native.object && inspect(*s, false),
                  "both equality orders preserve the element type and evaluate the index once without an element read");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "indexed comparison edits and repair agree with cold output");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/compare/links.cpp", indexed, "links.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), initial);
      check(inspect(cpp, true), "C++ likewise evaluates the updated index once and computes the address only");
    }
  }
  pl::Session s;
  const auto reject = [&](const std::string& text, std::string_view marker) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(marker), text);
  };
  reject("struct Peer; struct Node { struct Peer *next; }; "
         "int f(struct Node *node, struct Peer *p) { return node->next == &p[1]; }", "[");
  reject(initial + "int f(struct Node *node, struct Node *p) { return node->next == &p[node]; }", "node]");
}

// #3882. N3096 §§6.3.2.3/3 and 6.5.9. Only the predicate changes.
// An incomplete nominal pointee is sufficient for a null comparison.
void record_null_guards() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/c23-record-null/check.c";
  constexpr auto path = "/c23-record-null/test.h";
  const std::string body =
      "typedef struct Frame Frame;\n"
      "int inspect(const Frame *const input) {\n"
      "#include \"test.h\"\n"
      "    return 11;\n"
      "}\n"
      "int main(void) { return inspect(nullptr); }\n";
  const std::string initial = "    if ((input) == 0) return 29;\n";
  const std::string changed = "    if (nullptr != ((input))) return 29;\n";
  const std::string invalid = "    if ((9U) == input) return 29;\n";
  const auto edit = [&](pl::Session& session, const std::string& condition) {
    session.db().set<pp::FileContent>(pp::path_id(path), condition);
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, body, "check.o", {}, config);
      edit(warm, initial);
      const auto before = warm.get<pl::Tu>({tu}).object;
      check(before && (target != &ast::x86_64_linux || image(warm)),
            "the grouped record pointer null guard emits code and links on Linux x86-64");
      // #4022. N3096 §6.5.9. Retain current comparison support in both orders.
      const std::string cast = "    if (input == ((void *)0)) return 29;\n";
      const std::string grouped = "    if ((0x0UL) == input) return 29;\n";
      for (const auto& condition : {changed, invalid, cast, grouped, initial}) {
        pl::Session cold;
        cold.set_source(tu, file, body, "check.o", {}, config);
        for (auto* session : {&warm, &cold}) {
          edit(*session, condition);
          const auto& front = session->get<pl::TuFront>(tu);
          const auto& native = session->get<pl::Tu>({tu});
          if (condition == invalid) {
            check(front.has_errors() && front.messages.size() == 1 &&
                  front.messages.front().where.ends_with(std::format("test.h:1:{}", invalid.find("9U") + 1)) &&
                  !native.object, "the nonzero operand is diagnosed at the included literal and clears old output");
          } else {
            check(!front.has_errors() && native.errors.empty() && before && native.object &&
                  (condition != initial || native.object == before) &&
                  (condition != changed || native.object != before),
                  "grouped null comparisons emit code and repair restores the original object");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "cold and resident record pointer guards agree through header edits and recovery");
      }
    }
  }
}

// #3919. N3096 §§6.3.2.1, 6.3.2.3 and 6.8.6.4. Adapt f0c84d2b9
// to the current pointer slots, direct result references and return path.
void tagless_pointer_results() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-tagless-result/select.c";
  constexpr auto header = "/c23-tagless-result/aliases.h";
  const std::string types =
      "typedef struct { int weight; } Load;\n"
      "typedef struct { int weight; } SeparateLoad;\n"
      "typedef Load ReadResult;\n"
      "typedef Load *LoadRef;\n"
      "typedef const Load *Borrowed;\n";
  constexpr auto include = "#include \"aliases.h\"\n";
  const std::string initial = std::string(include) +
      "Borrowed pick(Borrowed first, Borrowed second);\n"
      "const ReadResult *pick(Borrowed first, Borrowed const second) {\n"
      "  return second;\n"
      "}\n";
  auto changed = initial;
  changed.replace(changed.find("return second;"), std::string_view("return second;").size(), "return first;");

  const auto inspect = [&](pl::Session& session, std::string_view text, std::uint32_t selected) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("pick"), &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto signature = in.canonical(entity->type);
    if (fn == unit.functions.end() || !in.types.is<ast::TFunction>(signature) ||
        !tree.is<ast::Compound>(fn->body.tree)) return false;
    const auto function_type = in.types.get<ast::TFunction>(signature);
    const auto formals = in.seqs.elements(function_type.params);
    const auto pointer = in.canonical(function_type.ret);
    if (formals.size() != 2 || formals[0] != pointer || formals[1] != pointer || !ast::is_pointer(in, pointer) ||
        ast::cv_of(pointer) != ast::Cv::none || function_type.linkage != ast::LangLinkage::c) return false;
    const auto pointee = in.canonical(ast::pointee_of(in, pointer));
    if (!in.types.is<ast::TClass>(pointee) || ast::cv_of(pointee) != ast::Cv::const_) return false;
    const auto locals = in.seqs.elements(fn->body.locals);
    if (locals.size() != 2 || in.canonical(locals[0].type) != pointer ||
        in.canonical(locals[1].type) != ast::with_cv(pointer, ast::Cv::const_)) return false;

    const auto statements = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    if (statements.size() != 1 || !tree.is<ast::Return>(statements[0].id)) return false;
    const auto result = tree.get<ast::Return>(statements[0].id).value;
    if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(result.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != pointer ||
        !tree.is<ast::LocalRef>(read.operand.id)) return false;
    const auto local = tree.get<ast::LocalRef>(read.operand.id);
    const auto operand = fn->body_offset + statements[0].at + result.at + read.operand.at;
    if (local.local != selected || in.canonical(local.info.type) != in.canonical(locals[selected].type) ||
        local.info.category != ast::ValueCategory::lvalue ||
        session.byte_offset(tu, {fn->item, operand}) != text.find("return ") + 7) return false;
    const auto result_alias = static_cast<std::uint32_t>(text.find("ReadResult"));
    const auto resolved = session.get<pl::DefinitionAt>({tu, pp::path_id(file), result_alias});
    if (!resolved || resolved->path != header || resolved->offset != types.find("ReadResult")) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const ir::BlockId entry{0};
    const auto params = body.params_of(entry);
    if (params.size() != 3) return false; // state and two pointer values
    std::array<std::optional<ir::ValueId>, 2> slots;
    for (const auto node : body.nodes_of(entry)) {
      if (body.node(node).op != ir::Op::store) continue;
      const auto ops = body.operands_of(node);
      if (ops.size() != 3) return false;
      for (std::size_t i = 0; i < slots.size(); ++i) {
        if (ops[2] != params[i + 1]) continue;
        if (slots[i]) return false;
        slots[i] = ops[1];
      }
    }
    if (!slots[0] || !slots[1] || slots[0] == slots[1]) return false;
    const auto end = body.terminator(entry);
    const auto operands = body.operands_of(end);
    if (body.node(end).op != ir::Op::ret || operands.size() != 2) return false;
    const auto result_value = body.value(operands.back());
    if (result_value.param) return false;
    const auto load = ir::NodeId(result_value.def);
    const auto load_operands = body.operands_of(load);
    return body.node(load).op == ir::Op::load && load_operands.size() == 2 &&
        load_operands[1] == *slots[selected];
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& session, std::string text) {
        session.db().set<pp::FileContent>(pp::path_id(header), types);
        session.set_source(tu, file, std::move(text), "selected.o", {}, config);
      };
      pl::Session warm;
      open(warm, initial);
      const auto original = warm.get<pl::Tu>({tu}).object;
      check(original && inspect(warm, initial, 1),
            "the direct result returns the second incoming pointer with its original pointee CV and typedef site");
      open(warm, changed);
      pl::Session cold;
      open(cold, changed);
      const auto edited = warm.get<pl::Tu>({tu}).object;
      check(original && edited && edited != original && edited == cold.get<pl::Tu>({tu}).object &&
            inspect(warm, changed, 0) && inspect(cold, changed, 0),
            "changing the selected formal reads the other pointer slot identically cold and resident");

      const auto rejected = [&](std::string_view definition, std::string_view token, std::string_view message) {
        const auto text = std::string(include) + std::string(definition);
        open(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        return !warm.get<pl::Tu>({tu}).object && front.has_errors() && front.messages.size() == 1 &&
            front.messages.front().text == message &&
            front.messages.front().offset == text.rfind(token);
      };
      constexpr auto incompatible = "incompatible pointer type in C record pointer return";
      check(rejected("LoadRef pick(Borrowed value) { return value; }\n", "value", incompatible) &&
            rejected("LoadRef pick(SeparateLoad *value) { return value; }\n", "value", incompatible),
            "discarded pointee const and distinct nominal referents diagnose the returned operand");
      check(rejected("Borrowed pick(LoadRef value) { return value; }\n", "value",
                     "adding pointee qualification in a C record pointer return is unsupported"),
            "a valid qualification addition remains deferred at the operand");
      constexpr auto bare = "C record pointer return currently needs a named pointer parameter or initialized local";
      check(rejected("LoadRef pick(LoadRef value) { return nullptr; }\n", "nullptr", bare) &&
            rejected("LoadRef pick(LoadRef value) { return (value); }\n", "(value)", bare) &&
            rejected("LoadRef pick(LoadRef value) { return value + 1; }\n", "+", bare) &&
            rejected("LoadRef source(LoadRef); LoadRef pick(LoadRef value) { return source(value); }\n",
                     "(value)", bare),
            "literal, grouped, arithmetic, and call pointer expressions keep their separate body gates");
      check(rejected("enum { known = 1 }; LoadRef pick(LoadRef value) { return known; }\n", "known", bare),
            "a visible enumerator is not an undeclared name or a pointer parameter");
      check(rejected("LoadRef pick(LoadRef value) { return missing; }\n", "missing",
                     "use of an undeclared name in C record pointer return") &&
            rejected("LoadRef pick(LoadRef value) { return; }\n", ";",
                     "expected a pointer name after C return"),
            "an undeclared or missing return operand diagnoses its written site");

      open(warm, initial);
      check(original && warm.get<pl::Tu>({tu}).object == original && inspect(warm, initial, 1),
            "repair restores the original returned slot, source site and native object");
    }
  }
}

// #4533. N3096 §§6.2.4, 6.3.2.1, 6.7.6.2, 6.7.10 and 6.8.6.4.
// The bound edit can change a local type without changing the returned value.
void record_result_locals() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/choose/select.c";
  constexpr auto header = "/choose/shape.h";
  const std::string initial = "#define N 2\ntypedef struct { int value; } State;\n";
  const std::string edited = "\n#define N 5\ntypedef struct { int value; } State;\n";
  const std::string root =
      "#include \"shape.h\"\n"
      "State *choose(State *left) {\n"
      "  int count = 2, index = 0, scratch[N];\n"
      "  State *cursor = left, *none = 0;\n"
      "  return cursor;\n}\n";
  // Independent #4533 provider. Different exits must read different slots.
  const std::string provider = R"(#include "shape.h"
State *choose(State *left, State *right, int select) {
    int count = 2, index = 0, scratch[N];
    scratch[0] = count;
    scratch[N-1] = index + 1;
    State *a = left, *b = right;
    if (select == scratch[0]) return a;
    if (select == scratch[N-1]) return b;
    State *none = 0;
    return none;
}
)";
  auto null_result = root;
  null_result.replace(root.rfind("cursor"), 6, "none");
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& text,
                           const std::string& shape, unsigned selected) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto bound = ast::int_value(in, target, target.size_type, shape == initial ? 2 : 5);
    const auto array = in.canonical(ast::array_of(in, target, integer, bound));
    if (slots.size() != 6 || slots[1].type != integer || slots[2].type != integer ||
        in.canonical(slots[3].type) != array || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto pointer = in.canonical(slots[0].type);
    if (!ast::is_pointer(in, pointer) || !in.types.is<ast::TClass>(ast::pointee_of(in, pointer)) ||
        in.canonical(slots[4].type) != pointer || in.canonical(slots[5].type) != pointer) return false;
    constexpr std::array names{"left", "count", "index", "scratch", "cursor", "none"};
    for (unsigned i = 1; i != slots.size(); ++i) {
      if (in.names.spelling(slots[i].name) != names[i] || !tree.is<ast::LocalVar>(slots[i].decl) ||
          bool(slots[i].flags & ast::local_flag::indeterminate) != (i == 3)) return false;
      const auto decl = tree.get<ast::LocalVar>(slots[i].decl);
      if (decl.local != i || (decl.init == ast::Child{}) != (i == 3)) return false;
    }
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 3 || !tree.is<ast::DeclStmt>(stmts[0].id) || !tree.is<ast::DeclStmt>(stmts[1].id) ||
        !tree.is<ast::Return>(stmts[2].id)) return false;
    const auto reads = [&](ast::Child expr, unsigned slot) {
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(expr.id);
      return read.conversion == ast::ConversionKind::lvalue_to_rvalue && in.canonical(read.info.type) == pointer &&
             tree.is<ast::LocalRef>(read.operand.id) && tree.get<ast::LocalRef>(read.operand.id).local == slot;
    };
    const auto value = tree.get<ast::Return>(stmts[2].id).value;
    const auto null = tree.get<ast::LocalVar>(slots[5].decl).init;
    if (!reads(tree.get<ast::LocalVar>(slots[4].decl).init, 0) || !reads(value, selected) ||
        !tree.is<ast::ImplicitConversion>(null.id) ||
        tree.get<ast::ImplicitConversion>(null.id).conversion != ast::ConversionKind::null_pointer ||
        s.byte_offset(tu, {fn.item, fn.body_offset + stmts[2].at + value.at}) != text.rfind(names[selected])) return false;
    const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(text.find("State *cursor"))});
    if (!site || site->path != header || site->offset != shape.find("State;")) return false;

    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto nodes = graph.nodes_of(ir::BlockId{0});
    const auto ret = graph.terminator(ir::BlockId{0});
    if (graph.node(ret).op != ir::Op::ret) return false;
    const auto returned = graph.value(graph.operands_of(ret).back());
    if (returned.param) return false;
    const auto load = ir::NodeId(returned.def);
    if (graph.node(load).op != ir::Op::load) return false;
    const auto address = graph.operands_of(load)[1];
    std::vector<ir::Op> scratch, result;
    for (auto node : nodes) {
      if (graph.node(node).op != ir::Op::alloc) continue;
      const auto slot = graph.results_of(node).back();
      const auto imms = graph.imms_of(node);
      if (imms.size() < 3 || imms[1] != std::to_underlying(ir::Storage::automatic)) return false;
      if (slot != address && imms[0] != std::to_underlying(array)) continue;
      if (slot != address && (imms[2] & 0xffu) != std::to_underlying(ir::Init::indeterminate)) return false;
      for (auto use : nodes)
        if (std::ranges::contains(graph.operands_of(use), slot))
          (slot == address ? result : scratch).push_back(graph.node(use).op);
    }
    // An explicit initializer stores its value before the lifetime begins in IR.
    return scratch == std::vector{ir::Op::obj__begin, ir::Op::obj__end, ir::Op::dealloc} &&
           result == std::vector{ir::Op::store, ir::Op::obj__begin, ir::Op::load, ir::Op::obj__end, ir::Op::dealloc};
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& shape, unsigned selected) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), shape);
          s->set_source(tu, file, text, "choose.o", {}, config);
          check(s->get<pl::Tu>({tu}).object && inspect(*s, *target, text, shape, selected),
                "return the initialized pointer before cleanup and never load the uninitialized array");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "checked record pointer returns agree cold and resident");
      };
      verify(root, initial, 4);
      const auto original = warm.get<pl::Tu>({tu}).object;
      verify(root, edited, 4);
      verify(null_result, edited, 5);
      for (auto shape : {&initial, &edited}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *shape);
          s->set_source(tu, file, provider, "choose.o", {}, config);
          const auto& unit = s->get<pl::TuUnit>(tu);
          check(!unit.front_failed && unit.functions.size() == 1 && s->get<pl::Tu>({tu}).object,
                "the two array stores and early pointer returns compile in a record-result function");
          if (unit.front_failed || unit.functions.size() != 1) continue;
          const auto& ir_fn = s->get<pl::FunctionIr>({tu, unit.functions.front().entity});
          check(ir_fn.body && ir::verify(*ir_fn.body) &&
                std::ranges::count(ir_fn.body->nodes, ir::Op::cond_br, &ir::Node::op) == 2,
                "both index checks guard their respective return paths");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "the array-bound edit on the full provider agrees cold and resident");
      }
      warm.set_source(tu, file, "#include \"shape.h\"\nState *f(State *p) { int scratch[N] = {1}; "
                      "State *q = 0; scratch[1] = 2; if (scratch[1]) return p; return q; }", "choose.o", {}, config);
      check(warm.get<pl::Tu>({tu}).object.has_value(), "initialize a local array before a store and an early return");
      const auto reject = [&](std::string_view body, std::string_view token, std::string_view reason = {}) {
        const auto text = "#include \"shape.h\"\n" + std::string(body);
        warm.set_source(tu, file, text, "choose.o", {}, config);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(token) &&
              (reason.empty() || front.messages.front().text == reason) && !warm.get<pl::Tu>({tu}).object, text);
      };
      constexpr auto unreadable = "C record pointer return currently needs a named pointer parameter or initialized local";
      // Subset guards only. Do not execute an indeterminate read.
      reject("State *f(State *p) { State *v; return v; }", "v;", unreadable);
      reject("State *f(State *p) { State *volatile v; return v; }", "v;", unreadable);
      reject("State *f(void) { void *raw; State *q = raw; return q; }", "raw;");
      reject("State *f(void) { void *raw; State *q = (raw); return q; }", "(raw)");
      // Grouping cannot admit a deferred void pointer call, but it
      // preserves the null pointer constant in both spellings.
      reject("void *get(void); State *f(void) { State *q = get(); return q; }", "get()");
      reject("void *get(void); State *f(void) { State *q = (get()); return q; }", "(get())");
      for (const auto value : {"(0)", "(nullptr)"}) {
        const auto text = std::format("#include \"shape.h\"\nState *f(void) {{ State *q = {}; return q; }}", value);
        warm.set_source(tu, file, text, "choose.o", {}, config);
        check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object, text);
      }
      reject("State *f(State *p) { State *q = p; }", "}");
      reject("State *f(State *p) { int p = 1; return p; }", "p = 1");
      constexpr auto incompatible = "incompatible pointer type in C record pointer return";
      reject("State *f(const State *p) { const State *q = p; return q; }", "q;", incompatible);
      reject("typedef struct { int value; } Other; State *f(Other *p) { Other *q = p; return q; }", "q;", incompatible);
      verify(root, initial, 4);
      check(original && original == warm.get<pl::Tu>({tu}).object, "repair restores the original native object");
    }
  }
}

// #3916, #4020 and #4022. N3096 §§6.3.2.1, 6.3.2.3, 6.5.2.3, 6.5.16.1 and 6.8.3.
// Adapt fe0f72b9e, 346bac8c9 and d9f4ad8c5 with the ELF target guard from af2728631.
void null_pointer_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-null-member-store/store.c";
  constexpr auto header = "/c23-null-member-store/layout.h";
  const std::string layout =
      "typedef void (*Signal)(void);\n"
      "typedef struct Entry {\n"
      "  int code;\n"
      "  const char *memo;\n"
      "  char *spare;\n"
      "  const int seal;\n"
      "  Signal hook;\n"
      "} Entry;\n"
      "typedef Entry *EntryRef;\n"
      "typedef const Entry *ReadEntryRef;\n"
      "#define DROP_POINTER 0\n";
  constexpr std::string_view fields = "  const char *memo;\n  char *spare;\n";
  auto moved = layout;
  moved.replace(moved.find(fields), fields.size(), "  char *spare;\n  const char *memo;\n");
  auto locked = layout;
  locked.replace(locked.find("*memo"), 1, "*const ");
  auto volatile_field = layout;
  volatile_field.replace(volatile_field.find("*memo"), 1, "*volatile ");
  constexpr std::string_view macro = "DROP_POINTER ";
  auto keyword_layout = moved;
  keyword_layout.replace(keyword_layout.find(macro) + macro.size(), 1, "nullptr");
  auto cast_layout = moved;
  cast_layout.replace(cast_layout.find(macro) + macro.size(), 1, "((void *)(0x0UL))");
  auto qualified_cast = cast_layout;
  qualified_cast.insert(qualified_cast.find("void *", qualified_cast.find(macro)), "const ");
  constexpr auto include = "#include \"layout.h\"\n";
  const std::string program = std::string(include) +
      "int wipe(struct Entry *box);\n"
      "int wipe(EntryRef const box) {\n"
      "  if (box == 0) return 23;\n"
      "  box->memo = DROP_POINTER;\n"
      "  return 29;\n"
      "}\n";

  enum class NullSource { zero, keyword, cast };
  const auto inspect = [&](pl::Session& session, std::string_view records, std::uint32_t ordinal,
                           NullSource form = NullSource::zero, std::string_view spare_source = {}) {
    const bool spare = !spare_source.empty();
    const auto text = spare ? spare_source : std::string_view(program);
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (statements.size() != 3 || !tree.is<ast::If>(statements[0].id) ||
        !tree.is<ast::ExprStmt>(statements[1].id) || !tree.is<ast::Return>(statements[2].id)) return false;
    const auto operation = tree.get<ast::ExprStmt>(statements[1].id).expr;
    if (!tree.is<ast::ImplicitConversion>(operation.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(operation.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
    const auto assign = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (assign.op != ast::AssignOp::assign || !tree.is<ast::Member>(assign.lhs.id) ||
        !tree.is<ast::ImplicitConversion>(assign.rhs.id)) return false;
    const auto member = tree.get<ast::Member>(assign.lhs.id);
    const auto null = tree.get<ast::ImplicitConversion>(assign.rhs.id);
    const auto pointer = in.canonical(member.info.type);
    if (assign.info.category != ast::ValueCategory::prvalue || in.canonical(assign.info.type) != pointer ||
        !member.arrow || member.reference || member.field != ordinal ||
        member.info.category != ast::ValueCategory::lvalue || ast::cv_of(pointer) != ast::Cv::none ||
        !ast::is_pointer(in, pointer) || in.canonical(assign.computation) != pointer ||
        null.conversion != ast::ConversionKind::null_pointer || in.canonical(null.info.type) != pointer ||
        !tree.is<ast::ImplicitConversion>(member.object.id)) return false;
    auto operand = null.operand;
    if (form == NullSource::cast) {
      if (!tree.is<ast::Paren>(operand.id) || tree.width(operand.id) != 9) return false;
      const auto outer = tree.get<ast::Paren>(operand.id);
      if (!tree.is<ast::ImplicitConversion>(outer.operand.id)) return false;
      const auto cast = tree.get<ast::ImplicitConversion>(outer.operand.id);
      const auto void_pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
      if (in.canonical(outer.info.type) != void_pointer || cast.conversion != ast::ConversionKind::null_pointer ||
          in.canonical(cast.info.type) != void_pointer || !tree.is<ast::Paren>(cast.operand.id)) return false;
      const auto inner = tree.get<ast::Paren>(cast.operand.id);
      operand = {inner.operand.id, operand.at + outer.operand.at + cast.operand.at + inner.operand.at};
    }
    if (!tree.is<ast::Literal>(operand.id)) return false;
    const auto character = in.canonical(ast::pointee_of(in, pointer));
    const auto zero = tree.get<ast::Literal>(operand.id);
    if (ast::builtin_of(in, character) != ast::Builtin::char_ || ast::cv_of(character) != (spare ? ast::Cv::none : ast::Cv::const_))
      return false;
    const auto zero_type = ast::builtin_of(in, zero.info.type);
    if (form == NullSource::keyword) {
      if (zero_type != ast::Builtin::nullptr_t || !in.values.is<ast::VNullptr>(zero.value)) return false;
    } else if (zero_type != (form == NullSource::cast ? ast::Builtin::unsigned_long : ast::Builtin::int_) ||
               !in.values.is<ast::VInt>(zero.value) || ast::int_bits(in, zero.value) != ast::Bits128{}) {
      return false;
    }
    const auto base = tree.get<ast::ImplicitConversion>(member.object.id);
    if (base.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(base.operand.id))
      return false;
    const auto local = tree.get<ast::LocalRef>(base.operand.id);
    const auto receiver_pointer = in.canonical(base.info.type);
    if (local.local != 0 || ast::cv_of(in.canonical(local.info.type)) != ast::Cv::const_ ||
        ast::cv_of(receiver_pointer) != ast::Cv::none || !ast::is_pointer(in, receiver_pointer)) return false;
    const auto receiver = in.canonical(ast::pointee_of(in, receiver_pointer));
    if (ast::cv_of(receiver) != ast::Cv::none || !in.types.is<ast::TClass>(receiver)) return false;

    const auto at = [&](std::uint32_t offset) {
      return session.byte_offset(tu, {fn.item, fn.body_offset + offset});
    };
    const auto assignment_at = statements[1].at + operation.at + discard.operand.at;
    const auto base_at = assignment_at + assign.lhs.at + member.object.at + base.operand.at;
    const auto written = text.find(spare ? "box->spare" : "box->memo");
    const auto field_use = static_cast<std::uint32_t>(written + 5);
    const auto rhs = spare ? (form == NullSource::keyword ? "nullptr" : "0") : "DROP_POINTER";
    const auto rhs_use = text.find(rhs, field_use);
    if (at(base_at) != written || at(base_at + 2) != field_use ||
        at(base_at + 3) != text.find('=', field_use) ||
        at(assignment_at + assign.rhs.at + null.operand.at) != rhs_use ||
        at(assignment_at + assign.rhs.at + operand.at) != rhs_use)
      return false;
    if (form == NullSource::cast) {
      const auto& region = session.get<pp::Pp>(pp::FileId{tu.n});
      const auto cast_spelling = records.find("void *", records.find(macro));
      const auto zero_spelling = records.find("0x0UL", cast_spelling);
      bool saw_cast = false;
      bool saw_zero = false;
      for (std::size_t i = 0; i < region.tokens.size(); ++i) {
        const auto spelling = region.locs[i];
        if (spelling.expansion == 0 || region.files[spelling.file] != header) continue;
        const auto expansion = region.site(i);
        if (region.files[expansion.file] != file || expansion.offset != rhs_use) continue;
        saw_cast |= spelling.offset == cast_spelling;
        saw_zero |= spelling.offset == zero_spelling;
      }
      if (!saw_cast || !saw_zero) return false;
    }
    const auto& front = session.get<pl::TuFront>(tu);
    const auto declared = std::ranges::find(front.declared, member.member, [](const auto& declaration) {
      return declaration.first;
    });
    const auto definition = session.get<pl::DefinitionAt>({tu, pp::path_id(file), field_use});
    const auto field_byte = records.find(spare ? "spare;" : "memo;");
    if (declared == front.declared.end() || session.byte_offset(tu, declared->second) != field_byte ||
        !definition || definition->path != header || definition->offset != field_byte) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto entry = body.terminator(ir::BlockId{0});
    const auto edges = body.succs_of(entry);
    if (body.node(entry).op != ir::Op::cond_br || edges.size() != 2 || edges[0].target == edges[1].target ||
        body.node(body.terminator(edges[0].target)).op != ir::Op::ret ||
        std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != 1) return false;
    const auto taken = body.nodes_of(edges[1].target);
    const auto address = std::ranges::find(taken, ir::Op::ptr_member, [&](auto node) { return body.node(node).op; });
    if (address == taken.end()) return false;
    const auto steps = body.imms_of(*address);
    if (steps.size() != 3 || steps[1] != 1 || steps[2] != ir::encode({ir::Step::field, ordinal})) return false;
    const auto slot = body.results_of(*address).front();
    const auto accesses = [&](auto node) {
      const auto operands = body.operands_of(node);
      return operands.size() >= 2 && operands[1] == slot;
    };
    if (std::ranges::any_of(taken, [&](auto node) { return body.node(node).op == ir::Op::load && accesses(node); }))
      return false;
    return std::ranges::count_if(taken, [&](auto node) {
      if (body.node(node).op != ir::Op::store || !accesses(node) ||
          (body.node(node).flags & ir::bit(ir::Flag::volatile_)) != 0) return false;
      const auto operands = body.operands_of(node);
      if (operands.size() != 3 || body.value(operands.back()).type != ir::Ty::of(pointer)) return false;
      const auto constant = ir::NodeId(body.value(operands.back()).def);
      const auto imms = body.imms_of(constant);
      return body.node(constant).op == ir::Op::const_ && imms.size() == 1 &&
          in.values.is<ast::VNullptr>(static_cast<ast::ConstId>(imms.front()));
    }) == 1;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto records = [&](pl::Session& session, const std::string& text) {
        session.db().set<pp::FileContent>(pp::path_id(header), text);
      };
      const auto install = [&](pl::Session& session, std::string text) {
        session.set_source(tu, file, std::move(text), "store.o", {}, config);
      };
      pl::Session warm;
      records(warm, layout);
      install(warm, program);
      const auto original = warm.get<pl::Tu>({tu}).object;
      check(original && inspect(warm, layout, 1),
            "the guarded C store targets the named const-char pointer and keeps its operand sites");
      auto direct = program;
      direct.replace(direct.find("EntryRef const"), std::string_view("EntryRef const").size(), "Entry *const");
      direct.replace(direct.find("memo = DROP_POINTER"), std::string_view("memo = DROP_POINTER").size(),
                     "spare = nullptr");
      install(warm, direct);
      const auto spare = warm.get<pl::Tu>({tu}).object;
      pl::Session direct_cold;
      records(direct_cold, layout);
      install(direct_cold, direct);
      check(original && spare && spare != original && spare == direct_cold.get<pl::Tu>({tu}).object,
            "the direct typedef store changes the field offset and matches its cold object");
      check(inspect(warm, layout, 2, NullSource::keyword, direct) &&
            inspect(direct_cold, layout, 2, NullSource::keyword, direct),
            "the typedef receiver stores nullptr in the mutable char pointer");
      auto raw = direct;
      raw.replace(raw.find("Entry *const"), std::string_view("Entry *const").size(), "struct Entry *const");
      raw.replace(raw.find("nullptr"), 7, "0");
      install(warm, raw);
      pl::Session raw_cold;
      records(raw_cold, layout);
      install(raw_cold, raw);
      const auto tagged = warm.get<pl::Tu>({tu}).object;
      check(original && tagged && tagged != original && tagged == raw_cold.get<pl::Tu>({tu}).object,
            "the tag store changes the field offset and matches its cold object");
      check(inspect(warm, layout, 2, NullSource::zero, raw) &&
            inspect(raw_cold, layout, 2, NullSource::zero, raw),
            "the tag receiver converts zero to the same null store in the mutable char pointer");
      install(warm, program);
      check(original && warm.get<pl::Tu>({tu}).object == original && inspect(warm, layout, 1),
            "reinstating the preformed pointer alias recovers the qualified field before the header edit");
      // Keep memo at ordinal 1 but move its offset from 8 to 24 on all three targets.
      auto widened = layout;
      widened.insert(widened.find("code;") + 4, "[5]");
      records(warm, widened);
      pl::Session widened_cold;
      records(widened_cold, widened);
      install(widened_cold, program);
      const auto displaced = warm.get<pl::Tu>({tu}).object;
      check(original && displaced && displaced != original && displaced == widened_cold.get<pl::Tu>({tu}).object &&
            inspect(warm, widened, 1) && inspect(widened_cold, widened, 1),
            "a wider preceding field invalidates the store offset without changing its ordinal");
      records(warm, layout);
      check(original && warm.get<pl::Tu>({tu}).object == original && inspect(warm, layout, 1),
            "shrinking the prefix restores the original store offset and field declaration");
      records(warm, moved);
      pl::Session cold;
      records(cold, moved);
      install(cold, program);
      const auto changed = warm.get<pl::Tu>({tu}).object;
      check(original && changed && changed != original && changed == cold.get<pl::Tu>({tu}).object &&
            inspect(warm, moved, 2) && inspect(cold, moved, 2),
            "moving the same field updates its ordinal, declaration, and object identically cold and resident");
      for (const auto replacement : {"(0x0UL)", "((nullptr))", "(0 + 0)", "((void *)0)"}) {
        auto grouped = moved;
        grouped.replace(grouped.find(macro) + macro.size(), 1, replacement);
        records(warm, grouped);
        const auto& result = warm.get<pl::Tu>({tu});
        check(result.object && result.errors.empty(),
              "grouped and computed null pointer constants emit a member store");
      }
      records(warm, keyword_layout);
      check(warm.get<pl::Tu>({tu}).object && inspect(warm, keyword_layout, 2, NullSource::keyword),
            "the header's nullptr retains its literal type and lowers to one typed null store");
      records(warm, cast_layout);
      pl::Session cast_cold;
      records(cast_cold, cast_layout);
      install(cast_cold, program);
      const auto cast_object = warm.get<pl::Tu>({tu}).object;
      check(cast_object && cast_object == cast_cold.get<pl::Tu>({tu}).object &&
            inspect(warm, cast_layout, 2, NullSource::cast) && inspect(cast_cold, cast_layout, 2, NullSource::cast),
            "both compiles retain the grouped void cast, macro definition and use sites, and one typed null store");
      constexpr auto pointer_rhs = "C pointer member assignment currently requires a null pointer constant";
      records(warm, qualified_cast);
      const auto& expansion_error = warm.get<pl::TuFront>(tu);
      check(expansion_error.has_errors() && expansion_error.messages.size() == 1 &&
            expansion_error.messages.front().text == pointer_rhs &&
            expansion_error.messages.front().offset == program.find("DROP_POINTER") && !warm.get<pl::Tu>({tu}).object,
            "a qualified void cast after a header edit diagnoses the original macro use");

      const auto rejected = [&](std::string_view recipient, std::string_view statement, std::string_view token,
                                std::string_view message, const std::string& shape, std::string_view noted = {}) {
        const auto text = std::string(include) + std::format("int wipe({} box) {{ {} return 29; }}\n", recipient, statement);
        records(warm, shape);
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        if (!front.has_errors() || front.messages.size() != 1 || warm.get<pl::Tu>({tu}).object) return false;
        const auto& error = front.messages.front();
        if (error.text != message || error.offset != text.rfind(token)) return false;
        if (noted.empty()) return true;
        const auto offset = shape.find(noted);
        const auto line = std::ranges::count(std::string_view(shape).substr(0, offset), '\n') + 1;
        const auto column = offset - shape.rfind('\n', offset);
        return error.notes.size() == 1 && error.notes.front().source && error.notes.front().source->file == header &&
            error.notes.front().source->first.line == line && error.notes.front().source->first.column == column;
      };
      constexpr auto immutable = "C assignment requires a modifiable struct member";
      check(rejected("ReadEntryRef", "box->memo = 0;", "memo", immutable, layout, "memo;") &&
            rejected("EntryRef", "box->memo = nullptr;", "memo", immutable, locked, "memo;"),
            "pointee const and field-pointer const diagnose the selected member with its declaration note");
      constexpr auto wrong_kind =
          "C member assignment currently requires a nonvolatile int, unsigned int, unsigned long, "
          "short, unsigned short, ordinary enum, char pointer, record pointer, or C function pointer field";
      constexpr auto callback_rhs = "C callback member assignment currently requires one visible C function name";
      check(rejected("EntryRef", "box->hook = nullptr;", "nullptr", callback_rhs, layout) &&
            rejected("EntryRef", "box->memo = ((void *)0);", "memo", wrong_kind, volatile_field, "memo;") &&
            rejected("ReadEntryRef", "box->memo = ((void *)0);", "memo", immutable, layout, "memo;"),
            "the null callback operand and qualified targets diagnose their respective tokens");
      check(rejected("EntryRef", "box->memo = 73;", "73", pointer_rhs, layout) &&
            rejected("EntryRef", "box->memo *= 0;", "*=", "unsupported C member assignment operator for this field", layout),
            "an inadmissible operand or assignment operator preserves its exact site");
      install(warm, std::string(include) + "int wipe(EntryRef box) { box->memo += 0; return 29; }\n");
      check(warm.get<pl::Tu>({tu}).object.has_value(), "pointer arithmetic preserves the const character pointee");
      check(rejected("EntryRef", "box->memo = nullptr; box->spare = 7;", "7;", pointer_rhs, layout),
            "a bad operand in the second store refuses the complete body at that operand");
      check(rejected("EntryRef", "box->memo = ((void *)3);", "((void *)3)", pointer_rhs, layout) &&
            rejected("EntryRef", "box->memo = ((char *)0);", "((char *)0)", pointer_rhs, layout) &&
            rejected("EntryRef", "box->memo = (void *)nullptr;", "(void *)nullptr", pointer_rhs, layout) &&
            rejected("EntryRef", "int zero = 0; box->memo = (void *)zero;", "(void *)zero", pointer_rhs, layout),
            "unsupported null casts and runtime operands diagnose the start of the right operand");

      records(warm, layout);
      install(warm, program);
      check(original && warm.get<pl::Tu>({tu}).object == original && inspect(warm, layout, 1),
            "repair restores the original member site, guarded store, and object");
    }
  }
}

void integer_member_store_sequences() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-member-sequence/store.c";
  constexpr auto header = "/c23-member-sequence/layout.h";
  constexpr auto layout =
      "typedef struct Packet {\n"
      "    int rank;\n"
      "    const char *memo;\n"
      "    unsigned int flags;\n"
      "    unsigned long serial;\n"
      "    const int seal;\n"
      "    volatile unsigned int monitor;\n"
      "    long raw;\n"
      "    unsigned int packed : 3;\n"
      "} Packet;\n"
      "typedef Packet *PacketRef;\n"
      "typedef const Packet *ReadPacketRef;\n";
  constexpr auto include = "#include \"layout.h\"\n";
  const std::string original = std::string(include) +
      "int revise(PacketRef const box, int mode) {\n"
      "    if (box == 0) return 11;\n"
      "    if (mode == 1) return 13;\n"
      "    box->rank = ((-17));\n"
      "    box->memo = nullptr;\n"
      "    box->flags = (0x80000007UL);\n"
      "    box->serial = ((0x10000000BUL));\n"
      "    box->rank = (+61U);\n"
      "    if (mode == 7) return 23;\n"
      "    return 29;\n}\n";
  struct Store {
    std::string_view field, rhs;
    std::uint32_t ordinal;
    std::optional<ast::Builtin> destination;
    ast::Builtin literal;
    unsigned groups;
    std::optional<ast::UnaryOp> sign;
    std::uint64_t magnitude;
  };
  using enum ast::Builtin;
  constexpr std::array stores{
      Store{"rank", "((-17))", 0, int_, int_, 2, ast::UnaryOp::minus, 17},
      Store{"memo", "nullptr", 1, std::nullopt, nullptr_t, 0, std::nullopt, 0},
      Store{"flags", "(0x80000007UL)", 2, unsigned_int, unsigned_long, 1, std::nullopt, 0x80000007},
      Store{"serial", "((0x10000000BUL))", 3, unsigned_long, unsigned_long, 2, std::nullopt, 0x10000000B},
      Store{"rank", "(+61U)", 0, int_, unsigned_int, 1, ast::UnaryOp::plus, 61},
  };
  auto revised_stores = stores;
  revised_stores[3].rhs = "((0x200000019UL))";
  revised_stores[3].magnitude = 0x200000019;
  auto revised = "\n" + original;
  revised.replace(revised.find(stores[3].rhs), stores[3].rhs.size(), revised_stores[3].rhs);

  const auto inspect = [&](pl::Session& session, std::string_view text, const auto& expected) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (statements.size() != expected.size() + 4 || !tree.is<ast::If>(statements[0].id) ||
        !tree.is<ast::If>(statements[1].id) || !tree.is<ast::If>(statements[statements.size() - 2].id) ||
        !tree.is<ast::Return>(statements.back().id)) return false;
    const auto memo_type = ast::pointer_to(in, ast::builtin(in, char_, ast::Cv::const_));
    const auto destination = [&](const Store& store) {
      return store.destination ? ast::builtin(in, *store.destination) : memo_type;
    };
    const auto at = [&](ast::u32 offset) {
      return session.byte_offset(tu, {fn.item, fn.body_offset + offset});
    };
    std::size_t before = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto& store = expected[i];
      const auto& statement = statements[i + 2];
      if (!tree.is<ast::ExprStmt>(statement.id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(statement.id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
      const auto assign = tree.get<ast::ScalarAssign>(discard.operand.id);
      if (assign.op != ast::AssignOp::assign || !tree.is<ast::Member>(assign.lhs.id)) return false;
      const auto member = tree.get<ast::Member>(assign.lhs.id);
      const auto type = destination(store);
      if (assign.info.category != ast::ValueCategory::prvalue || in.canonical(assign.info.type) != type ||
          !member.arrow || member.field != store.ordinal || member.info.category != ast::ValueCategory::lvalue ||
          in.canonical(member.info.type) != type || in.canonical(assign.computation) != type ||
          !tree.is<ast::ImplicitConversion>(member.object.id)) return false;
      const auto base = tree.get<ast::ImplicitConversion>(member.object.id);
      if (base.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(base.operand.id) ||
          tree.get<ast::LocalRef>(base.operand.id).local != 0) return false;

      const auto literal_type = ast::builtin(in, store.literal);
      auto value = assign.rhs.id;
      if (type != literal_type) {
        if (!tree.is<ast::ImplicitConversion>(value)) return false;
        const auto convert = tree.get<ast::ImplicitConversion>(value);
        const auto kind = store.destination ? ast::ConversionKind::integral : ast::ConversionKind::null_pointer;
        if (convert.conversion != kind || in.canonical(convert.info.type) != type) return false;
        value = convert.operand.id;
      }
      for (unsigned group = 0; group < store.groups; ++group) {
        if (!tree.is<ast::Paren>(value)) return false;
        value = tree.get<ast::Paren>(value).operand.id;
      }
      if (store.sign) {
        if (!tree.is<ast::Unary>(value)) return false;
        const auto unary = tree.get<ast::Unary>(value);
        if (unary.op != *store.sign || in.canonical(unary.info.type) != literal_type) return false;
        value = unary.operand.id;
      }
      if (!tree.is<ast::Literal>(value)) return false;
      const auto literal = tree.get<ast::Literal>(value);
      if (in.canonical(literal.info.type) != literal_type ||
          (store.destination ? ast::int_bits(in, literal.value) != ast::Bits128{store.magnitude, 0}
                             : !in.values.is<ast::VNullptr>(literal.value))) return false;

      const auto head = text.find(std::format("box->{}", store.field), before);
      const auto rhs = text.find(store.rhs, head);
      const auto semicolon = text.find(';', rhs);
      const auto assign_at = statement.at + expr.at + discard.operand.at;
      const auto base_at = assign_at + assign.lhs.at + member.object.at + base.operand.at;
      const auto rhs_at = assign_at + assign.rhs.at;
      const auto rhs_end = store.groups ? rhs + store.rhs.size() - 1 : rhs;
      if (at(base_at) != head || at(base_at + 2) != head + 5 || at(rhs_at) != rhs ||
          at(rhs_at + tree.width(assign.rhs.id) - 1) != rhs_end ||
          at(statement.at + tree.width(statement.id) - 1) != semicolon) return false;
      const auto definition = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(head + 5)});
      if (!definition || definition->path != header || definition->offset !=
          std::string_view(layout).find(std::format("{};", store.field))) return false;
      before = semicolon + 1;
    }

    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    ir::BlockId active{0};
    for (unsigned guard = 0; guard < 2; ++guard) {
      const auto test = body.terminator(active);
      const auto branches = body.succs_of(test);
      if (body.node(test).op != ir::Op::cond_br || branches.size() != 2 ||
          body.node(body.terminator(branches[0].target)).op != ir::Op::ret) return false;
      active = branches[1].target;
    }
    const auto trailing = body.terminator(active);
    const auto endings = body.succs_of(trailing);
    if (body.node(trailing).op != ir::Op::cond_br || endings.size() != 2 ||
        !std::ranges::all_of(endings, [&](auto edge) { return body.node(body.terminator(edge.target)).op == ir::Op::ret; }))
      return false;
    std::vector<ir::NodeId> addresses;
    for (std::uint32_t i = 0; i < body.nodes.size(); ++i)
      if (body.nodes[i].op == ir::Op::ptr_member) addresses.push_back(ir::NodeId(i));
    std::size_t index = 0;
    std::optional<ir::ValueId> previous;
    const auto taken = body.nodes_of(active);
    for (std::uint32_t i = 0; i < body.nodes.size(); ++i) {
      const auto node = ir::NodeId(i);
      const auto op = body.node(node).op;
      if (op != ir::Op::store && op != ir::Op::load) continue;
      const auto operands = body.operands_of(node);
      const auto address = std::ranges::find_if(addresses, [&](auto member) {
        return body.results_of(member).front() == operands[1];
      });
      if (address == addresses.end()) continue;
      if (op != ir::Op::store || index >= expected.size() || std::ranges::find(taken, node) == taken.end() ||
          operands.size() != 3 || (previous && operands[0] != *previous) ||
          (body.node(node).flags & ir::bit(ir::Flag::volatile_)) != 0) return false;
      const auto steps = body.imms_of(*address);
      const auto& store = expected[index++];
      if (steps.size() != 3 || steps[1] != 1 || steps[2] != ir::encode({ir::Step::field, store.ordinal}) ||
          body.value(operands.back()).type != ir::Ty::of(destination(store))) return false;
      previous = body.results_of(node).front();
    }
    return index == expected.size();
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& session, std::string text) {
        session.db().set<pp::FileContent>(pp::path_id(header), std::string(layout));
        session.set_source(tu, file, std::move(text), "store-sequence.o", {}, config);
      };
      const auto object = [&](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
      pl::Session warm;
      install(warm, original);
      const auto first = object(warm);
      const bool elf = target != &ast::aarch64_darwin;
      const auto first_bytes = elf ? object_bytes(warm) : std::nullopt;
      check(first && inspect(warm, original, stores),
            "retain typed grouped member stores and source sites in order between the early and trailing returns");
      install(warm, revised);
      pl::Session cold;
      install(cold, revised);
      const auto changed = object(warm);
      check(first && changed && changed != first && changed == object(cold) &&
            inspect(warm, revised, revised_stores) && inspect(cold, revised, revised_stores),
            "editing the wide member value and source sites agrees between the resident and cold objects");
      if (elf) {
        const auto changed_bytes = object_bytes(warm);
        check(first_bytes && changed_bytes && changed_bytes != first_bytes && changed_bytes == object_bytes(cold),
              "the resident edit produces the same changed bytes as a cold ELF compile");
      }

      const auto reject = [&](std::string_view parameter, std::string_view operation, std::string_view token,
                              std::string_view message, std::string_view note = {}) {
        const auto text = std::string(include) +
            std::format("int revise({} box, int mode) {{ {} return 29; }}\n", parameter, operation);
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        if (!front.has_errors() || front.messages.size() != 1 || object(warm)) return false;
        const auto& error = front.messages.front();
        if (error.text != message || error.offset != text.rfind(token)) return false;
        if (note.empty()) return error.notes.empty();
        const auto location = std::string_view(layout).find(note);
        const auto line = std::ranges::count(std::string_view(layout).substr(0, location), '\n') + 1;
        const auto column = location - std::string_view(layout).rfind('\n', location);
        return error.notes.size() == 1 && error.notes.front().source && error.notes.front().source->file == header &&
            error.notes.front().source->first.line == line && error.notes.front().source->first.column == column;
      };
      constexpr auto immutable = "C assignment requires a modifiable struct member";
      constexpr auto wrong_field =
          "C member assignment currently requires a nonvolatile int, unsigned int, unsigned long, "
          "short, unsigned short, ordinary enum, char pointer, record pointer, or C function pointer field";
      check(reject("ReadPacketRef", "box->flags = (3U);", "flags", immutable, "flags;") &&
            reject("PacketRef", "box->seal = 3;", "seal", immutable, "seal;"),
            "const qualification of the receiver or integer field rejects the write with the field declaration note");
      check(reject("PacketRef", "box->monitor = 3U;", "monitor", wrong_field, "monitor;") &&
            reject("PacketRef", "box->raw = 3;", "raw", wrong_field, "raw;") &&
            reject("PacketRef", "box->packed = 3U;", "packed", wrong_field, "packed :"),
            "volatile, signed-long and bit-field targets retain their exact declaration notes");
      check(reject("PacketRef", "box->rank = 3; box->missing = 1;", "missing", "no such C struct member in assignment"),
            "an invalid later field prevents emission at the written source token");
      install(warm, std::string(include) + "int revise(PacketRef box, int mode) { box->flags += 2; return 29; }");
      check(object(warm).has_value(), "unsigned compound through a pointer typedef");
      install(warm, std::string(include) + "int revise(PacketRef box, int mode) { box->rank = mode; return 29; }");
      check(object(warm).has_value(), "an ordinary integer parameter supplies the field value");

      install(warm, original);
      check(first && object(warm) == first && inspect(warm, original, stores),
            "repair restores the original guarded member stores, definition sites, and target object");
      if (elf)
        check(first_bytes && object_bytes(warm) == first_bytes, "repair restores the original ELF bytes");
    }
  }
}

// #4067. N3096 §§6.5, 6.5.16 and 6.5.16.1. Adapt a80c83529 to
// the shared scalar assignment path and the current target profiles.
void chained_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  static_assert(ast::relation<ast::ScalarAssign>(0, 1) == ast::Relation::unsequenced &&
                ast::relation<ast::ScalarAssign>(1, 0) == ast::Relation::unsequenced);
  static_assert(ast::relation<ast::Assign>(0, 1) == ast::Relation::after &&
                ast::relation<ast::Assign>(1, 0) == ast::Relation::before);
  constexpr auto file = "/c23-chain/store.c";
  constexpr auto header = "/c23-chain/tally.h";
  constexpr std::string_view layout =
      "typedef struct Tally {\n"
      "  unsigned long wide;\n  unsigned int small;\n  int third;\n"
      "  const int locked;\n  volatile unsigned int watched;\n"
      "  unsigned int packed : 3;\n  char *label;\n"
      "} Tally;\ntypedef Tally *TallyRef;\n";
  const auto program = [](std::string_view statement, std::string_view params = "TallyRef const state") {
    return std::format("#include \"tally.h\"\nint reset_tally({}) {{ {} return 73; }}\n", params, statement);
  };
  const auto original = program("state->wide = state->small = 4294967297UL;");
  const auto edited = "\n" + program("state->wide = state->small = 4294967363UL;");
  constexpr std::uint64_t original_value = 4294967297, edited_value = 4294967363;
  const auto inspect = [&](pl::Session& session, std::string_view text, std::uint64_t value) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("reset_tally"), &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    if (statements.size() != 2 || !tree.is<ast::ExprStmt>(statements[0].id) || !tree.is<ast::Return>(statements[1].id))
      return false;
    const auto expr = tree.get<ast::ExprStmt>(statements[0].id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discarded = tree.get<ast::ImplicitConversion>(expr.id);
    if (discarded.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discarded.operand.id))
      return false;
    const auto outer = tree.get<ast::ScalarAssign>(discarded.operand.id);
    const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto small = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto conversion_from = [&](ast::Child child, ast::QualType to) -> std::optional<ast::Child> {
      if (!tree.is<ast::ImplicitConversion>(child.id)) return std::nullopt;
      const auto step = tree.get<ast::ImplicitConversion>(child.id);
      if (step.conversion != ast::ConversionKind::integral || step.info.type != to) return std::nullopt;
      return ast::Child{step.operand.id, child.at + step.operand.at};
    };
    const auto inner_child = conversion_from(outer.rhs, wide);
    if (!inner_child || !tree.is<ast::ScalarAssign>(inner_child->id)) return false;
    const auto inner = tree.get<ast::ScalarAssign>(inner_child->id);
    if (outer.op != ast::AssignOp::assign || inner.op != ast::AssignOp::assign ||
        outer.computation != wide || inner.computation != small ||
        outer.info.category != ast::ValueCategory::prvalue || outer.info.type != wide ||
        inner.info.category != ast::ValueCategory::prvalue || inner.info.type != small) return false;
    const auto literal_child = conversion_from(inner.rhs, small);
    if (!literal_child || !tree.is<ast::Literal>(literal_child->id)) return false;
    const auto literal = tree.get<ast::Literal>(literal_child->id);
    if (literal.info.type != wide || ast::int_bits(in, literal.value) != ast::Bits128{value, 0}) return false;

    const auto at = [&](ast::u32 offset) {
      return session.byte_offset(tu, {fn->item, fn->body_offset + offset});
    };
    const auto outer_at = statements[0].at + expr.at + discarded.operand.at;
    const auto inner_at = outer_at + inner_child->at;
    const auto check_field = [&](ast::Child child, ast::u32 start, std::string_view name,
                                 ast::QualType type, ast::u32 ordinal) {
      if (!tree.is<ast::Member>(child.id)) return false;
      const auto member = tree.get<ast::Member>(child.id);
      if (!member.arrow || member.field != ordinal || member.info.type != type ||
          member.info.category != ast::ValueCategory::lvalue || tree.width(child.id) != 3 ||
          !tree.is<ast::ImplicitConversion>(member.object.id)) return false;
      const auto base = tree.get<ast::ImplicitConversion>(member.object.id);
      if (base.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(base.operand.id) ||
          tree.get<ast::LocalRef>(base.operand.id).local != 0) return false;
      const auto written = text.find(std::format("state->{}", name));
      const auto field = at(start + child.at + 2);
      const auto definition = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(field)});
      return at(start) == written && at(start + child.at) == written && field == written + 7 &&
          definition && definition->path == header && definition->offset == layout.find(name);
    };
    const auto written_literal = text.find(std::to_string(value));
    if (!check_field(outer.lhs, outer_at, "wide", wide, 0) || !check_field(inner.lhs, inner_at, "small", small, 1) ||
        at(outer_at + 3) != text.find('=', text.find("state->wide")) ||
        at(inner_at + 3) != text.find('=', text.find("state->small")) ||
        at(inner_at + literal_child->at) != written_literal ||
        at(outer_at + tree.width(discarded.operand.id) - 1) != written_literal ||
        at(inner_at + tree.width(inner_child->id) - 1) != written_literal ||
        at(statements[0].at + tree.width(statements[0].id) - 1) != text.find(';', written_literal)) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    std::array<std::optional<ir::NodeId>, 2> stores;
    for (const auto node : body.nodes_of(ir::BlockId{0})) {
      const auto op = body.node(node).op;
      if (op != ir::Op::store && op != ir::Op::load) continue;
      const auto operands = body.operands_of(node);
      const auto& address = body.value(operands[1]);
      if (address.param || body.node(ir::NodeId(address.def)).op != ir::Op::ptr_member) continue;
      const auto path = body.imms_of(ir::NodeId(address.def));
      if (op != ir::Op::store || path.size() != 3 || path[1] != 1) return false;
      const ast::u32 ordinal = path[2] == ir::encode({ir::Step::field, 0}) ? 0u : 1u;
      if (path[2] != ir::encode({ir::Step::field, ordinal}) || stores[ordinal]) return false;
      stores[ordinal] = node;
    }
    if (!stores[0] || !stores[1]) return false;
    const auto outer_value = body.operands_of(*stores[0]).back();
    const auto inner_value = body.operands_of(*stores[1]).back();
    const auto outer_conversion = ir::NodeId(body.value(outer_value).def);
    const auto inner_conversion = ir::NodeId(body.value(inner_value).def);
    if (body.value(outer_value).type != ir::Ty::of(wide) || body.value(inner_value).type != ir::Ty::of(small) ||
        body.node(outer_conversion).op != ir::Op::iconv || body.node(inner_conversion).op != ir::Op::iconv ||
        body.operands_of(outer_conversion).size() != 1 ||
        body.operands_of(outer_conversion).front() != inner_value ||
        body.operands_of(inner_conversion).size() != 1) return false;
    const auto original_constant = body.operands_of(inner_conversion).front();
    const auto definition = ir::NodeId(body.value(original_constant).def);
    if (body.value(original_constant).type != ir::Ty::of(wide) || body.node(definition).op != ir::Op::const_ ||
        body.imms_of(definition).size() != 1 ||
        body.imms_of(definition).front() != std::to_underlying(literal.value)) return false;
    if (std::ranges::count_if(body.nodes_of(ir::BlockId{0}), [&](ir::NodeId node) {
          const auto immediates = body.imms_of(node);
          return body.node(node).op == ir::Op::const_ && immediates.size() == 1 &&
                 immediates.front() == std::to_underlying(literal.value);
        }) != 1) return false;
    const auto boundary = [&](ir::Op op) {
      return std::ranges::find(body.nodes, op, &ir::Node::op) - body.nodes.begin();
    };
    const auto begin = boundary(ir::Op::useq__begin);
    const auto next = boundary(ir::Op::useq__next);
    for (auto marker : {ir::Op::useq__begin, ir::Op::useq__next, ir::Op::useq__end})
      if (std::ranges::count(body.nodes, marker, &ir::Node::op) != 1) return false;
    const auto end = boundary(ir::Op::useq__end);
    // Canonical IR may place a pure ptr_member next to its consuming
    // store. The receiver loads carry the two operands' sequencing.
    std::array<ir::NodeId, 2> loads;
    for (unsigned i = 0; i < 2; ++i) {
      const auto address = ir::NodeId(body.value(body.operands_of(*stores[i])[1]).def);
      const auto base = body.operands_of(address);
      if (base.size() != 1 || body.value(base.front()).param) return false;
      loads[i] = ir::NodeId(body.value(base.front()).def);
      if (body.node(loads[i]).op != ir::Op::load) return false;
    }
    return body.operands_of(loads[0])[1] == body.operands_of(loads[1])[1] &&
           begin < std::to_underlying(loads[0]) && std::to_underlying(loads[0]) < next &&
           next < std::to_underlying(loads[1]) && loads[1] < *stores[1] &&
           std::to_underlying(*stores[1]) < end && end < std::to_underlying(*stores[0]);
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& session, std::string text, std::string_view fields = {}) {
        session.db().set<pp::FileContent>(pp::path_id(header), std::string(fields.empty() ? layout : fields));
        session.set_source(tu, file, std::move(text), "chain.o", {}, config);
      };
      const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
      pl::Session warm, cold;
      install(warm, original);
      const auto before = object(warm);
      check(before && inspect(warm, original, original_value),
            "C chained assignment preserves both member spans, prvalues, conversions and separate stores");
      install(warm, edited);
      install(cold, edited);
      const auto after = object(warm);
      check(before && after && before != after && after == object(cold) &&
            inspect(warm, edited, edited_value) && inspect(cold, edited, edited_value),
            "an LP64 literal edit updates both converted stores and source sites cold and resident");
      const auto local = program("int x = 1; int y = 2; x = y = state->wide = state->small = 0;");
      install(warm, local);
      check(object(warm).has_value(), "local assignments consume the outer member assignment value");
      const auto reject = [&](std::string_view statement, std::string_view at,
                              std::string_view params = "TallyRef const state") {
        const auto text = program(statement, params);
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(at) &&
              !object(warm), statement);
      };
      reject("state->wide = other->small = 1;", "other->", "TallyRef state, TallyRef other");
      reject("state->small = state->small = 1;", "small");
      reject("state->wide = state->locked = 1;", "locked");
      reject("state->wide = state->watched = 1;", "watched");
      reject("state->wide = state->packed = 1;", "packed");
      reject("state->wide = state->label = 0;", "label");
      reject("state->wide = state->small = state->third = 1;", "state->third");
      reject("state->wide = (state++)->small = 1;", "state++");
      reject("state->wide = state->small = n;", "n;", "TallyRef state, int n");
      reject("state->wide = state->small = n++;", "n++", "TallyRef state, int n");
      const std::string overlap =
          "union Overlap { unsigned long wide; unsigned int small; };\n"
          "int reset_tally(union Overlap *state) { state->wide = state->small = 1; return 73; }\n";
      install(warm, overlap);
      const auto& union_diagnostic = warm.get<pl::TuFront>(tu);
      check(union_diagnostic.has_errors() && !union_diagnostic.messages.empty() &&
            union_diagnostic.messages.front().offset == overlap.rfind("union Overlap") && !object(warm),
            "overlapping union members remain outside the accepted receiver declaration");

      const auto excluded = [&](const std::string& fields, std::string_view statement, std::string_view member) {
        const auto text = program(statement);
        install(warm, text, fields);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(member) &&
              !object(warm), statement);
      };
      const std::string enumeration = "typedef enum { Off, On } Mode; struct Tally { int plain; Mode mode; }; "
                                      "typedef struct Tally *TallyRef;\n";
      excluded(enumeration, "state->plain = state->mode = 0;", "mode");
      excluded(enumeration, "state->mode = state->plain = 0;", "mode");
      if (mode == ast::Compatibility::gcc) {
        std::string atomic(layout);
        atomic.replace(layout.find("int third;"), std::string_view("int third;").size(), "_Atomic(int) third;");
        atomic += "int f(TallyRef state) { state->wide = state->third = 1; return 0; }";
        install(warm, atomic);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && !object(warm) && !front.messages.empty() &&
              (front.messages.front().offset == atomic.find("_Atomic") ||
               front.messages.front().offset == atomic.rfind("third")),
              "reject an atomic member at its declaration or its use in a chain");
      }
      install(warm, original);
      check(before && object(warm) == before && inspect(warm, original, original_value),
            "repair restores the original located assignments and target object");

      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/c23-chain/store.cpp",
          "struct Tally { unsigned long wide; unsigned int small; }; "
          "int f(Tally *p) { p->wide = p->small = 0; return 73; }", "chain.o", {}, config);
      const auto ordered = [&] {
        const auto& unit = cpp.get<pl::TuUnit>(tu);
        if (unit.front_failed || unit.functions.size() != 1) return false;
        const auto& lowered = cpp.get<pl::FunctionIr>({tu, unit.functions.front().entity});
        if (!lowered.body || !ir::verify(*lowered.body)) return false;
        const auto& graph = *lowered.body;
        unsigned selected = 0;
        for (auto node : graph.nodes_of(ir::BlockId{0})) {
          if (graph.node(node).op == ir::Op::useq__begin) return false;
          if (graph.node(node).op != ir::Op::ptr_member) continue;
          const auto path = graph.imms_of(node);
          if (selected >= 2 || path.size() != 3 || path[2] != ir::encode({ir::Step::field, 1u - selected}))
            return false;
          ++selected;
        }
        return selected == 2;
      };
      check(object(cpp) && ordered(), "C++ sequences the nested member assignment before the outer destination");
    }
  }
}

// #4025. N3096 §§6.8.2–4. Adapt 7d343a33b to the shared statement and
// scalar assignment representation. Both paths continue after the guarded store.
void guarded_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-guarded-store/store.c";
  constexpr auto header = "/c23-guarded-store/layout.h";
  const std::string layout =
      "typedef struct Journal {\n"
      "  int rank;\n"
      "  unsigned long serial;\n"
      "  const char *memo;\n"
      "  unsigned int flags;\n"
      "} Journal;\n"
      "typedef Journal *JournalRef;\n";
  auto moved = layout;
  constexpr std::string_view fields = "  unsigned long serial;\n  const char *memo;\n";
  moved.replace(moved.find(fields), fields.size(), "  const char *memo;\n  unsigned long serial;\n");
  auto locked = moved;
  locked.insert(locked.find("unsigned long serial"), "const ");
  constexpr auto include = "#include \"layout.h\"\n";
  const std::string program = std::string(include) +
      "int revise(JournalRef const box, int mode, int stop) {\n"
      "  if (box == 0) return 11;\n"
      "  if (mode & 1) box->serial = (0x100000003UL);\n"
      "  if (mode >= 2) { box->memo = nullptr; }\n"
      "  if (stop != 0) return 29;\n"
      "  box->rank = -7;\n"
      "  if (mode != 0) box->flags = 0x80000005U;\n"
      "  return 47;\n}\n";

  const auto inspect = [&](pl::Session& session, std::string_view records, std::uint32_t serial, std::uint32_t memo) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (statements.size() != 7 || !tree.is<ast::Return>(statements.back().id)) return false;
    const auto at = [&](ast::u32 offset) { return session.byte_offset(tu, {fn.item, fn.body_offset + offset}); };
    const auto branch = [&](ast::Child statement, std::string_view condition) -> ast::Child {
      if (!tree.is<ast::If>(statement.id)) return {ast::NodeId::none, 0};
      const auto node = tree.get<ast::If>(statement.id);
      const auto written = program.find(condition);
      if (node.init.id != ast::NodeId::none || node.else_.id != ast::NodeId::none ||
          at(statement.at) != written - 4 || at(statement.at + node.condition.at) != written)
        return {ast::NodeId::none, 0};
      return {node.then_.id, statement.at + node.then_.at};
    };
    const auto returns = [&](ast::Child child) {
      return child.id != ast::NodeId::none && tree.is<ast::Return>(child.id);
    };
    if (!returns(branch(statements[0], "box == 0")) || !returns(branch(statements[3], "stop != 0"))) return false;
    const auto braced = branch(statements[2], "mode >= 2");
    if (braced.id == ast::NodeId::none || !tree.is<ast::Compound>(braced.id)) return false;
    const auto open = program.find('{', program.find("mode >= 2"));
    const auto children = tree.children(tree.get<ast::Compound>(braced.id).stmts);
    if (children.size() != 1 || at(braced.at) != open ||
        at(braced.at + tree.width(braced.id) - 1) != program.find('}', open)) return false;
    const auto memo_type = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_));
    const auto serial_type = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto rank_type = ast::builtin(in, ast::Builtin::int_);
    const auto flags_type = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto assignment = [&](ast::Child statement, std::string_view field, std::string_view operand,
                                std::uint32_t ordinal, ast::QualType type) {
      if (statement.id == ast::NodeId::none || !tree.is<ast::ExprStmt>(statement.id)) return false;
      const auto expression = tree.get<ast::ExprStmt>(statement.id).expr;
      if (!tree.is<ast::ImplicitConversion>(expression.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expression.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
      const auto assign = tree.get<ast::ScalarAssign>(discard.operand.id);
      if (assign.op != ast::AssignOp::assign || !tree.is<ast::Member>(assign.lhs.id)) return false;
      const auto member = tree.get<ast::Member>(assign.lhs.id);
      const auto start = program.find(std::format("box->{}", field));
      const auto written_rhs = program.find(operand, start);
      const auto field_use = static_cast<ast::u32>(start + std::string_view("box->").size());
      const auto offset = statement.at + expression.at + discard.operand.at;
      if (assign.info.category != ast::ValueCategory::prvalue || in.canonical(assign.info.type) != type ||
          in.canonical(assign.computation) != type || !member.arrow || member.field != ordinal ||
          member.info.category != ast::ValueCategory::lvalue || in.canonical(member.info.type) != type ||
          at(statement.at) != start || at(offset + assign.lhs.at + 3) != program.find('=', start) ||
          at(offset + assign.lhs.at + 2) != field_use || at(offset + assign.rhs.at) != written_rhs ||
          at(statement.at + tree.width(statement.id) - 1) != program.find(';', written_rhs)) return false;
      const auto definition = session.get<pl::DefinitionAt>({tu, pp::path_id(file), field_use});
      return definition && definition->path == header && definition->offset == records.find(std::format("{};", field));
    };
    if (!assignment(branch(statements[1], "mode & 1"), "serial", "(0x100000003UL)", serial, serial_type) ||
        !assignment({children[0].id, braced.at + children[0].at}, "memo", "nullptr", memo, memo_type) ||
        !assignment(statements[4], "rank", "-7", 0, rank_type) ||
        !assignment(branch(statements[5], "mode != 0"), "flags", "0x80000005U", 3, flags_type)) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    struct Store { std::uint32_t ordinal; ast::QualType type; };
    const auto writes = [&](ir::BlockId block, std::optional<Store> expected) {
      unsigned count = 0;
      for (const auto node : body.nodes_of(block)) {
        if (body.node(node).op != ir::Op::ptr_member) continue;
        const auto steps = body.imms_of(node);
        if (!expected || steps.size() != 3 || steps[1] != 1 || steps[2] != ir::encode({ir::Step::field, expected->ordinal}))
          return false;
        const auto address = body.results_of(node).front();
        for (const auto user : body.nodes_of(block)) {
          const auto operands = body.operands_of(user);
          if (operands.size() < 2 || operands[1] != address) continue;
          if (body.node(user).op != ir::Op::store || operands.size() != 3 ||
              body.value(operands[2]).type != ir::Ty::of(expected->type)) return false;
          ++count;
        }
      }
      return count == (expected ? 1u : 0u);
    };
    ir::BlockId active{0};
    const auto advance = [&](std::optional<Store> selected_store, std::optional<Store> prior = std::nullopt) {
      if (!writes(active, prior)) return false;
      const auto head = body.terminator(active);
      const auto edges = body.succs_of(head);
      if (body.node(head).op != ir::Op::cond_br || edges.size() != 2 || edges[0].target == edges[1].target) return false;
      const auto selected = edges[0].target;
      active = edges[1].target;
      if (!writes(selected, selected_store)) return false;
      const auto tail = body.terminator(selected);
      if (!selected_store) return body.node(tail).op == ir::Op::ret;
      const auto continuation = body.succs_of(tail);
      return body.node(tail).op == ir::Op::br && continuation.size() == 1 && continuation[0].target == active;
    };
    return advance(std::nullopt) && advance(Store{serial, serial_type}) && advance(Store{memo, memo_type}) &&
        advance(std::nullopt) && advance(Store{3, flags_type}, Store{0, rank_type}) && writes(active, std::nullopt) &&
        body.node(body.terminator(active)).op == ir::Op::ret;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "guarded.o", {}, config);
      };
      const auto definitions = [&](pl::Session& session, const std::string& records) {
        session.db().set<pp::FileContent>(pp::path_id(header), records);
      };
      const auto object = [&](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
      pl::Session warm;
      definitions(warm, layout);
      install(warm, program);
      const auto first = object(warm);
      check(first && inspect(warm, layout, 1, 2),
            "guarded member statements preserve written if/compound sites, typed stores and the false-edge continuation");
      definitions(warm, moved);
      pl::Session cold;
      definitions(cold, moved);
      install(cold, program);
      const auto changed = object(warm);
      check(first && changed && changed != first && changed == object(cold) &&
            inspect(warm, moved, 2, 1) && inspect(cold, moved, 2, 1),
            "moving guarded fields changes the target object, field ordinals and definition sites identically cold and resident");

      definitions(warm, locked);
      const auto& front = warm.get<pl::TuFront>(tu);
      const bool immutable = front.has_errors() && front.messages.size() == 1 && !object(warm) &&
          front.messages.front().text == "C assignment requires a modifiable struct member" &&
          front.messages.front().offset == program.find("serial =");
      check(immutable, "qualifying a guarded field diagnoses that assignment and prevents object emission");
      if (immutable) {
        const auto& notes = front.messages.front().notes;
        const auto declared = locked.find("serial;");
        const auto line = std::ranges::count(std::string_view(locked).substr(0, declared), '\n') + 1;
        check(notes.size() == 1 && notes.front().source && notes.front().source->file == header &&
              notes.front().source->first.line == line && notes.front().source->first.column == declared - locked.rfind('\n', declared),
              "the guarded assignment retains the earlier declaration note after a header edit");
      }

      definitions(warm, layout);
      const auto reject = [&](std::string_view statements, std::string_view marker, std::string_view message) {
        const auto text = std::string(include) + std::format("int revise(JournalRef box, int mode) {{ {} return 0; }}\n", statements);
        install(warm, text);
        const auto& rejected = warm.get<pl::TuFront>(tu);
        check(rejected.has_errors() && rejected.messages.size() == 1 && !object(warm) &&
              rejected.messages.front().offset == text.find(marker) && rejected.messages.front().text == message, statements);
      };
      // These forms use existing statement composition. No special grammar for a guarded store.
      for (const auto statements : {"if (box != nullptr) box->memo = ((void *)0);",
                                    "if (mode) box->serial += 7UL;",
                                    "if (mode) { box->serial = 7UL; box->rank = 3; }",
                                    "if (mode) box->serial = 7UL; else box->rank = 3;",
                                    "if (mode) box->serial = 7UL; else box->rank = mode;",
                                    "if (mode) box->serial = 7UL; while (mode) mode = 0;"}) {
        const auto text = std::string(include) + std::format(
            "int revise(JournalRef box, int mode) {{ {} return 0; }}\n", statements);
        install(warm, text);
        check(object(warm).has_value(), statements);
      }
      reject("if (mode) { box->rank = 1; box->memo = 2; }", "2;",
             "C pointer member assignment currently requires a null pointer constant");
      reject("if (missing) box->serial = 7UL;", "missing", "invalid or unsupported C expression");
      reject("if (mode) box->missing = 7UL;", "missing", "no such C struct member in assignment");
      install(warm, program);
      pl::Session repaired;
      definitions(repaired, layout);
      install(repaired, program);
      check(first && object(warm) == first && object(repaired) == first &&
            inspect(warm, layout, 1, 2) && inspect(repaired, layout, 1, 2),
            "repair restores the guarded statements and exact original target object");
    }
  }
}

// #4027. N3096 §§6.3.2.1, 6.5.16.1 and 6.7.6.3. Adapt the binding,
// adjustment and source-point cases from 8b8a3883d and 270d8536c.
void callback_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-callback-store/install.c";
  constexpr auto header = "/c23-callback-store/records.h";
  const std::string layout =
      "typedef int (*StoreCallback)(const unsigned char bytes[], int count, int scale);\n"
      "typedef struct Slot {\n"
      "    int marker;\n"
      "    StoreCallback alloc;\n"
      "    StoreCallback spare;\n"
      "} Slot;\n"
      "typedef Slot *SlotRef; typedef const Slot *ReadSlotRef;\n"
      "int default_alloc(const unsigned char *bytes, const int count, int scale);\n"
      "int replacement_alloc(const unsigned char *bytes, int count, int scale);\n";
  const std::string original =
      "#include \"records.h\"\n"
      "int install_callback(SlotRef const slot) {\n"
      "    if (slot == 0) return 7;\n"
      "    if (!slot->alloc) slot->alloc = default_alloc;\n"
      "    return 11;\n}\n";
  const auto replace = [](std::string text, std::string_view from, std::string_view to) {
    text.replace(text.find(from), from.size(), to);
    return text;
  };
  const auto rebound = "\n" + replace(original, "default_alloc", "replacement_alloc");
  const auto moved = replace(layout, "alloc;\n    StoreCallback spare;", "spare;\n    StoreCallback alloc;");
  const auto inspect = [&](pl::Session& session, const std::string& text, std::string_view name, ast::u32 ordinal) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto target = std::ranges::find(unit.entities, name, &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 1 || target == unit.entities.end()) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (statements.size() != 3 || !tree.is<ast::If>(statements[1].id)) return false;
    const auto selected = tree.get<ast::If>(statements[1].id).then_;
    if (!tree.is<ast::ExprStmt>(selected.id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(selected.id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
    const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (store.op != ast::AssignOp::assign || !tree.is<ast::Member>(store.lhs.id) ||
        !tree.is<ast::ImplicitConversion>(store.rhs.id)) return false;
    const auto member = tree.get<ast::Member>(store.lhs.id);
    const auto decay = tree.get<ast::ImplicitConversion>(store.rhs.id);
    const auto pointer = in.canonical(member.info.type);
    if (!member.arrow || member.field != ordinal || member.info.category != ast::ValueCategory::lvalue ||
        !ast::is_pointer(in, pointer) || store.info.category != ast::ValueCategory::prvalue ||
        in.canonical(store.info.type) != pointer || decay.conversion != ast::ConversionKind::function_to_pointer ||
        in.canonical(decay.info.type) != pointer || !tree.is<ast::DeclRef>(decay.operand.id)) return false;
    const auto binding = tree.get<ast::DeclRef>(decay.operand.id);
    const auto rhs = fn.body_offset + statements[1].at + selected.at + expr.at + discard.operand.at +
                     store.rhs.at + decay.operand.at;
    if (binding.entity != target->id || in.canonical(binding.info.type) != ast::pointee_of(in, pointer) ||
        session.byte_offset(tu, {fn.item, rhs}) != text.find(name)) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    if (std::ranges::count(body.nodes, ir::Op::func_addr, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != 2 ||
        std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 0) return false;
    const auto first = body.succs_of(body.terminator(ir::BlockId{0}));
    if (first.size() != 2 || body.node(body.terminator(first[0].target)).op != ir::Op::ret) return false;
    const auto guard = first[1].target;
    const auto edges = body.succs_of(body.terminator(guard));
    if (edges.size() != 2 || edges[0].target == edges[1].target) return false;
    const auto field_access = [&](ir::BlockId block, ir::Op operation) {
      const auto nodes = body.nodes_of(block);
      const auto address = std::ranges::find(nodes, ir::Op::ptr_member, [&](auto n) { return body.node(n).op; });
      if (address == nodes.end()) return false;
      const auto steps = body.imms_of(*address);
      if (steps.size() != 3 || steps[2] != ir::encode({ir::Step::field, ordinal})) return false;
      const auto slot = body.results_of(*address).front();
      return std::ranges::count_if(nodes, [&](auto n) {
        const auto args = body.operands_of(n);
        if (body.node(n).op != operation || args.size() < 2 || args[1] != slot) return false;
        if (operation == ir::Op::load) return body.value(body.results_of(n).back()).type == ir::Ty::of(pointer);
        return args.size() == 3 && body.value(args[2]).type == ir::Ty::of(pointer) && !body.value(args[2]).param &&
               body.node(ir::NodeId(body.value(args[2]).def)).op == ir::Op::func_addr;
      }) == 1;
    };
    const auto join = body.succs_of(body.terminator(edges[0].target));
    return join.size() == 1 && join.front().target == edges[1].target &&
           field_access(guard, ir::Op::load) && field_access(edges[0].target, ir::Op::store);
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto set = [&](pl::Session& session, const std::string& source, const std::string& records) {
        session.db().set<pp::FileContent>(pp::path_id(header), records);
        session.set_source(tu, file, source, "install.o", {}, config);
      };
      const auto object = [&](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
      const auto verify = [&](const std::string& source, const std::string& records, std::string_view name, ast::u32 field) {
        pl::Session cold;
        set(cold, source, records);
        set(warm, source, records);
        const auto result = object(warm);
        const auto symbol = target->object_format == ast::ObjectFormat::macho ? std::format("_{}", name) : std::string(name);
        check(result && result == object(cold) && inspect(warm, source, name, field) && inspect(cold, source, name, field) &&
              std::ranges::count_if(result->symbols, [&](const auto& s) {
                return !s.defined() && s.name_view() == symbol;
              }) == 1, "cold and resident guarded stores bind the selected function, decay it and emit its address");
        return result;
      };
      const auto first = verify(original, layout, "default_alloc", 1);
      const auto displaced = verify(original, moved, "default_alloc", 2);
      const auto replacement = verify(rebound, moved, "replacement_alloc", 2);
      check(first && displaced && replacement && displaced != first && replacement != displaced,
            "reordering fields and then rebinding the callback independently change the native object");
      const auto reject = [&](const std::string& text, const std::string& records, std::string_view marker,
                              std::string_view message, bool note = false) {
        set(warm, text, records);
        const auto& front = warm.get<pl::TuFront>(tu);
        if (!front.has_errors() || front.messages.size() != 1 || object(warm)) return false;
        const auto& diagnostic = front.messages.front();
        return diagnostic.offset == text.rfind(marker) && diagnostic.text == message &&
               (!note || (diagnostic.notes.size() == 1 && diagnostic.notes.front().source &&
                          diagnostic.notes.front().source->file == header &&
                          diagnostic.notes.front().source->first.line == 4 &&
                          diagnostic.notes.front().source->first.column == 19));
      };
      constexpr auto needs_name = "C callback member assignment currently requires one visible C function name";
      constexpr auto mismatch = "C callback member assignment currently requires an exactly matching function type";
      const auto wrong = replace(layout, "int default_alloc", "long default_alloc");
      check(reject(original, wrong, "default_alloc", mismatch, true),
            "a changed return type diagnoses the designator and cites the declared field");
      const auto late = layout.find("int default_alloc");
      const auto declaration = layout.substr(late, layout.find(';', late) + 1 - late);
      check(reject(original + declaration, replace(layout, declaration, ""), "default_alloc;", needs_name) &&
            reject(replace(original, "if (slot == 0)", "int default_alloc = 3; if (slot == 0)"), layout,
                   "default_alloc;", needs_name) &&
            reject(replace(original, "= default_alloc", "= &default_alloc"), layout, "&default_alloc", needs_name),
            "late declarations, local shadows and explicit address expressions do not bind the original name");
      constexpr auto immutable = "C assignment requires a modifiable struct member";
      check(reject(replace(original, "SlotRef const", "ReadSlotRef"), layout, "alloc =", immutable) &&
            reject(original, replace(layout, "StoreCallback alloc", "StoreCallback const alloc"), "alloc =", immutable),
            "a const receiver or field diagnoses the guarded assignment at the selected member");
      check(reject(original, replace(layout, declaration, "static " + declaration), "default_alloc;",
                   "used internal C function needs a definition in this translation unit"),
            "taking a function address requires its internal definition");
      const auto direct = replace(original, "if (!slot->alloc) ", "");
      set(warm, direct, layout);
      check(object(warm).has_value(), "the same callback conversion works outside an if");
      check(reject(direct, replace(layout, "StoreCallback alloc", "StoreCallback volatile alloc"), "alloc =",
                   "C member assignment currently requires a nonvolatile int, unsigned int, unsigned long, "
                   "short, unsigned short, ordinary enum, char pointer, record pointer, or C function pointer field"),
            "the volatile field is diagnosed at the store independently of a guarded read");
      check(verify(original, layout, "default_alloc", 1) == first, "repair restores the original callback binding and object");
    }
  }
}

constexpr std::string_view unsupported_callback =
    "C callback call currently requires an int, long long or void pointer result and fixed int, "
    "long long, unsigned long, void pointer, record pointer or supported integer structure parameters";

// #4044. N3096 §§6.5.2.2 and 6.5.3.4. Adapt 13146dd62 and 57adcf6cf
// to the current expression diagnostics and direct call sequencing.
void record_size_call_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-record-size-call/dispatch.c";
  constexpr auto header = "/c23-record-size-call/layout.h";
  constexpr std::string_view declaration =
      "typedef struct Payload { unsigned char tag; unsigned long serial; unsigned short count; } Payload;\n";
  constexpr std::string_view shared =
      "typedef Payload Sample;\n"
      "typedef int (*Visit)(const void *, unsigned long, unsigned long);\n"
      "struct Dispatch { int marker; Visit visit; void *context; };\n";
  const std::string layout = std::string(declaration) + std::string(shared);
  auto enlarged = layout;
  enlarged.replace(enlarged.find("unsigned short count"), std::string_view("unsigned short count").size(),
                   "unsigned long history[4]");
  const auto incomplete = "typedef struct Payload Payload;\n" + std::string(shared);
  const auto program = [](std::string_view call, bool shadow = false) {
    return std::format("#include \"layout.h\"\nint deliver(const void *, unsigned long, unsigned long);\n"
                       "int dispatch(const struct Dispatch *table, {}unsigned long items, unsigned long width) "
                       "{{ return {}; }}\n", shadow ? "int Sample, " : "", call);
  };
  const auto direct = program("deliver(table->context, items * width, sizeof(Sample))");
  const auto indirect = program("table->visit(table->context, sizeof(Sample), items * width)");
  const auto shadowed = program("table->visit(table->context, sizeof(Sample), items * width)", true);
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto put_layout = [&](pl::Session& session, std::string_view records) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::string(records));
  };

  const auto inspect = [&](pl::Session& session, const ast::Target& target, const std::string& text,
                           bool named, bool shadow, unsigned expected_size) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("dispatch"), &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto def = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (def == unit.functions.end() || !tree.is<ast::Compound>(def->body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(def->body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto returned = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::Call>(returned.id)) return false;
    const auto call = tree.get<ast::Call>(returned.id);
    const auto args = tree.children(call.args);
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto ulong_type = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto const_pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, ast::Cv::const_));
    const auto provider = std::ranges::find(unit.entities, std::string_view("deliver"), &pl::Entity::name);
    if (args.size() != 3 || call.info.type != int_type || call.info.category != ast::ValueCategory::prvalue ||
        (named ? provider == unit.entities.end() || call.function != provider->id : call.function != ast::EntityId::none))
      return false;

    const auto size_index = named ? 2u : 1u;
    const auto product_index = named ? 1u : 2u;
    if (!tree.is<ast::Literal>(args[size_index].id) || !tree.is<ast::Binary>(args[product_index].id) ||
        !tree.is<ast::ImplicitConversion>(args[0].id)) return false;
    const auto size = tree.get<ast::Literal>(args[size_index].id);
    const auto product = tree.get<ast::Binary>(args[product_index].id);
    const auto qualify = tree.get<ast::ImplicitConversion>(args[0].id);
    if (size.info.type != ulong_type || size.value != ast::int_value(in, target, ulong_type, expected_size) ||
        product.op != ast::BinaryOp::mul || product.info.type != ulong_type ||
        qualify.conversion != ast::ConversionKind::qualification || in.canonical(qualify.info.type) != const_pointer ||
        !tree.is<ast::ImplicitConversion>(qualify.operand.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(qualify.operand.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != pointer ||
        !tree.is<ast::Member>(read.operand.id) || tree.get<ast::Member>(read.operand.id).field != 2) return false;

    const auto parameter_read = [&](ast::NodeId operand, ast::u32 slot) {
      if (!tree.is<ast::ImplicitConversion>(operand)) return false;
      const auto conversion = tree.get<ast::ImplicitConversion>(operand);
      return conversion.conversion == ast::ConversionKind::lvalue_to_rvalue && conversion.info.type == ulong_type &&
          tree.is<ast::LocalRef>(conversion.operand.id) && tree.get<ast::LocalRef>(conversion.operand.id).local == slot;
    };
    if (!parameter_read(product.lhs.id, shadow ? 2 : 1) || !parameter_read(product.rhs.id, shadow ? 3 : 2))
      return false;

    const auto call_at = def->body_offset + stmts.front().at + returned.at;
    const auto at = [&](ast::u32 offset) { return session.byte_offset(tu, {def->item, call_at + offset}); };
    const auto written_call = named ? text.rfind("deliver(") : text.find("table->visit(");
    const auto written_size = text.find("sizeof(Sample)");
    const auto written_product = text.find("items * width");
    if (at(0) != written_call || at(tree.width(returned.id) - 1) != text.rfind(");") ||
        tree.width(args[size_index].id) != 4 || at(args[size_index].at) != written_size ||
        at(args[size_index].at + 3) != text.find(')', written_size) ||
        tree.width(args[product_index].id) != 3 || at(args[product_index].at) != written_product ||
        at(args[product_index].at + product.rhs.at) != text.find("width", written_product)) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto op = named ? ir::Op::call : ir::Op::call_ind;
    if (std::ranges::count(body.nodes, op, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, named ? ir::Op::call_ind : ir::Op::call, &ir::Node::op) != 0 ||
        std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != (named ? 1 : 2)) return false;
    const auto invoked = std::ranges::find(body.nodes, op, &ir::Node::op);
    const auto call_node = ir::NodeId(static_cast<ast::u32>(invoked - body.nodes.begin()));
    const auto inputs = body.operands_of(call_node);
    const auto results = body.results_of(call_node);
    const auto argument_start = named ? 1u : 2u;
    if (inputs.size() != argument_start + args.size() || results.size() != 2 ||
        body.value(inputs.front()).type != ir::Ty::state() || body.value(results.front()).type != ir::Ty::state() ||
        body.value(results.back()).type != ir::Ty::of(int_type)) return false;
    if (named && (body.imms_of(call_node).empty() || body.imms_of(call_node).front() != std::to_underlying(provider->id)))
      return false;
    const auto is_member_load = [&](auto value, std::uint32_t field) {
      auto node = ir::NodeId(body.value(value).def);
      if (body.node(node).op == ir::Op::ptr_cast) node = ir::NodeId(body.value(body.operands_of(node).front()).def);
      const auto operands = body.operands_of(node);
      if (body.node(node).op != ir::Op::load || operands.size() != 2 ||
          (body.node(node).flags & ir::bit(ir::Flag::volatile_)) != 0) return false;
      const auto address = ir::NodeId(body.value(operands[1]).def);
      const auto path = body.imms_of(address);
      return body.node(address).op == ir::Op::ptr_member && path.size() == 3 && path[1] == 1 &&
          path[2] == ir::encode({ir::Step::field, field});
    };
    if (!is_member_load(inputs[argument_start], 2) || (!named && !is_member_load(inputs[1], 1))) return false;
    const auto size_input = inputs[argument_start + size_index];
    const auto product_input = inputs[argument_start + product_index];
    const auto size_node = ir::NodeId(body.value(size_input).def);
    const auto product_node = ir::NodeId(body.value(product_input).def);
    const auto size_imms = body.imms_of(size_node);
    const auto product_operands = body.operands_of(product_node);
    if (body.value(size_input).type != ir::Ty::of(ulong_type) || body.value(product_input).type != ir::Ty::of(ulong_type) ||
        body.node(size_node).op != ir::Op::const_ || size_imms.size() != 1 ||
        static_cast<ast::ConstId>(size_imms.front()) != size.value ||
        body.node(product_node).op != ir::Op::mul || product_operands.size() != 2 ||
        !std::ranges::all_of(product_operands, [&](auto operand) {
          return body.value(operand).type == ir::Ty::of(ulong_type);
        })) return false;
    const auto term = body.terminator(ir::BlockId{0});
    const auto ret = body.operands_of(term);
    return body.node(term).op == ir::Op::ret && ret.size() == 2 && ret.back() == results.back();
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "size-argument.o", {}, config);
      };

      for (bool named : {false, true}) {
        const auto& text = named ? direct : indirect;
        pl::Session warm;
        put_layout(warm, layout);
        install(warm, text);
        const auto original = object(warm);
        check(original && inspect(warm, *target, text, named, false, 24),
              "sizeof and one full-width product feed the written argument positions in a single typed call");

        put_layout(warm, enlarged);
        pl::Session cold;
        put_layout(cold, enlarged);
        install(cold, text);
        const auto edited = object(warm);
        check(original && edited && edited != original && edited == object(cold) &&
              inspect(warm, *target, text, named, false, 48) && inspect(cold, *target, text, named, false, 48),
              "a header layout edit updates the sizeof argument and target object identically cold and resident");

        put_layout(warm, incomplete);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 &&
              front.messages.front().offset == text.rfind("Sample") &&
              front.messages.front().text == "C sizeof requires a complete object type" && !object(warm),
              "an incomplete record argument diagnoses its typedef token and emits no target object");

        put_layout(warm, layout);
        check(original && object(warm) == original && inspect(warm, *target, text, named, false, 24),
              "repair restores the written argument positions, record size and target object");
      }

      pl::Session shadow;
      put_layout(shadow, enlarged);
      install(shadow, shadowed);
      check(object(shadow) && inspect(shadow, *target, shadowed, false, true, 4),
            "an int parameter hides the record typedef in sizeof without changing the other argument slots");

      for (auto expression : {"table->visit(table->context, 7U, width)",
                              "deliver(table->context, items * width, 7ULL)"}) {
        install(shadow, program(expression));
        check(object(shadow).has_value(), expression);
      }
      // The update and the size refer to independent objects. Keep the
      // argument groups separate without selecting their evaluation order.
      const auto updated = [&](bool named) {
        install(shadow, program(named ? "deliver(table->context, items++, sizeof(Sample))"
                                      : "table->visit(table->context, items++, sizeof(Sample))"));
        const auto& unit = shadow.get<pl::TuUnit>(tu);
        if (unit.front_failed || unit.functions.size() != 1 || !object(shadow)) return false;
        const auto& generated = shadow.get<pl::FunctionIr>({tu, unit.functions.front().entity});
        if (!generated.body || !ir::verify(*generated.body)) return false;
        const auto& nodes = generated.body->nodes;
        const auto find = [&](ir::Op op) { return std::ranges::find(nodes, op, &ir::Node::op); };
        const auto begin = find(ir::Op::useq__begin);
        const auto end = find(ir::Op::useq__end);
        const auto call = find(named ? ir::Op::call : ir::Op::call_ind);
        return begin < end && end < call && call != nodes.end() &&
               std::ranges::count(begin, end, ir::Op::add, &ir::Node::op) == 1;
      };
      check(updated(true), "a direct call preserves one update beside the folded record size");
      check(updated(false), "an indirect call preserves one update beside the folded record size");

      const auto reject = [&](std::string_view expression, std::string_view marker, std::string_view diagnostic) {
        const auto text = program(expression);
        install(shadow, text);
        const auto& front = shadow.get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 && !object(shadow) &&
              front.messages.front().offset == text.rfind(marker) && front.messages.front().text == diagnostic,
              expression);
      };
      for (auto bound : {"items", "items++"}) {
        reject(std::format("table->visit(table->context, sizeof(Sample[{}]), width)", bound), "items",
               "invalid or unsupported C function call");
        reject(std::format("deliver(table->context, width, sizeof(Sample[{}]))", bound), "items",
               "invalid or unsupported C function call");
      }
      reject("table->visit(table->context, sizeof(Sample), items * width, 3UL)", "3UL",
             "incorrect number of C function arguments");
    }
  }
}

// #4045. N3096 §§6.3.1.3, 6.5.2.2 and 6.5.16.1. Adapt 58b54d1da
// and a6d5645bd to the shared wide argument conversions from #4044.
void callback_pointer_results() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-callback-result/dispatch.c";
  constexpr auto header = "/c23-callback-result/layout.h";
  constexpr std::string_view payload = "typedef struct Payload { int marker; unsigned long data; } Payload;\n";
  constexpr std::string_view callback = "typedef void *(*Allocate)(void *, unsigned long, unsigned long);\n";
  const std::string layout = std::string(payload) + std::string(callback) +
      "struct Dispatch { int marker; Allocate const allocate; void *context; };\n";
  const std::string revised =
      "typedef struct Payload { int marker; unsigned long data[3]; } Payload;\n" + std::string(callback) +
      "struct Dispatch { int marker; void *context; Allocate const allocate; };\n";
  const auto program = [](std::string_view expression) {
    return std::format("#include \"layout.h\"\nvoid *deliver(void *, unsigned long, unsigned long);\n"
                       "void *dispatch(const struct Dispatch *table, int count, unsigned long width) "
                       "{{ return {}; }}\n", expression);
  };
  const auto indirect = program("table->allocate(table->context, count, width * sizeof(Payload))");
  const auto direct = program("deliver(table->context, count, width * sizeof(Payload))");
  const auto put_layout = [&](pl::Session& session, const std::string& records) {
    session.db().set<pp::FileContent>(pp::path_id(header), records);
  };
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };

  const auto inspect = [&](pl::Session& session, const ast::Target& target, std::string_view text,
                           std::string_view records, bool named, bool edited) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("dispatch"), &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto def = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (def == unit.functions.end() || !tree.is<ast::Compound>(def->body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(def->body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto returned = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::Call>(returned.id)) return false;
    const auto call = tree.get<ast::Call>(returned.id);
    const auto args = tree.children(call.args);
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto ulong = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto provider = std::ranges::find(unit.entities, std::string_view("deliver"), &pl::Entity::name);
    if (args.size() != 3 || in.canonical(call.info.type) != pointer ||
        call.info.category != ast::ValueCategory::prvalue ||
        (named ? provider == unit.entities.end() || call.function != provider->id :
                 call.function != ast::EntityId::none)) return false;

    const auto check_read = [&](ast::NodeId node, ast::QualType type, ast::u32 slot) {
      if (!tree.is<ast::ImplicitConversion>(node)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(node);
      return read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
             in.canonical(read.info.type) == type && tree.is<ast::LocalRef>(read.operand.id) &&
             tree.get<ast::LocalRef>(read.operand.id).local == slot;
    };
    if (!tree.is<ast::ImplicitConversion>(args[1].id) || !tree.is<ast::Binary>(args[2].id)) return false;
    const auto convert = tree.get<ast::ImplicitConversion>(args[1].id);
    const auto product = tree.get<ast::Binary>(args[2].id);
    if (convert.conversion != ast::ConversionKind::integral || in.canonical(convert.info.type) != ulong ||
        !check_read(convert.operand.id, int_type, 1) || product.op != ast::BinaryOp::mul ||
        in.canonical(product.info.type) != ulong || !check_read(product.lhs.id, ulong, 2) ||
        !tree.is<ast::Literal>(product.rhs.id)) return false;
    const auto size = tree.get<ast::Literal>(product.rhs.id);
    if (size.info.type != ulong || size.value != ast::int_value(in, target, ulong, edited ? 32 : 16)) return false;

    const auto call_at = def->body_offset + stmts.front().at + returned.at;
    const auto at = [&](ast::u32 offset) { return session.byte_offset(tu, {def->item, call_at + offset}); };
    if (at(0) != text.rfind(named ? "deliver(" : "table->allocate(") ||
        at(tree.width(returned.id) - 1) != text.rfind(");") ||
        at(args[1].at) != text.rfind("count") || tree.width(args[1].id) != 1 ||
        at(args[2].at + product.rhs.at) != text.find("sizeof(Payload)") ||
        tree.width(product.rhs.id) != 4) return false;
    const auto context_field = edited ? 1u : 2u;
    const auto callback_field = edited ? 2u : 1u;
    const auto check_member = [&](ast::Child occurrence, std::string_view name, ast::u32 field) {
      if (!tree.is<ast::ImplicitConversion>(occurrence.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(occurrence.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue ||
          !tree.is<ast::Member>(read.operand.id)) return false;
      const auto member = tree.get<ast::Member>(read.operand.id);
      const auto written = text.find(std::format("table->{}", name));
      const auto use = written + std::string_view("table->").size();
      const auto dest = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      return member.arrow && member.field == field && member.member != ast::EntityId::none &&
          tree.width(occurrence.id) == 3 && at(occurrence.at) == written && at(occurrence.at + 2) == use &&
          dest && dest->path == header && dest->offset == records.find(std::format("{};", name));
    };
    if (!check_member(args[0], "context", context_field) ||
        (!named && !check_member(call.callee, "allocate", callback_field))) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto op = named ? ir::Op::call : ir::Op::call_ind;
    if (std::ranges::count(body.nodes, op, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, named ? ir::Op::call_ind : ir::Op::call, &ir::Node::op) != 0 ||
        std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != (named ? 1 : 2)) return false;
    const auto invoked = std::ranges::find(body.nodes, op, &ir::Node::op);
    const auto node = ir::NodeId(static_cast<ast::u32>(invoked - body.nodes.begin()));
    const auto inputs = body.operands_of(node);
    const auto results = body.results_of(node);
    const auto start = named ? 1u : 2u;
    if (inputs.size() != start + 3 || results.size() != 2 ||
        body.value(results.back()).type != ir::Ty::of(pointer) ||
        body.value(inputs[start]).type != ir::Ty::of(pointer) ||
        body.value(inputs[start + 1]).type != ir::Ty::of(ulong) ||
        body.value(inputs[start + 2]).type != ir::Ty::of(ulong)) return false;
    const auto conversion = ir::NodeId(body.value(inputs[start + 1]).def);
    const auto operands = body.operands_of(conversion);
    const auto multiply = ir::NodeId(body.value(inputs[start + 2]).def);
    if (body.node(conversion).op != ir::Op::iconv || operands.size() != 1 ||
        body.value(operands.front()).type != ir::Ty::of(int_type) || body.node(multiply).op != ir::Op::mul)
      return false;
    const auto term = body.terminator(ir::BlockId{0});
    const auto ret = body.operands_of(term);
    return body.node(term).op == ir::Op::ret && ret.size() == 2 && ret.back() == results.back();
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "allocate.o", {}, config);
      };
      for (bool named : {false, true}) {
        const auto& text = named ? direct : indirect;
        const auto callee = named ? "deliver" : "table->allocate";
        pl::Session warm;
        put_layout(warm, layout);
        install(warm, text);
        const auto original = object(warm);
        check(original && inspect(warm, *target, text, layout, named, false),
              "a single pointer-valued call returns its own result with typed context, signed conversion and wide product");

        pl::Session cold;
        put_layout(warm, revised);
        put_layout(cold, revised);
        install(cold, text);
        const auto edited = object(warm);
        check(original && edited && edited != original && edited == object(cold) &&
              inspect(warm, *target, text, revised, named, true) && inspect(cold, *target, text, revised, named, true),
              "a header edit updates the member identities, record size, and native code cold and resident");

        const auto rejects = [&](const std::string& records, const std::string& body,
                                 std::string_view marker, std::string_view message) {
          const auto fails = [&](pl::Session& session) {
            put_layout(session, records);
            install(session, body);
            const auto& front = session.get<pl::TuFront>(tu);
            return front.has_errors() && front.messages.size() == 1 && !object(session) &&
                   front.messages.front().offset == body.rfind(marker) && front.messages.front().text == message;
          };
          pl::Session fresh;
          check(fails(warm) && fails(fresh), body);
        };
        put_layout(warm, layout);
        for (auto arguments : {"1, sizeof(Payload)", "-1, width", "1U, 1ULL"}) {
          const auto body = program(std::format("{}(table->context, {})", callee, arguments));
          install(warm, body);
          check(object(warm).has_value(), body);
        }
        install(warm, program(std::format("{}(table->context, count, width++)", callee)));
        const auto updated = [&] {
          const auto& unit = warm.get<pl::TuUnit>(tu);
          if (unit.front_failed || unit.functions.size() != 1) return false;
          const auto& fn = unit.functions.front();
          const auto& tree = warm.interners().ast;
          if (!tree.is<ast::Compound>(fn.body.tree)) return false;
          const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
          if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
          const auto value = tree.get<ast::Return>(stmts.front().id).value;
          if (!tree.is<ast::UnsequencedCall>(value.id)) return false;
          const auto args = tree.children(tree.get<ast::UnsequencedCall>(value.id).args);
          if (args.size() != 3 || !tree.is<ast::Unary>(args.back().id) ||
              tree.get<ast::Unary>(args.back().id).op != ast::UnaryOp::post_inc) return false;
          const auto& generated = warm.get<pl::FunctionIr>({tu, fn.entity});
          if (!generated.body || !ir::verify(*generated.body)) return false;
          const auto& nodes = generated.body->nodes;
          return std::ranges::count(nodes, ir::Op::add, &ir::Node::op) == 1 &&
                 std::ranges::count(nodes, named ? ir::Op::call : ir::Op::call_ind, &ir::Node::op) == 1;
        };
        check(object(warm) && updated(), "a pointer-returning call keeps one unsequenced postfix update");
        rejects(layout, program(std::format("{}(table->context, count, width, width)", callee)), "width",
                "incorrect number of C function arguments");
        auto const_context = layout;
        const_context.insert(const_context.find("void *context"), "const ");
        rejects(const_context, text, "context", "C context argument discards pointed-to qualifiers");
        if (!named) {
          put_layout(warm, layout);
          install(warm, program("nullptr"));
          check(object(warm).has_value(), "the ordinary null pointer return remains available");
          auto wrong_result = layout;
          wrong_result.replace(wrong_result.find("void *(*Allocate)"), 6, "int ");
          rejects(wrong_result, indirect, "table->allocate",
                  "C pointer assignment requires a compatible pointer or null pointer constant");
          auto qualified_result = layout;
          qualified_result.insert(qualified_result.find("void *(*Allocate)"), "const ");
          rejects(qualified_result, indirect, "allocate", unsupported_callback);
          auto wrong_formal = layout;
          wrong_formal.insert(wrong_formal.find("long);") + 4, " long");
          rejects(wrong_formal, indirect, "allocate", unsupported_callback);
          auto volatile_callback = layout;
          volatile_callback.replace(volatile_callback.find("const allocate"), 5, "volatile");
          rejects(volatile_callback, indirect, "allocate", "C callback access requires a nonvolatile function pointer member");
        }

        put_layout(warm, layout);
        install(warm, text);
        check(original && object(warm) == original && inspect(warm, *target, text, layout, named, false),
              "repair restores the original pointer result, argument computations and target object");
      }
    }
  }
}

// #4047. N3096 §§6.3.2.3, 6.5.4 and 6.5.16.1. Adapt 40367c13d
// to the shared C scalar assignment and wide argument conversions.
void first_record_pointer_call_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-record-call-store/store.c";
  constexpr auto header = "/c23-record-call-store/layout.h";
  const std::string layout =
      "typedef struct Entry { unsigned char tag; unsigned long serial; unsigned short count; } Entry;\n"
      "typedef Entry Record;\n"
      "typedef struct Other { unsigned char tag; unsigned long serial; unsigned short count; } Other;\n"
      "typedef void *(*Acquire)(void *, unsigned long, unsigned long);\n"
      "struct Provider { int marker; Acquire allocate; void *context; unsigned long stamp; };\n";
  auto edited = layout;
  edited.replace(edited.find("unsigned short count"), std::string_view("unsigned short count").size(),
                 "unsigned long history[4]");
  edited.replace(edited.find("Acquire allocate; void *context;"), std::string_view("Acquire allocate; void *context;").size(),
                 "void *context; Acquire allocate;");
  constexpr std::string_view callback = "provider->allocate(provider->context, 1, sizeof(Record))";
  constexpr std::string_view direct = "acquire(provider->context, 1, sizeof(Record))";
  const auto program = [](std::string_view local, std::string_view statements,
                          std::string_view parameters = "struct Provider *provider, int change",
                          std::string_view result = "41") {
    return std::format("#include \"layout.h\"\nvoid *acquire(void *, unsigned long, unsigned long);\n"
                       "int store({}) {{ {} {} return {}; }}\n", parameters, local, statements, result);
  };
  struct Recipe {
    std::string text;
    std::string_view cast;
    ast::u32 cast_tokens;
    bool named;
    bool guarded;
  };
  const std::array cases{
      Recipe{program("Record *pending;", std::format("pending = {};", callback)),
             "", 0, false, false},
      Recipe{program("Record *pending;", std::format("if (change) {{ provider->stamp = 71UL; }} pending = (Record *){};",
                                                     callback)),
             "(Record *)", 4, false, true},
      Recipe{program("Record *pending;", std::format("pending = (struct Entry *){};", direct)),
             "(struct Entry *)", 5, true, false},
      Recipe{program("Record *pending;", std::format("pending = {};", direct)),
             "", 0, true, false},
  };
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto put_layout = [&](pl::Session& session, std::string_view records) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::string(records));
  };

  const auto inspect = [&](pl::Session& session, const ast::Target& target, const Recipe& sample,
                           std::string_view records, bool rearranged) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto fn = std::ranges::find(unit.entities, std::string_view("store"), &pl::Entity::name);
    if (fn == unit.entities.end()) return false;
    const auto def = std::ranges::find(unit.functions, fn->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (def == unit.functions.end() || !tree.is<ast::Compound>(def->body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(def->body.tree).stmts);
    if (stmts.size() != (sample.guarded ? 4u : 3u) || !tree.is<ast::DeclStmt>(stmts.front().id) ||
        !tree.is<ast::ExprStmt>(stmts[stmts.size() - 2].id) || !tree.is<ast::Return>(stmts.back().id) ||
        (sample.guarded && !tree.is<ast::If>(stmts[1].id))) return false;
    const auto declarations = tree.children(tree.get<ast::DeclStmt>(stmts.front().id).decls);
    const auto locals = in.seqs.elements(def->body.locals);
    if (declarations.size() != 1 || locals.size() != 3 || locals[2].decl != declarations.front().id ||
        !tree.is<ast::LocalVar>(locals[2].decl) || in.names.spelling(locals[2].name) != "pending" ||
        !(locals[2].flags & ast::local_flag::indeterminate)) return false;
    const auto binding = tree.get<ast::LocalVar>(locals[2].decl);
    const auto pointer = in.canonical(locals[2].type);
    if (binding.local != 2 || binding.init.id != ast::NodeId::none || !ast::is_pointer(in, pointer) ||
        ast::cv_of(pointer) != ast::Cv::none) return false;
    const auto pointee = in.canonical(ast::pointee_of(in, pointer));
    if (!in.types.is<ast::TClass>(pointee) || ast::cv_of(pointee) != ast::Cv::none) return false;
    const auto& front = session.get<pl::TuFront>(tu);
    const auto nominal = in.types.get<ast::TClass>(pointee).entity;
    const auto tag = std::ranges::find_if(front.declared, [&](const auto& declared) {
      return declared.first == nominal && session.byte_offset(tu, declared.second) == records.find("Entry {");
    });
    if (tag == front.declared.end()) return false;

    const auto ast_at = [&](ast::u32 offset) { return session.byte_offset(tu, {def->item, def->body_offset + offset}); };
    const auto declaration_at = stmts.front().at + declarations.front().at;
    const auto declared = sample.text.find("Record *pending;");
    if (ast_at(declaration_at) != declared ||
        ast_at(declaration_at + tree.width(locals[2].decl) - 1) != sample.text.find(';', declared)) return false;
    const auto statement = stmts[stmts.size() - 2];
    const auto expression = tree.get<ast::ExprStmt>(statement.id).expr;
    if (!tree.is<ast::ImplicitConversion>(expression.id)) return false;
    const auto discarded = tree.get<ast::ImplicitConversion>(expression.id);
    if (discarded.conversion != ast::ConversionKind::to_void || discarded.info.type != ast::builtin(in, ast::Builtin::void_) ||
        discarded.info.category != ast::ValueCategory::prvalue || !tree.is<ast::ScalarAssign>(discarded.operand.id)) return false;
    const auto assign = tree.get<ast::ScalarAssign>(discarded.operand.id);
    if (assign.op != ast::AssignOp::assign || assign.info.category != ast::ValueCategory::prvalue ||
        in.canonical(assign.info.type) != pointer || in.canonical(assign.computation) != pointer ||
        !tree.is<ast::LocalRef>(assign.lhs.id) || !tree.is<ast::ImplicitConversion>(assign.rhs.id)) return false;
    const auto destination = tree.get<ast::LocalRef>(assign.lhs.id);
    const auto convert = tree.get<ast::ImplicitConversion>(assign.rhs.id);
    if (destination.local != binding.local || destination.info.category != ast::ValueCategory::lvalue ||
        in.canonical(destination.info.type) != pointer || in.canonical(convert.info.type) != pointer ||
        convert.conversion != ast::ConversionKind::pointer || convert.info.category != ast::ValueCategory::prvalue ||
        convert.operand.at != sample.cast_tokens || !tree.is<ast::Call>(convert.operand.id)) return false;
    const auto call = tree.get<ast::Call>(convert.operand.id);
    const auto void_pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto ulong = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto acquire = std::ranges::find(unit.entities, std::string_view("acquire"), &pl::Entity::name);
    const auto args = tree.children(call.args);
    if (in.canonical(call.info.type) != void_pointer || args.size() != 3 ||
        (sample.named ? acquire == unit.entities.end() || call.function != acquire->id : call.function != ast::EntityId::none) ||
        !tree.is<ast::Literal>(args[2].id) || !tree.is<ast::ImplicitConversion>(args[1].id)) return false;
    const auto size = tree.get<ast::Literal>(args[2].id);
    const auto count = tree.get<ast::ImplicitConversion>(args[1].id);
    if (size.info.type != ulong || size.value != ast::int_value(in, target, ulong, rearranged ? 48 : 24) ||
        count.conversion != ast::ConversionKind::integral || count.info.type != ulong ||
        !tree.is<ast::Literal>(count.operand.id) || tree.get<ast::Literal>(count.operand.id).info.type != int_type)
      return false;

    const auto assignment_at = statement.at + expression.at + discarded.operand.at;
    const auto call_at = assignment_at + assign.rhs.at + convert.operand.at;
    const auto written_call = sample.text.rfind(sample.named ? "acquire(" : "provider->allocate(");
    const auto written_size = sample.text.find("sizeof(Record)");
    if (ast_at(assignment_at + assign.lhs.at) != sample.text.find("pending =") ||
        ast_at(assignment_at + assign.rhs.at) != (sample.cast.empty() ? written_call : sample.text.find(sample.cast)) ||
        ast_at(call_at) != written_call || ast_at(call_at + tree.width(convert.operand.id) - 1) != sample.text.rfind(");") ||
        ast_at(statement.at + tree.width(statement.id) - 1) != sample.text.rfind(");") + 1 ||
        ast_at(call_at + args[2].at) != written_size || tree.width(args[2].id) != 4 ||
        ast_at(call_at + args[2].at + 3) != sample.text.find(')', written_size)) return false;
    const auto context_field = rearranged ? 1u : 2u;
    const auto callback_field = rearranged ? 2u : 1u;
    const auto check_member = [&](ast::Child occurrence, std::string_view name, ast::u32 field) {
      if (!tree.is<ast::ImplicitConversion>(occurrence.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(occurrence.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Member>(read.operand.id))
        return false;
      const auto member = tree.get<ast::Member>(read.operand.id);
      const auto use = sample.text.find(std::format("provider->{}", name)) + std::string_view("provider->").size();
      const auto resolved = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      return member.arrow && member.field == field && member.member != ast::EntityId::none &&
          ast_at(call_at + occurrence.at + 2) == use && resolved && resolved->path == header &&
          resolved->offset == records.find(std::format("{};", name));
    };
    if (!check_member(args[0], "context", context_field) ||
        (!sample.named && !check_member(call.callee, "allocate", callback_field))) return false;

    const auto& generated = session.get<pl::FunctionIr>({tu, fn->id});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    const auto op = sample.named ? ir::Op::call : ir::Op::call_ind;
    if (std::ranges::count(body.nodes, op, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, sample.named ? ir::Op::call_ind : ir::Op::call, &ir::Node::op) != 0)
      return false;
    const auto call_position = std::ranges::find(body.nodes, op, &ir::Node::op);
    // The C ScalarAssign keeps the operands unsequenced. Taking the local's
    // address is inert, so only the RHS accesses memory before the store.
    for (auto marker : {ir::Op::useq__begin, ir::Op::useq__next, ir::Op::useq__end})
      if (std::ranges::contains(body.nodes, marker, &ir::Node::op)) return false;
    const auto call_node = ir::NodeId(static_cast<ast::u32>(call_position - body.nodes.begin()));
    const auto call_values = body.results_of(call_node);
    if (call_values.size() != 2 || body.value(call_values.back()).type != ir::Ty::of(void_pointer)) return false;
    std::optional<ir::ValueId> slot;
    for (std::uint32_t i = 0; i < body.nodes.size(); ++i) {
      const auto node = ir::NodeId(i);
      if (body.node(node).op != ir::Op::alloc) continue;
      const auto imms = body.imms_of(node);
      if (imms.empty() || imms.front() != std::to_underlying(pointer)) continue;
      if (slot || imms.size() < 3 || imms[1] != std::to_underlying(ir::Storage::automatic) ||
          (imms[2] & 0xffu) != std::to_underlying(ir::Init::indeterminate) || body.results_of(node).size() != 2) return false;
      slot = body.results_of(node).back();
    }
    if (!slot) return false;
    unsigned store_count = 0;
    for (std::uint32_t i = 0; i < body.nodes.size(); ++i) {
      const auto node = ir::NodeId(i);
      const auto operands = body.operands_of(node);
      if (std::ranges::find(operands, *slot) == operands.end()) continue;
      switch (body.node(node).op) {
        case ir::Op::obj__begin:
        case ir::Op::obj__end:
        case ir::Op::dealloc:
          break;
        case ir::Op::store: {
          if (operands.size() != 3 || body.nodes.begin() + i <= call_position || operands[1] != *slot ||
              body.value(operands[2]).type != ir::Ty::of(pointer)) return false;
          const auto cast = ir::NodeId(body.value(operands[2]).def);
          const auto input = body.operands_of(cast);
          if (body.node(cast).op != ir::Op::ptr_cast || input.size() != 1 || input.front() != call_values.back())
            return false;
          ++store_count;
          break;
        }
        default:
          return false;
      }
    }
    return store_count == 1;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "first-store.o", {}, config);
      };
      pl::Session warm;
      for (const auto& sample : cases) {
        put_layout(warm, layout);
        install(warm, sample.text);
        const auto initial = object(warm);
        check(initial && inspect(warm, *target, sample, layout, false),
              "the discarded first assignment stores one converted call result into the previously indeterminate slot");
        put_layout(warm, edited);
        pl::Session cold;
        put_layout(cold, edited);
        install(cold, sample.text);
        const auto moved = object(warm);
        check(initial && moved && moved != initial && moved == object(cold) &&
              inspect(warm, *target, sample, edited, true) && inspect(cold, *target, sample, edited, true),
              "header edits update receiver fields, sizeof and the actual slot store identically cold and resident");
        put_layout(warm, layout);
        check(initial && object(warm) == initial && inspect(warm, *target, sample, layout, false),
              "repair restores the written offsets and original object");
      }

      // N3096 §§6.5.2.2–3. A dot selects the same callback on a
      // structure object as an arrow selects through its address.
      install(warm, program("struct Provider copy = provider[0]; Record *pending;",
                            "pending = copy.allocate(provider->context, 1, sizeof(Record));"));
      check(object(warm).has_value(), "the first store accepts a callback selected through a structure object");

      const auto reject = [&](const std::string& text, std::string_view at, std::string_view diagnostic) {
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 && !object(warm) &&
              front.messages.front().offset == text.rfind(at) && front.messages.front().text == diagnostic, text);
      };
      const auto reject_at = [&](const std::string& text, std::string_view site) {
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        const auto first = text.rfind(site);
        check(front.has_errors() && !front.messages.empty() && !object(warm) && first != std::string::npos &&
              front.messages.front().offset >= first && front.messages.front().offset < first + site.size(), text);
      };
      constexpr auto modifiable = "C record pointer first assignment requires a nonvolatile modifiable pointer to a struct";
      constexpr auto first = "C record pointer first assignment requires an uninitialized automatic local";
      constexpr auto same = "C record pointer assignment cast requires the same pointer type as the local";
      const auto set = std::format("pending = {};", callback);
      for (const auto* decl : {"Record *const pending;", "Record *volatile pending;", "volatile Record *pending;"})
        reject(program(decl, set), "pending =", modifiable);
      reject(program("Record *pending;", set + " " + set), "pending =", first);
      reject(program("Record *pending;", std::format("pending += {};", callback)),
             "+=", "C record pointer first assignment requires '='");
      reject(program("Record *pending;", std::format("pending = (Other *){};", callback)), "Other *", same);
      reject(program("Record *pending;", std::format("pending = (const Record *){};", callback)), "const Record", same);
      reject(program("Record *pending;", std::format("pending = (Entry *){};", callback),
                     "struct Provider *provider, int Entry"),
             "Entry *", "C record pointer assignment cast requires a visible struct pointer type");
      constexpr auto needs_call = "C record pointer first assignment requires a compatible pointer call";
      reject(program("Record *pending;", "pending = nullptr;"), "nullptr", needs_call);
      for (auto callee : {"acquire", "provider->allocate"}) {
        const auto call = std::format("{}(provider->context, change++, sizeof(Record))", callee);
        reject(program("Record *pending;", "pending = " + call + ";"), call, needs_call);
      }
      reject_at(program("Record *pending;", "pending = missing->allocate(provider->context, 1, sizeof(Record));"),
                "missing->allocate");
      reject_at(program("Record *pending;", set, "struct Provider *provider, int change", "pending->serial"),
                "pending->serial");
      reject_at(program("", set, "struct Provider *provider, Record *pending"), "pending =");
      reject_at(program("Record *pending = nullptr;", set), "pending =");
      reject_at(program("Record *pending;", "for (" + set + " 0; ) {}"), set);
      const auto comma = std::format("pending = {}, change = 1;", callback);
      reject_at(program("Record *pending;", comma), comma);

      auto wrong_result = layout;
      wrong_result.insert(wrong_result.find("void *(*Acquire)"), "const ");
      put_layout(warm, wrong_result);
      reject_at(cases.front().text, "provider->allocate(");
      put_layout(warm, layout);
      const auto& repaired = cases.front();
      install(warm, repaired.text);
      check(object(warm) && inspect(warm, *target, repaired, layout, false),
            "repair reinstates the exact declaration and first store after rejected sources and headers");
    }
  }
}

// #4688. N3096 §§6.3.2.1, 6.5.2.2 and 6.5.16.1. Taking the two
// element addresses does not read either uninitialized array.
void record_array_dispatch() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/record-dispatch/use.c";
  constexpr auto header = "/record-dispatch/pick.h";
  const std::string types = "struct Item { int key; }; struct Other { int key; };\n";
  const auto signature = types + "struct Item *pick(unsigned int, struct Item *, struct Item *);\n";
  const auto readonly = types + "const struct Item *pick(unsigned int, const struct Item *, const struct Item *);\n";
  const std::string include = "#include \"pick.h\"\n";
  const std::string locals = "int count = 2; struct Item left[2]; struct Item right[3]; ";
  const auto start = include + "int probe(void) { " + locals + "struct Item *chosen; ";
  const std::string call = "chosen = pick(count, left, right);";
  const std::string finish = " if (!chosen) return -1; return 7; }";
  const auto original = start + "{ " + call + " }" + finish;
  const auto discard = include + "void issue(void) { " + locals + "struct Item *chosen; { " + call + " } }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& text, bool guarded) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto pick = std::ranges::find(unit.entities, std::string_view("pick"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 1 || pick == unit.entities.end()) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 4 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto pointer = in.canonical(slots[3].type);
    if (!ast::is_pointer(in, pointer) || !(slots[3].flags & ast::local_flag::indeterminate)) return false;
    const auto item = ast::pointee_of(in, pointer);
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() < 5 || !tree.is<ast::Compound>(stmts[4].id)) return false;
    const auto block = tree.children(tree.get<ast::Compound>(stmts[4].id).stmts);
    if (block.size() != 1 || !tree.is<ast::ExprStmt>(block.front().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(block.front().id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discarded = tree.get<ast::ImplicitConversion>(expr.id);
    if (discarded.conversion != ast::ConversionKind::to_void ||
        !tree.is<ast::ScalarAssign>(discarded.operand.id)) return false;
    const auto store = tree.get<ast::ScalarAssign>(discarded.operand.id);
    if (store.op != ast::AssignOp::assign || store.info.type != pointer || !tree.is<ast::LocalRef>(store.lhs.id) ||
        tree.get<ast::LocalRef>(store.lhs.id).local != 3 || !tree.is<ast::Call>(store.rhs.id)) return false;
    const auto invoke = tree.get<ast::Call>(store.rhs.id);
    const auto args = tree.children(invoke.args);
    if (invoke.function != pick->id || invoke.info.type != pointer || args.size() != 3 ||
        !tree.is<ast::ImplicitConversion>(args[0].id)) return false;
    const auto base = fn.body_offset + stmts[4].at + block.front().at + expr.at + discarded.operand.at + store.rhs.at;
    const auto at = [&](ast::u32 offset) { return s.byte_offset(tu, {fn.item, base + offset}); };
    const auto count = tree.get<ast::ImplicitConversion>(args[0].id);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    if (at(0) != text.find("pick(") || at(args[0].at) != text.rfind("count,") ||
        count.conversion != ast::ConversionKind::integral || count.info.type != word ||
        !tree.is<ast::ImplicitConversion>(count.operand.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(count.operand.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(read.operand.id) ||
        tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;
    for (unsigned i : {1u, 2u}) {
      if (!(slots[i].flags & ast::local_flag::indeterminate) || !in.types.is<ast::TArray>(slots[i].type) ||
          in.types.get<ast::TArray>(slots[i].type).elem != item || !tree.is<ast::ImplicitConversion>(args[i].id))
        return false;
      const auto decay = tree.get<ast::ImplicitConversion>(args[i].id);
      if (decay.conversion != ast::ConversionKind::array_to_pointer || decay.info.type != pointer ||
          !tree.is<ast::LocalRef>(decay.operand.id) || tree.get<ast::LocalRef>(decay.operand.id).local != i ||
          at(args[i].at) != text.rfind(i == 1 ? "left," : "right)")) return false;
    }
    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto occurrences = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (occurrences(ir::Op::call) != 1 || occurrences(ir::Op::load) != (guarded ? 2 : 1) ||
        occurrences(ir::Op::copy) || occurrences(ir::Op::ptr_member) != 2) return false;
    const auto node = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
    const auto operands = graph.operands_of(node);
    const auto results = graph.results_of(node);
    if (operands.size() != 4 || results.size() != 2 || graph.value(results.back()).type != ir::Ty::of(pointer) ||
        graph.value(operands[1]).type != ir::Ty::of(word) ||
        graph.node(ir::NodeId(graph.value(operands[1]).def)).op != ir::Op::iconv) return false;
    for (unsigned i : {1u, 2u}) {
      const auto address = ir::NodeId(graph.value(operands[i + 1]).def);
      const auto path = graph.imms_of(address);
      if (graph.node(address).op != ir::Op::ptr_member || path.size() != 3 ||
          path[2] != ir::encode({ir::Step::elem, 0})) return false;
      const auto alloc = ir::NodeId(graph.value(graph.operands_of(address).front()).def);
      if (graph.node(alloc).op != ir::Op::alloc || graph.imms_of(alloc).front() != std::to_underlying(slots[i].type))
        return false;
    }
    return std::ranges::count_if(graph.nodes_of(ir::BlockId{0}), [&](ir::NodeId n) {
      return graph.node(n).op == ir::Op::store && graph.operands_of(n).back() == results.back();
    }) == 1;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = mode;
      const auto install = [&](pl::Session& s, const std::string& text, const std::string& declaration) {
        s.db().set<pp::FileContent>(pp::path_id(header), declaration);
        s.set_source(tu, file, text, "use.o", {}, config);
      };
      pl::Session warm;
      install(warm, discard, signature);
      check(object(warm) && inspect(warm, discard, false), "a void body stores one matching pointer call result");
      install(warm, original, signature);
      const auto before = object(warm);
      check(before && inspect(warm, original, true),
            "a plain nested block assigns the slot before the returning guard");
      const auto frozen = include + "void issue(void) { int count = 2; const struct Item left[2] = {}; "
          "const struct Item right[3] = {}; const struct Item *chosen; " + call + " }";
      install(warm, frozen, readonly);
      check(object(warm).has_value(), "const elements decay to pointers to the same qualified record");
      const auto qualified = include + "void issue(void) { " + locals + "const struct Item *chosen; " + call + " }";
      install(warm, qualified, readonly);
      check(object(warm).has_value(), "the two pointer arguments can add pointee qualification");
      const auto reject = [&](const std::string& text, const std::string& declaration, std::string_view token) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          install(*s, text, declaration);
          const auto& front = s->get<pl::TuFront>(tu);
          check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                front.messages.front().offset == text.rfind(token), text);
        }
      };
      reject(frozen, types + "const struct Item *pick(unsigned, struct Item *, const struct Item *);", "left,");
      reject(start + "{ int left = 0; " + call + " }" + finish, signature, "left,");
      const auto conditional = include + "int probe(int take) { " + locals + "struct Item *chosen; ";
      for (auto control : {"if (take)", "while (take)"})
        reject(conditional + control + " { " + call + " take = 0; }" + finish, signature, "chosen)");
      install(warm, original, signature);
      check(before && object(warm) == before, "restore the valid body before editing only its prototype");
      reject(original, readonly, "pick(");
      reject(original, types + "struct Other *pick(unsigned, struct Item *, struct Item *);", "pick(");
      reject(original, types + "struct Item *pick(unsigned, struct Item *, struct Other *);", "right)");
      install(warm, original, signature);
      pl::Session cold;
      install(cold, original, signature);
      check(before && object(warm) == before && object(cold) == before &&
            inspect(warm, original, true) && inspect(cold, original, true),
            "repair restores the same array addresses, call and guard as a fresh build");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), signature);
      cpp.set_source(tu, "/record-dispatch/use.cpp", original, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ also passes two fixed record arrays by address");
    }
  }
}

// #4696. N3096 §§6.2.1, 6.3.2.1, 6.5.2.2 and 6.8.3.
void assigned_record_void_calls() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/forward/cells.h";
  const std::string types = "struct Cell { int key; }; struct Other { int key; };\n";
  const std::string select = "struct Cell *select_cell(unsigned int, struct Cell *);\n";
  const std::string change = "void change(struct Cell *, int);\n";
  const std::string observe = "void change(const struct Cell *, int);\n";
  const auto original = types + select + change;
  const std::string start = "#include \"cells.h\"\nvoid dispatch(int take) { struct Cell items[3]; ";
  const auto declared = start + "struct Cell *q; ";
  const std::string assign = "q = select_cell(3, items); ";
  const std::string use = "change(q, 3); }";
  const auto text = declared + "{ " + assign + "} " + use;
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto pick = std::ranges::find(unit.entities, std::string_view("select_cell"), &pl::Entity::name);
    const auto sink = std::ranges::find(unit.entities, std::string_view("change"), &pl::Entity::name);
    if (unit.functions.size() != 1 || pick == unit.entities.end() || sink == unit.entities.end()) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 3 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto pointer = in.canonical(slots[2].type);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    if (!ast::is_pointer(in, pointer) || !in.types.is<ast::TArray>(slots[1].type) ||
        ast::pointee_of(in, pointer) != in.types.get<ast::TArray>(slots[1].type).elem ||
        !(slots[2].flags & ast::local_flag::indeterminate)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 4 || !tree.is<ast::ExprStmt>(stmts.back().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.back().id).expr;
    if (!tree.is<ast::Call>(expr.id)) return false;
    const auto call = tree.get<ast::Call>(expr.id);
    const auto args = tree.children(call.args);
    if (call.function != sink->id || call.info.type != ast::builtin(in, ast::Builtin::void_) || args.size() != 2 ||
        !tree.is<ast::ImplicitConversion>(args[0].id) || !tree.is<ast::Literal>(args[1].id) ||
        tree.get<ast::Literal>(args[1].id).info.type != integer) return false;
    const auto read = tree.get<ast::ImplicitConversion>(args[0].id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != pointer ||
        !tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 2 ||
        s.byte_offset(tu, {fn.item, fn.body_offset + stmts.back().at + expr.at + args[0].at}) != text.find("q, 3"))
      return false;

    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    std::optional<ir::ValueId> selected, slot;
    unsigned calls = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      const auto operands = graph.operands_of(node);
      if (graph.node(node).op == ir::Op::store && selected && operands.back() == *selected)
        slot = operands[1];
      if (graph.node(node).op != ir::Op::call) continue;
      const auto imms = graph.imms_of(node);
      const auto results = graph.results_of(node);
      if (imms.empty() || operands.size() != 3) return false;
      if (++calls == 1) {
        if (imms.front() != std::to_underlying(pick->id) || results.size() != 2 ||
            graph.value(results.back()).type != ir::Ty::of(pointer)) return false;
        selected = results.back();
      } else {
        if (!slot || imms.front() != std::to_underlying(sink->id) || results.size() != 1 ||
            graph.value(results.front()).type != ir::Ty::state() || graph.value(operands[1]).param ||
            graph.value(operands[1]).type != ir::Ty::of(pointer) ||
            graph.value(operands[2]).type != ir::Ty::of(integer)) return false;
        const auto load = ir::NodeId(graph.value(operands[1]).def);
        if (graph.node(load).op != ir::Op::load || graph.operands_of(load).back() != *slot) return false;
      }
    }
    return calls == 2 && std::ranges::count(graph.nodes, ir::Op::load, &ir::Node::op) == 1 &&
        !std::ranges::count(graph.nodes, ir::Op::copy, &ir::Node::op);
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = profile;
      config.standard = ycxx::lex::SourceStandard::c23;
      const auto install = [&](pl::Session& s, const std::string& body, const std::string& declarations) {
        s.db().set<pp::FileContent>(pp::path_id(header), declarations);
        s.set_source(tu, "/forward/use.c", body, "use.o", {}, config);
      };
      pl::Session warm;
      install(warm, text, original);
      const auto before = object(warm);
      check(before && inspect(warm), "the void call loads exactly the pointer assigned in the nested block");
      install(warm, declared + assign + "{ " + use + " }", original);
      check(object(warm).has_value(), "a store in the enclosing scope reaches a nested void call");
      const auto reject = [&](const std::string& body, const std::string& declarations) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          install(*s, body, declarations);
          const auto& front = s->get<pl::TuFront>(tu);
          check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                front.messages.front().offset == body.rfind("q, 3"), body);
        }
      };
      reject(declared + use, original);
      reject(declared + assign + "{ struct Cell *q; " + use + " }", original);
      for (auto control : {"if (take)", "while (take)"})
        reject(declared + control + " { " + assign + "take = 0; } " + use, original);
      reject(declared + "if (take) goto skip; " + assign + "skip: take = 0; " + use, original);
      const std::string branch = "if (take < 0) { take = 0; } else { ";
      const auto local = start + branch + "struct Cell *q; ";
      const std::string loop = "while (take < 3) { take = take + 1; } ";
      const auto verify_branch = [&](const std::string& body) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          install(*s, body, original);
          const auto& unit = s->get<pl::TuUnit>(tu);
          check(object(*s) && unit.functions.size() == 1, body);
          if (unit.functions.size() != 1) continue;
          const auto& lowered = s->get<pl::FunctionIr>({tu, unit.functions.front().entity});
          check(lowered.body && ir::verify(*lowered.body) &&
                std::ranges::count(lowered.body->nodes, ir::Op::call, &ir::Node::op) == 2,
                "the else arm selects and forwards a pointer exactly once outside its loop");
        }
        check(object(warm) == object(fresh), "the repaired else arm agrees with a fresh build");
      };
      verify_branch(local + loop + assign + use + " }");
      const auto after_loop = local + assign + loop + use + " }";
      verify_branch(after_loop);
      const auto branch_object = object(warm);
      reject(declared + branch + assign + "} " + use, original);
      reject(local + "if (take) { " + assign + "} " + use + " }", original);
      reject(local + "if (take) goto skip; " + assign + "skip: take = 0; " + use + " }", original);
      verify_branch(after_loop);
      check(branch_object && object(warm) == branch_object, "restoring the dominating store repairs the else arm");
      install(warm, text, types + select + observe);
      check(object(warm).has_value(), "a void call can add pointee qualification");
      reject(text, types + select + "void change(struct Other *, int);");
      const auto frozen = start + "const struct Cell *q; " + assign + use;
      install(warm, frozen, types + "const " + select + observe);
      check(object(warm).has_value(), "the void call preserves a const pointee");
      reject(frozen, types + "const " + select + change);
      install(warm, text, original);
      pl::Session cold;
      install(cold, text, original);
      check(before && object(warm) == before && object(cold) == before && inspect(warm) && inspect(cold),
            "repair restores the same pointer store and read in resident and fresh sessions");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), original);
      cpp.set_source(tu, "/forward/use.cpp", text, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ forwards the selected record pointer to a void function");
    }
  }
}

// #4702. N3096 §§6.2.1, 6.3.2.1, 6.5.2.1, 6.5.2.3–4 and 6.8.5–6.
void assigned_record_subscripts() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/assigned-index/cells.h";
  constexpr auto file = "/assigned-index/use.c";
  const std::string choose = "struct Cell *choose(int, struct Cell *);\n";
  const std::string cells = "struct Cell { int slot; int pad; };\n";
  const auto first = cells + choose;
  const auto moved = "struct Cell { int pad; int slot; };\n" + choose;
  const auto frozen = cells + "const " + choose;
  const std::string start = "#include \"cells.h\"\nvoid bump(int *count, struct Cell *base, int i) { ";
  const std::string decl = "struct Cell *q; ";
  const std::string assign = "q = choose(i, base); ";
  const std::string use = "count[q[i].slot]++; ";
  const auto root = start + decl + assign + use + "}";
  const auto effect = start + decl + assign + "count[q[i++].slot]++; }";
  const auto readonly = start + "const " + decl + assign + use + "}";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& text, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 4 || !(locals[3].flags & ast::local_flag::indeterminate) ||
        !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto pointer = in.canonical(locals[3].type);
    const auto cv = text == readonly ? ast::Cv::const_ : ast::Cv::none;
    if (!ast::is_pointer(in, pointer) || ast::cv_of(ast::pointee_of(in, pointer)) != cv) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 3 || !tree.is<ast::ExprStmt>(stmts.back().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.back().id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::Unary>(discard.operand.id)) return false;
    const auto update = tree.get<ast::Unary>(discard.operand.id);
    if (update.op != ast::UnaryOp::post_inc || update.info.type != integer || !tree.is<ast::Unary>(update.operand.id))
      return false;
    const auto counter = tree.get<ast::Unary>(update.operand.id);
    if (counter.op != ast::UnaryOp::deref || !tree.is<ast::Binary>(counter.operand.id)) return false;
    const auto outer = tree.get<ast::Binary>(counter.operand.id);
    if (outer.op != ast::BinaryOp::add || !tree.is<ast::ImplicitConversion>(outer.rhs.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(outer.rhs.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
        !tree.is<ast::Member>(read.operand.id)) return false;
    const auto slot = tree.get<ast::Member>(read.operand.id);
    const auto ordinal = layout == moved ? 1u : 0u;
    if (slot.arrow || slot.field != ordinal || slot.info.type != ast::with_cv(integer, cv) ||
        !tree.is<ast::Unary>(slot.object.id)) return false;
    const auto cell = tree.get<ast::Unary>(slot.object.id);
    if (cell.op != ast::UnaryOp::deref || cell.info.type != ast::pointee_of(in, pointer) ||
        !tree.is<ast::Binary>(cell.operand.id)) return false;
    const auto inner = tree.get<ast::Binary>(cell.operand.id);
    if (inner.op != ast::BinaryOp::add || inner.info.type != pointer ||
        !tree.is<ast::ImplicitConversion>(inner.lhs.id)) return false;
    const auto loaded = tree.get<ast::ImplicitConversion>(inner.lhs.id);
    if (loaded.conversion != ast::ConversionKind::lvalue_to_rvalue || loaded.info.type != pointer ||
        !tree.is<ast::LocalRef>(loaded.operand.id) || tree.get<ast::LocalRef>(loaded.operand.id).local != 3)
      return false;
    if (text == effect && (!tree.is<ast::Unary>(inner.rhs.id) ||
                           tree.get<ast::Unary>(inner.rhs.id).op != ast::UnaryOp::post_inc)) return false;
    const auto offset = fn.body_offset + stmts.back().at + expr.at + discard.operand.at + update.operand.at +
        counter.operand.at + outer.rhs.at + read.operand.at + slot.object.at + cell.operand.at + inner.lhs.at;
    const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(text.find("slot"))});
    if (s.byte_offset(tu, {fn.item, offset}) != text.find("q[") || !site || site->path != header ||
        site->offset != layout.find("slot")) return false;

    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::call) != 1 || count(ir::Op::ptr_add) != 2 || count(ir::Op::ptr_member) != 1 ||
        count(ir::Op::add) != (text == effect ? 2 : 1) || count(ir::Op::copy)) return false;
    std::optional<ir::ValueId> selected, place, address;
    unsigned reads = 0, writes = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      const auto op = graph.node(node).op;
      const auto inputs = graph.operands_of(node);
      if (op == ir::Op::call) selected = graph.results_of(node).back();
      if (op == ir::Op::store && selected && inputs.back() == *selected) place = inputs[1];
      if (op == ir::Op::ptr_member) {
        const auto path = graph.imms_of(node);
        if (!place || path.size() != 3 || path.back() != ir::encode({ir::Step::field, ordinal})) return false;
        if (graph.value(inputs.front()).param) return false;
        const auto add = ir::NodeId(graph.value(inputs.front()).def);
        if (graph.node(add).op != ir::Op::ptr_add) return false;
        const auto base = graph.operands_of(add).front();
        if (graph.value(base).param) return false;
        const auto load = ir::NodeId(graph.value(base).def);
        if (graph.value(base).type != ir::Ty::of(pointer) || graph.node(load).op != ir::Op::load ||
            graph.operands_of(load).back() != *place) return false;
      }
      if (op == ir::Op::ptr_add && graph.value(graph.results_of(node).front()).type ==
          ir::Ty::of(ast::pointer_to(in, integer))) address = graph.results_of(node).front();
      if (op == ir::Op::load && address && inputs[1] == *address) ++reads;
      if (op == ir::Op::store && address && inputs[1] == *address) {
        if (reads != 1 || graph.value(inputs.back()).type != ir::Ty::of(integer)) return false;
        ++writes;
      }
    }
    return reads == 1 && writes == 1;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty())
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.rfind(error), text);
          else if (text == root || text == effect || text == readonly)
            check(object(*s) && inspect(*s, text, layout), text);
          else
            check(object(*s).has_value(), text);
        }
        check(object(warm) == object(cold), "assigned subscript and control-flow edits agree cold and resident");
      };
      verify(root, first);
      const auto before = object(warm);
      verify(root, moved);
      check(before && before != object(warm), "moving slot changes the address used to index count");
      verify(root, "struct Cell { int other; int pad; };\n" + choose, "slot");
      verify(root, "struct Cell { volatile int slot; int pad; };\n" + choose, "slot");
      verify(readonly, frozen);
      verify(root, frozen, "choose(");
      verify(effect, first);
      const auto loop = "for (int j = 0; j < 3; ++j) { " + use + "}";
      verify(start + decl + assign + loop + " }", first);
      verify(start + "if (i < 0) { i = 0; } else { " + decl + assign +
             "while (i < 3) { " + loop + " ++i; } } }", first);
      verify(start + decl + use + "}", first, "q[");
      verify(start + decl + assign + "{ " + decl + use + "} }", first, "q[");
      verify(start + decl + "if (i) { " + assign + "} " + use + "}", first, "q[");
      verify(start + decl + "switch (i) { case 0: " + assign + "case 1: " + use + "} }", first, "q[");
      verify(start + decl + "if (i) goto skip; " + assign + "skip: " + use + "}", first, "q[");
      // Jumping past the read still reaches it on the next trip around the loop.
      verify(start + decl + "if (i) goto tail; " + assign + "while (i < 3) { " + use +
             "tail: ++i; } }", first, "q[");
      verify(root, first);
      check(before && before == object(warm), "repair restores the assigned subscript and original field layout");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first);
      cpp.set_source(tu, "/assigned-index/use.cpp", effect, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ also indexes the selected record once per counter update");
    }
  }
}

// #4049. N3096 §§6.3.2.1, 6.5.3.3, 6.5.9 and 6.8.4.1.
// Adapt 6469fde76 through 7d32ec4ae to the current first-store and object checks.
void record_pointer_slot_guards() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-record-slot-guard/guard.c";
  constexpr std::string_view declaration =
      "struct Record { int value; };\n"
      "void *select_record(int);\n"
      "int inspect(const struct Record *);\n"
      "int guard(int code) { const struct Record *selected;\n";
  constexpr std::string_view assignment =
      "  selected = (const struct Record *)select_record(code);\n";
  const auto test_source = [&](std::string_view predicate, bool assigned = true) {
    return std::format("{}{}  if ({}) return -17;\n  return 29;\n}}\n", declaration,
                       assigned ? assignment : std::string_view{}, predicate);
  };
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto original = test_source("!selected");
  const auto reversed = test_source("nullptr == selected");
  const auto edited = test_source("selected != 0");
  const auto inspect = [&](pl::Session& session, std::string_view text, std::string_view predicate,
                           std::optional<ast::BinaryOp> comparison = std::nullopt, bool null_on_left = false) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("guard"), &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    if (statements.size() != 4 || !tree.is<ast::ExprStmt>(statements[1].id) ||
        !tree.is<ast::If>(statements[2].id) || !tree.is<ast::Return>(statements[3].id)) return false;
    const auto branch = tree.get<ast::If>(statements[2].id);
    if (branch.else_.id != ast::NodeId::none || !tree.is<ast::Return>(branch.then_.id)) return false;

    const auto pointer_read = [&](ast::NodeId id) {
      if (!tree.is<ast::ImplicitConversion>(id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(id);
      return read.conversion == ast::ConversionKind::lvalue_to_rvalue && tree.is<ast::LocalRef>(read.operand.id) &&
          tree.get<ast::LocalRef>(read.operand.id).local == 1 && ast::is_pointer(in, read.info.type) &&
          ast::cv_of(ast::pointee_of(in, read.info.type)) == ast::Cv::const_;
    };
    if (!tree.is<ast::ImplicitConversion>(branch.condition.id)) return false;
    const auto condition = tree.get<ast::ImplicitConversion>(branch.condition.id);
    if (condition.conversion != ast::ConversionKind::boolean || !tree.is<ast::ImplicitConversion>(condition.operand.id))
      return false;
    const auto integer = tree.get<ast::ImplicitConversion>(condition.operand.id);
    if (integer.conversion != ast::ConversionKind::integral ||
        integer.info.type != ast::builtin(in, ast::Builtin::int_)) return false;
    const auto test = integer.operand.id;
    if (!comparison) {
      if (!tree.is<ast::Unary>(test)) return false;
      const auto unary = tree.get<ast::Unary>(test);
      if (unary.op != ast::UnaryOp::not_ || !tree.is<ast::ImplicitConversion>(unary.operand.id)) return false;
      const auto truth = tree.get<ast::ImplicitConversion>(unary.operand.id);
      if (truth.conversion != ast::ConversionKind::boolean || !pointer_read(truth.operand.id)) return false;
    } else {
      if (!tree.is<ast::Binary>(test)) return false;
      const auto binary = tree.get<ast::Binary>(test);
      const auto pointer = null_on_left ? binary.rhs.id : binary.lhs.id;
      const auto null = null_on_left ? binary.lhs.id : binary.rhs.id;
      if (binary.op != *comparison || !pointer_read(pointer) || !tree.is<ast::ImplicitConversion>(null)) return false;
      const auto conversion = tree.get<ast::ImplicitConversion>(null);
      if (conversion.conversion != ast::ConversionKind::null_pointer ||
          conversion.info.type != tree.get<ast::ImplicitConversion>(pointer).info.type) return false;
    }

    const auto at = [&](ast::u32 offset) { return session.byte_offset(tu, {fn->item, fn->body_offset + offset}); };
    const auto written = text.find(predicate);
    const auto start = statements[2].at + branch.condition.at;
    const auto width = tree.width(branch.condition.id);
    if (width != (comparison ? 3u : 2u) || at(start) != written ||
        at(start + width - 1) != text.rfind(comparison && !null_on_left ? "0)" : "selected)") ||
        at(statements[2].at + branch.then_.at) != text.find("return -17")) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto entry = body.terminator(ir::BlockId{0});
    const auto edges = body.succs_of(entry);
    if (body.node(entry).op != ir::Op::cond_br || edges.size() != 2 || edges[0].target == edges[1].target ||
        body.node(body.terminator(edges[0].target)).op != ir::Op::ret ||
        body.node(body.terminator(edges[1].target)).op != ir::Op::ret) return false;
    if (std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != 0) return false;
    const auto slots = in.seqs.elements(fn->body.locals);
    if (slots.size() != 2 || !(slots[1].flags & ast::local_flag::indeterminate)) return false;
    const auto selected = slots[1].type;
    const auto controlling_op = comparison ? ir::Op::ptr_cmp : ir::Op::tobool;
    const auto source_index = null_on_left ? 1u : 0u;
    std::optional<ir::ValueId> source_value;
    for (const auto node : body.nodes_of(ir::BlockId{0})) {
      const auto operands = body.operands_of(node);
      if (body.node(node).op != controlling_op || operands.size() != (comparison ? 2u : 1u) ||
          body.value(operands[source_index]).type != ir::Ty::of(selected)) continue;
      if (source_value) return false;
      if (comparison) {
        const auto null = ir::NodeId(body.value(operands[1 - source_index]).def);
        const auto expected = *comparison == ast::BinaryOp::eq ? ir::Pred::eq : ir::Pred::ne;
        const auto immediates = body.imms_of(node);
        if (body.node(null).op != ir::Op::const_ || immediates.size() != 1 ||
            immediates.front() != std::to_underlying(expected)) return false;
      }
      source_value = operands[source_index];
    }
    if (!source_value) return false;
    const auto invoked = std::ranges::find(body.nodes, ir::Op::call, &ir::Node::op);
    const auto call = ir::NodeId(static_cast<ast::u32>(invoked - body.nodes.begin()));
    const auto load = ir::NodeId(body.value(*source_value).def);
    if (body.node(load).op != ir::Op::load || body.operands_of(load).size() != 2) return false;
    const auto slot_address = body.operands_of(load)[1];
    unsigned stores = 0, loads = 0;
    for (const auto node : body.nodes_of(ir::BlockId{0})) {
      const auto inputs = body.operands_of(node);
      if (body.node(node).op == ir::Op::load && inputs.size() == 2 && inputs[1] == slot_address) ++loads;
      if (body.node(node).op != ir::Op::store || inputs.size() != 3 || inputs[1] != slot_address) continue;
      const auto cast = ir::NodeId(body.value(inputs[2]).def);
      if (body.node(cast).op != ir::Op::ptr_cast || body.operands_of(cast).size() != 1 ||
          body.results_of(call).size() != 2 || body.operands_of(cast).front() != body.results_of(call).back() ||
          std::to_underlying(call) >= std::to_underlying(node) || std::to_underlying(node) >= std::to_underlying(load))
        return false;
      ++stores;
    }
    return stores == 1 && loads == 1;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "record-guard.o", {}, config);
      };
      pl::Session warm;
      install(warm, "struct Record { int value; }; int guard(const struct Record *selected) { "
                    "if (!selected) return -17; return 29; }");
      check(object(warm).has_value(), "the incoming pointer remains directly usable by a returning guard");
      install(warm, original);
      const auto before = object(warm);
      check(before && inspect(warm, original, "!selected"),
            "a returning negation guard loads its assigned pointer once, after the call and store");
      install(warm, reversed);
      check(object(warm) && inspect(warm, reversed, "nullptr == selected", ast::BinaryOp::eq, true),
            "a null pointer constant on the left preserves the written order and reads the same initialized slot");
      install(warm, edited);
      pl::Session cold;
      install(cold, edited);
      const auto changed = object(warm);
      check(before && changed && changed != before && changed == object(cold) &&
            inspect(warm, edited, "selected != 0", ast::BinaryOp::ne) &&
            inspect(cold, edited, "selected != 0", ast::BinaryOp::ne),
            "flipping the null condition changes the returning branch and matches cold code");

      const auto rejects = [&](const std::string& text, std::string_view token, std::string_view message = {}) {
        const auto rejects_in = [&](pl::Session& session) {
          install(session, text);
          const auto& front = session.get<pl::TuFront>(tu);
          return front.has_errors() && !front.messages.empty() && !object(session) &&
                 front.messages.front().offset == text.rfind(token) &&
                 (message.empty() || front.messages.front().text == message);
        };
        pl::Session fresh;
        check(rejects_in(warm) && rejects_in(fresh), text);
      };
      const auto start = std::string(declaration);
      const auto assigned = start + std::string(assignment);
      rejects(test_source("!selected", false), "selected");
      rejects(test_source("selected == nullptr", false), "selected");
      rejects(start + "  if (!selected) return -17;\n" + std::string(assignment) + "  return 29;\n}\n", "selected)");
      auto store_guard = assigned;
      store_guard.replace(store_guard.find("guard(int code)"), std::string_view("guard(int code)").size(),
                          "guard(struct Record *record, int code)");
      rejects(store_guard + "  if (!selected) record->value = 1;\n  return 29;\n}\n", "selected)");
      rejects(test_source("selected == 7"), "7)");
      rejects(test_source("!selected->value"), "selected");
      rejects(assigned + "  return !selected;\n}\n", "selected");
      rejects(assigned + "  return inspect(selected + 1);\n}\n", "selected");
      rejects(assigned + std::string(assignment) + "  return 29;\n}\n", "selected",
              "C record pointer first assignment requires an uninitialized automatic local");

      // A store earlier in the token stream need not execute before the read.
      for (const auto& bypass : {std::format("if (code) {{ {} }}", assignment),
                                 std::format("switch (code) {{ case 1: {} break; }}", assignment),
                                 std::format("if (code) goto probe; {} probe: code = 1;", assignment)}) {
        const auto text = start + bypass + " if (!selected) return -17; return 29; }";
        const auto blocked = [&](pl::Session& session) {
          install(session, text);
          const auto& front = session.get<pl::TuFront>(tu);
          if (!front.has_errors() || front.messages.empty() || object(session)) return false;
          const auto at = front.messages.front().offset;
          return at == text.find("selected =") || at == text.rfind("selected)");
        };
        pl::Session fresh;
        check(blocked(warm) && blocked(fresh), text);
      }

      install(warm, original);
      check(before && object(warm) == before && inspect(warm, original, "!selected"),
            "repair restores the initialized slot read and the original target object");
    }
  }
}

// #4050. N3096 §6.3.2.3p7. Adapt ad94f2f8f to the shared scalar
// assignment. The incomplete destination is never dereferenced.
void opaque_record_member_stores() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-opaque-store/publish.c";
  constexpr auto header = "/c23-opaque-store/layout.h";
  constexpr std::string_view layout =
      "struct Record { unsigned long serial; };\n"
      "struct Opaque; typedef struct Opaque OpaqueAlias; struct Other;\n"
      "typedef void *(*Acquire)(int);\n"
      "struct Holder { int prefix; Acquire acquire; struct Opaque *state; unsigned long suffix; };\n";
  constexpr std::string_view original =
      "#include \"layout.h\"\n"
      "int publish(struct Holder *holder, int code) {\n"
      "  struct Record *selected;\n"
      "  selected = (struct Record *)holder->acquire(code);\n"
      "  holder->state = (struct Opaque *)selected;\n"
      "  return 31;\n"
      "}\n";
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto substituted = [](std::string_view text, std::string_view before, std::string_view after) {
    return std::string(text).replace(text.find(before), before.size(), after);
  };
  const auto moved = substituted(layout, "struct Opaque *state; unsigned long suffix;",
                                 "unsigned long suffix; struct Opaque *state;");
  const auto alias = substituted(original, "(struct Opaque *)selected", "(OpaqueAlias *)selected");
  const auto inspect = [&](pl::Session& session, std::string_view text, std::string_view records,
                           ast::u32 ordinal, ast::u32 cast_width) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("publish"), &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    const auto locals = in.seqs.elements(fn->body.locals);
    if (stmts.size() != 4 || locals.size() != 3 || !tree.is<ast::ExprStmt>(stmts[2].id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts[2].id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto assignment = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (assignment.op != ast::AssignOp::assign || !tree.is<ast::Member>(assignment.lhs.id) ||
        !tree.is<ast::ImplicitConversion>(assignment.rhs.id)) return false;
    const auto field = tree.get<ast::Member>(assignment.lhs.id);
    const auto cast = tree.get<ast::ImplicitConversion>(assignment.rhs.id);
    const auto from = in.canonical(locals[2].type);
    const auto to = in.canonical(field.info.type);
    if (!ast::is_pointer(in, from) || !ast::is_pointer(in, to)) return false;
    const auto from_record = ast::pointee_of(in, from);
    const auto to_record = ast::pointee_of(in, to);
    if (!field.arrow || field.field != ordinal || field.member == ast::EntityId::none ||
        field.info.category != ast::ValueCategory::lvalue || in.canonical(assignment.computation) != to ||
        assignment.info.category != ast::ValueCategory::prvalue || in.canonical(assignment.info.type) != to ||
        from_record == to_record || !in.types.is<ast::TClass>(from_record) || !in.types.is<ast::TClass>(to_record) ||
        cast.conversion != ast::ConversionKind::reinterpret ||
        cast.info.category != ast::ValueCategory::prvalue || in.canonical(cast.info.type) != to ||
        cast.operand.at != cast_width || tree.width(assignment.rhs.id) != cast_width + 1 ||
        !tree.is<ast::ImplicitConversion>(cast.operand.id) || !tree.is<ast::ImplicitConversion>(field.object.id))
      return false;
    const auto receiver = tree.get<ast::ImplicitConversion>(field.object.id);
    if (receiver.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(receiver.operand.id) ||
        tree.get<ast::LocalRef>(receiver.operand.id).local != 0) return false;
    const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != from ||
        read.operand.at != 0 || !tree.is<ast::LocalRef>(read.operand.id) ||
        tree.get<ast::LocalRef>(read.operand.id).local != 2) return false;

    const auto at = [&](ast::u32 offset) { return session.byte_offset(tu, {fn->item, fn->body_offset + offset}); };
    const auto store_at = stmts[2].at + expr.at + discard.operand.at;
    const auto cast_at = store_at + assignment.rhs.at;
    const auto field_use = static_cast<ast::u32>(text.find("state ="));
    if (at(store_at) != text.find("holder->state") || at(store_at + assignment.lhs.at + 2) != field_use ||
        at(cast_at) != text.find('(', field_use) || at(cast_at + cast.operand.at) != text.rfind("selected;"))
      return false;
    const auto resolved = session.get<pl::DefinitionAt>({tu, pp::path_id(file), field_use});
    if (!resolved || resolved->path != header || resolved->offset != records.find("state;")) return false;

    const auto& generated = session.get<pl::FunctionIr>({tu, entity->id});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    const auto node_for = [&](ir::Op op) {
      return ir::NodeId(static_cast<ast::u32>(std::ranges::find(body.nodes, op, &ir::Node::op) - body.nodes.begin()));
    };
    if (std::ranges::count(body.nodes, ir::Op::call_ind, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 0 ||
        std::ranges::count(body.nodes, ir::Op::ptr_reinterpret, &ir::Node::op) != 1) return false;
    const auto call = node_for(ir::Op::call_ind);
    const auto converted = node_for(ir::Op::ptr_reinterpret);
    const auto input = body.operands_of(converted);
    const auto value = body.results_of(converted);
    if (input.size() != 1 || value.size() != 1 || body.value(input[0]).type != ir::Ty::of(from) ||
        body.value(value[0]).type != ir::Ty::of(to)) return false;
    const auto load = ir::NodeId(body.value(input[0]).def);
    if (body.node(load).op != ir::Op::load || body.operands_of(load).size() != 2) return false;
    const auto slot = body.operands_of(load)[1];
    const auto call_value = body.results_of(call).back();
    unsigned local_stores = 0;
    unsigned member_stores = 0;
    for (const auto node : body.nodes_of(ir::BlockId{0})) {
      const auto operands = body.operands_of(node);
      if (body.node(node).op != ir::Op::store || operands.size() != 3) continue;
      if (operands[1] == slot) {
        const auto pointer_cast = ir::NodeId(body.value(operands[2]).def);
        if (body.node(pointer_cast).op != ir::Op::ptr_cast || body.operands_of(pointer_cast).size() != 1 ||
            body.operands_of(pointer_cast).front() != call_value ||
            node <= call || node >= load)
          return false;
        ++local_stores;
      } else if (operands[2] == value[0]) {
        const auto address = ir::NodeId(body.value(operands[1]).def);
        const auto path = body.imms_of(address);
        if (body.node(address).op != ir::Op::ptr_member || path.size() != 3 || path[1] != 1 ||
            path[2] != ir::encode({ir::Step::field, ordinal}) || node <= converted)
          return false;
        ++member_stores;
      }
    }
    return local_stores == 1 && member_stores == 1;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      config.target = target;
      const auto install = [&](pl::Session& session, std::string_view text, std::string_view records) {
        session.db().set<pp::FileContent>(pp::path_id(header), std::string(records));
        session.set_source(tu, file, std::string(text), "opaque-store.o", {}, config);
      };
      pl::Session warm;
      install(warm, original, layout);
      const auto before = object(warm);
      check(before && inspect(warm, original, layout, 2, 5),
            "one call populates the local, then a located reinterpretation supplies the nominal field store");
      install(warm, original, moved);
      pl::Session cold;
      install(cold, original, moved);
      const auto after = object(warm);
      check(before && after && after != before && after == object(cold) &&
            inspect(warm, original, moved, 3, 5) && inspect(cold, original, moved, 3, 5),
            "moving the field changes its address and declaration while resident output matches a cold build");
      install(warm, alias, layout);
      check(object(warm) && inspect(warm, alias, layout, 2, 4),
            "a visible typedef and the tag denote the same incomplete destination with separate written spans");

      const auto rejects = [&](std::string_view text, std::string_view marker, std::string_view records = {}) {
        const auto rejects_in = [&](pl::Session& session) {
          install(session, text, records.empty() ? layout : records);
          const auto& front = session.get<pl::TuFront>(tu);
          return front.has_errors() && !front.messages.empty() && !object(session) &&
                 front.messages.front().offset == text.rfind(marker);
        };
        pl::Session fresh;
        check(rejects_in(warm) && rejects_in(fresh), text);
      };
      constexpr auto rhs = "(struct Opaque *)selected";
      rejects(substituted(original, rhs, "selected"), "selected;");
      for (auto type : {"struct Record", "struct Other", "struct Unknown", "const struct Opaque"})
        rejects(substituted(original, rhs, std::format("({} *)selected", type)), type);
      rejects(original, "struct Opaque", substituted(layout, "struct Opaque *state;", "struct Other *state;"));
      rejects(substituted(alias, "int code) {", "int OpaqueAlias, int code) {"), "OpaqueAlias *)");
      rejects(substituted(original, "struct Holder *holder", "const struct Holder *holder"), "state =");
      rejects(original, "state =", substituted(layout, "*state;", "*const state;"));
      rejects(original, "state =", substituted(layout, "*state;", "*volatile state;"));
      const auto incoming = substituted(original, "int code) {", "int code, struct Record *incoming) {");
      rejects(substituted(incoming, rhs, "(struct Opaque *)incoming"), "incoming;");
      const auto const_source = substituted(original, "struct Record *selected", "const struct Record *selected");
      rejects(substituted(const_source, "(struct Record *)holder", "(const struct Record *)holder"), "selected;");

      // Each route to the cast must have initialized the local.
      constexpr auto store = "selected = (struct Record *)holder->acquire(code);";
      rejects(substituted(original, store, ""), "selected;");
      for (const auto& bypass : {std::format("if (code) {{ {} }}", store),
                                 std::format("switch (code) {{ case 1: {} break; }}", store),
                                 std::format("if (code) goto publish_now; {} publish_now: code = 1;", store)})
        rejects(substituted(original, store, bypass), "selected;");
      install(warm, original, layout);
      check(before && object(warm) == before && inspect(warm, original, layout, 2, 5),
            "repair restores the initial layout, typed store and object after rejected edits");
    }
  }
}

// #4693. N3096 §§6.3.2.3, 6.5, 6.5.2.2–3 and 6.5.4. Only the
// grouped expression reads a State field. Neither form reads a Hidden.
void opaque_record_call_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/cast-argument/use.c";
  constexpr auto header = "/cast-argument/types.h";
  const std::string layout =
      "struct Hidden; struct Other { unsigned flags; };\n"
      "typedef struct State { unsigned flags; int serial; } State;\n"
      "struct User { struct Hidden *data; int id; };\n"
      "int publish(State *);\nint update(int);\n"
      "typedef enum { Failed = -1, Ready = 1 } Reply;\nReply notify(State *, int);\n";
  const std::string include = "#include \"types.h\"\n";
  const auto root = include +
      "int send(const struct User *u) { return publish((State *)u->data); }\n"
      "int change(const struct User *u) { return update(((State *)u->data)->flags); }\n";
  const auto replace = [](std::string text, std::string_view before, std::string_view after) {
    text.replace(text.find(before), before.size(), after);
    return text;
  };
  const auto moved = replace(replace(layout, "unsigned flags; int serial;", "int serial; unsigned flags;"),
                             "struct Hidden *data; int id;", "int id; struct Hidden *data;");
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& records) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto ordinal = records == moved ? 1u : 0u;
    const auto publish = std::ranges::find(unit.entities, std::string_view("publish"), &pl::Entity::name);
    if (publish == unit.entities.end() || !in.types.is<ast::TFunction>(in.canonical(publish->type))) return false;
    const auto formals = in.seqs.elements(in.types.get<ast::TFunction>(in.canonical(publish->type)).params);
    if (formals.size() != 1) return false;
    const auto pointer = in.canonical(formals.front());
    if (!ast::is_pointer(in, pointer) || !in.types.is<ast::TClass>(ast::pointee_of(in, pointer))) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
      const auto result = tree.get<ast::Return>(stmts.front().id).value;
      if (!tree.is<ast::Call>(result.id)) return false;
      const auto call = tree.get<ast::Call>(result.id);
      const auto args = tree.children(call.args);
      const std::string_view name = i ? "update" : "publish";
      const auto callee = std::ranges::find(unit.entities, name, &pl::Entity::name);
      if (callee == unit.entities.end() || call.function != callee->id || args.size() != 1) return false;
      const auto base = fn.body_offset + stmts.front().at + result.at + args[0].at;
      const auto at = [&](ast::u32 delta) { return s.byte_offset(tu, {fn.item, base + delta}); };
      const auto use = root.find(name);
      const auto points_to = [&](std::string_view field, unsigned delta, std::size_t expected) {
        const auto offset = static_cast<ast::u32>(root.find(field, use));
        const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), offset});
        return at(delta) == offset && site && site->path == header && site->offset == expected;
      };
      auto id = args[0].id;
      if (at(0) != root.find('(', use) + 1 || tree.width(id) != (i ? 11u : 7u) ||
          !points_to("data", 6 + i, records.find("data;"))) return false;
      if (i) {
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto convert = tree.get<ast::ImplicitConversion>(id);
        if (convert.conversion != ast::ConversionKind::integral || convert.info.type != integer ||
            !tree.is<ast::ImplicitConversion>(convert.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(convert.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != word ||
            !tree.is<ast::Member>(read.operand.id)) return false;
        const auto flags = tree.get<ast::Member>(read.operand.id);
        if (!flags.arrow || flags.field != ordinal || flags.member == ast::EntityId::none ||
            !points_to("flags", 10, records.rfind("flags;")) || !tree.is<ast::Paren>(flags.object.id)) return false;
        const auto group = tree.get<ast::Paren>(flags.object.id);
        if (group.operand.at != 1 || in.canonical(group.info.type) != pointer) return false;
        id = group.operand.id;
      }
      if (!tree.is<ast::ImplicitConversion>(id)) return false;
      const auto cast = tree.get<ast::ImplicitConversion>(id);
      if (cast.conversion != ast::ConversionKind::reinterpret || in.canonical(cast.info.type) != pointer ||
          cast.info.category != ast::ValueCategory::prvalue || cast.operand.at != 4 ||
          at(i + cast.operand.at) != root.find("u->", use) || !tree.is<ast::ImplicitConversion>(cast.operand.id))
        return false;
      const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
      const auto opaque = in.canonical(read.info.type);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !ast::is_pointer(in, opaque) ||
          !in.types.is<ast::TClass>(ast::pointee_of(in, opaque)) || opaque == pointer ||
          !tree.is<ast::Member>(read.operand.id)) return false;
      const auto data = tree.get<ast::Member>(read.operand.id);
      if (!data.arrow || data.field != ordinal || data.member == ast::EntityId::none ||
          data.info.type != ast::with_cv(opaque, ast::Cv::const_) ||
          !tree.is<ast::ImplicitConversion>(data.object.id)) return false;
      const auto receiver = tree.get<ast::ImplicitConversion>(data.object.id);
      if (receiver.conversion != ast::ConversionKind::lvalue_to_rvalue ||
          !tree.is<ast::LocalRef>(receiver.operand.id) || tree.get<ast::LocalRef>(receiver.operand.id).local != 0)
        return false;

      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
      if (count(ir::Op::call) != 1 || count(ir::Op::ptr_reinterpret) != 1 || count(ir::Op::ptr_member) != 1 + i ||
          count(ir::Op::load) != 2 + i || count(ir::Op::copy)) return false;
      const auto invoke = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
      if (graph.operands_of(invoke).size() != 2 || graph.imms_of(invoke).empty() ||
          graph.imms_of(invoke).front() != std::to_underlying(callee->id)) return false;
      auto value = graph.operands_of(invoke).back();
      const auto step = [&](ir::Op op, ast::QualType type) {
        if (graph.value(value).param || graph.value(value).type != ir::Ty::of(type)) return false;
        const auto node = ir::NodeId(graph.value(value).def);
        if (graph.node(node).op != op) return false;
        value = graph.operands_of(node).back();
        return true;
      };
      const auto member = [&] {
        const auto node = ir::NodeId(graph.value(value).def);
        const auto path = graph.imms_of(node);
        if (graph.node(node).op != ir::Op::ptr_member || path.size() != 3 ||
            path[2] != ir::encode({ir::Step::field, ordinal})) return false;
        value = graph.operands_of(node).front();
        return true;
      };
      if (i && (!step(ir::Op::iconv, integer) || !step(ir::Op::load, word) || !member())) return false;
      if (!step(ir::Op::ptr_reinterpret, pointer) || !step(ir::Op::load, opaque) || !member()) return false;
    }
    return true;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = mode;
      const auto install = [&](pl::Session& s, const std::string& records, const std::string& text) {
        s.db().set<pp::FileContent>(pp::path_id(header), records);
        s.set_source(tu, file, text, "use.o", {}, config);
      };
      pl::Session warm;
      install(warm, layout, root);
      const auto before = object(warm);
      check(before && inspect(warm, layout), "both argument forms preserve the nominal cast and member locations");
      install(warm, moved, root);
      pl::Session cold;
      install(cold, moved, root);
      const auto after = object(warm);
      check(before && after && after != before && after == object(cold) && inspect(warm, moved) && inspect(cold, moved),
            "changes to both records update each field path identically cold and resident");

      const auto reject = [&](const std::string& records, const std::string& text, std::string_view marker,
                              std::string_view note = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          install(*s, records, text);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!front.has_errors() || front.messages.empty() || object(*s)) { check(false, text); continue; }
          const auto& error = front.messages.front();
          check(error.offset == text.find(marker), text);
          if (note.empty()) continue;
          const auto at = records.find(note);
          const auto line = std::ranges::count(std::string_view(records).substr(0, at), '\n') + 1;
          check(error.notes.size() == 1 && error.notes.front().source && error.notes.front().source->file == header &&
                error.notes.front().source->first.line == line &&
                error.notes.front().source->first.column == at - records.rfind('\n', at), records);
        }
      };
      reject(replace(moved, "publish(State *)", "publish(struct Other *)"), root, "(State *", "publish(");
      reject(replace(layout, "struct Hidden *data", "struct Hidden *volatile data"), root, "data");
      reject(replace(layout, "unsigned flags; int serial", "volatile unsigned flags; int serial"), root, "flags");
      reject(replace(layout, "struct Hidden *data", "int data"), root, "data");
      reject(layout, replace(root, "u->data", "u->absent"), "absent");
      reject(layout, replace(root, "->flags", "->missing"), "missing");
      reject(layout, replace(root, "send(const struct User *u)", "send(const struct User *u, int State)"), ")u->data");

      const auto readonly = replace(replace(layout, "struct Hidden *data", "const struct Hidden *data"),
                                    "publish(State *)", "publish(const State *)");
      const auto qualified = include +
          "int send(struct User *u) { return publish((const State *)u->data); }\n"
          "int change(struct User *u) { return update(((const State *)u->data)->flags); }\n";
      install(warm, readonly, qualified);
      check(object(warm).has_value(), "casts preserve the qualification of the opaque pointee");
      const auto alternate = replace(root, "->flags", "->serial");
      install(warm, layout, alternate);
      pl::Session fresh;
      install(fresh, layout, alternate);
      check(before && object(warm) && object(warm) != before && object(warm) == object(fresh),
            "editing only the selected argument changes the loaded field and restores cold agreement");

      const auto notify = include + "int run(struct User *u) { "
          "notify((State *)u->data, ((State *)u->data)->flags); return 1; }";
      install(warm, layout, notify);
      const auto nominal_call = [&] {
        const auto& unit = warm.get<pl::TuUnit>(tu);
        if (unit.front_failed || unit.functions.size() != 1) return false;
        const auto& lowered = warm.get<pl::FunctionIr>({tu, unit.functions.front().entity});
        if (!lowered.body || !ir::verify(*lowered.body)) return false;
        const auto& graph = *lowered.body;
        auto& in = warm.interners();
        const auto callee = std::ranges::find(unit.entities, std::string_view("notify"), &pl::Entity::name);
        if (callee == unit.entities.end() || !in.types.is<ast::TFunction>(in.canonical(callee->type))) return false;
        const auto result = in.canonical(in.types.get<ast::TFunction>(in.canonical(callee->type)).ret);
        if (!in.types.is<ast::TEnum>(result) || std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1 ||
            std::ranges::count(graph.nodes, ir::Op::ptr_reinterpret, &ir::Node::op) != 2) return false;
        const auto call = std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op);
        const auto outputs = graph.results_of(ir::NodeId(call - graph.nodes.begin()));
        return outputs.size() == 2 && graph.value(outputs.back()).type == ir::Ty::of(result);
      };
      check(object(warm) && nominal_call(), "both casts feed one discarded call with a nominal enum result");
      install(warm, layout, root);
      check(before && object(warm) == before && inspect(warm, layout),
            "repair restores both argument forms and the original object");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
      // [expr.reinterpret.cast] spells the object pointer conversion
      // explicitly and keeps the same field and call boundaries as C.
      const auto control = include +
          "int send(const User *u) { return publish(reinterpret_cast<State *>(u->data)); }\n"
          "int change(const User *u) { return update((reinterpret_cast<State *>(u->data))->flags); }\n";
      cpp.set_source(tu, "/cast-argument/use.cpp", control, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ accepts the explicit pointer cast and grouped member read");
    }
  }
}

// #4700. N3096 §§6.3.1.1, 6.3.2.3, 6.5.2.3, 6.5.4, 6.5.9 and 6.8.4.1.
void opaque_enum_conditions() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/opaque-condition/use.c";
  constexpr auto header = "/opaque-condition/types.h";
  const std::string initial =
      "enum Status { Failed = -1, Done = 7 }; struct Hidden;\n"
      "typedef struct State { enum Status status; int pad; } State;\n"
      "struct User { struct Hidden *ptr; int id; };\n";
  const auto edit = [](std::string text, std::string_view from, std::string_view to) {
    return text.replace(text.find(from), from.size(), to);
  };
  const auto moved = edit(edit(initial, "enum Status status; int pad;", "int pad; enum Status status;"),
                          "struct Hidden *ptr; int id;", "int id; struct Hidden *ptr;");
  const auto changed = edit(moved, "Done = 7", "Done = 23");
  const std::string root =
      "#include \"types.h\"\nint check(const struct User *p) { "
      "if (((State *)p->ptr)->status == Done) return 1; return 0; }";
  const auto reversed = edit(root, "((State *)p->ptr)->status == Done", "Done != ((State *)p->ptr)->status");
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& records,
                           const std::string& text) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::If>(stmts[0].id)) return false;
    const auto cond = tree.get<ast::If>(stmts[0].id).condition;
    if (!tree.is<ast::ImplicitConversion>(cond.id)) return false;
    const auto truth = tree.get<ast::ImplicitConversion>(cond.id);
    if (truth.conversion != ast::ConversionKind::boolean || !tree.is<ast::ImplicitConversion>(truth.operand.id))
      return false;
    const auto result = tree.get<ast::ImplicitConversion>(truth.operand.id);
    if (result.info.type != integer || !tree.is<ast::Binary>(result.operand.id)) return false;
    const auto cmp = tree.get<ast::Binary>(result.operand.id);
    const bool reverse = text == reversed;
    const auto value = reverse ? cmp.lhs : cmp.rhs;
    const auto field = reverse ? cmp.rhs : cmp.lhs;
    if (cmp.op != (reverse ? ast::BinaryOp::ne : ast::BinaryOp::eq) || !tree.is<ast::Literal>(value.id) ||
        !tree.is<ast::ImplicitConversion>(field.id)) return false;
    const auto literal = tree.get<ast::Literal>(value.id);
    const auto base = fn.body_offset + stmts[0].at + cond.at + truth.operand.at + result.operand.at;
    if (literal.info.type != integer ||
        literal.value != ast::int_value(in, target, integer, records == changed ? 23 : 7) ||
        s.byte_offset(tu, {fn.item, base + value.at}) != text.find("Done")) return false;
    const auto promoted = tree.get<ast::ImplicitConversion>(field.id);
    if (promoted.conversion != ast::ConversionKind::integral || promoted.info.type != integer ||
        !tree.is<ast::ImplicitConversion>(promoted.operand.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(promoted.operand.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !in.types.is<ast::TEnum>(in.canonical(read.info.type)) ||
        !tree.is<ast::Member>(read.operand.id)) return false;
    const auto status = tree.get<ast::Member>(read.operand.id);
    const auto ordinal = records == initial ? 0u : 1u;
    if (!status.arrow || status.field != ordinal || status.info.category != ast::ValueCategory::lvalue ||
        !tree.is<ast::Paren>(status.object.id)) return false;
    const auto group = tree.get<ast::Paren>(status.object.id);
    if (!tree.is<ast::ImplicitConversion>(group.operand.id)) return false;
    const auto cast = tree.get<ast::ImplicitConversion>(group.operand.id);
    const auto pointer = in.canonical(cast.info.type);
    if (cast.conversion != ast::ConversionKind::reinterpret || !ast::is_pointer(in, pointer) ||
        !in.types.is<ast::TClass>(ast::pointee_of(in, pointer)) || !tree.is<ast::ImplicitConversion>(cast.operand.id))
      return false;
    const auto opaque = tree.get<ast::ImplicitConversion>(cast.operand.id);
    if (opaque.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(opaque.info.type) == pointer ||
        !tree.is<ast::Member>(opaque.operand.id)) return false;
    const auto ptr = tree.get<ast::Member>(opaque.operand.id);
    if (!ptr.arrow || ptr.field != ordinal || ast::cv_of(ptr.info.type) != ast::Cv::const_) return false;
    for (auto name : {"ptr", "status"}) {
      const auto offset = static_cast<ast::u32>(text.find(name));
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), offset});
      if (!site || site->path != header || site->offset != records.find(name)) return false;
    }
    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::load) != 3 || count(ir::Op::ptr_member) != 2 || count(ir::Op::ptr_reinterpret) != 1 ||
        !count(ir::Op::icmp) || count(ir::Op::copy)) return false;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op == ir::Op::ptr_member) {
        const auto path = graph.imms_of(node);
        if (path.size() != 3 || path[2] != ir::encode({ir::Step::field, ordinal})) return false;
      }
      if (graph.node(node).op == ir::Op::ptr_reinterpret &&
          graph.value(graph.results_of(node).front()).type != ir::Ty::of(pointer)) return false;
    }
    return true;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = profile;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      const auto verify = [&](const std::string& records, const std::string& text, std::string_view error = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), records);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty())
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.rfind(error), text);
          else
            check(object(*s) && inspect(*s, *target, records, text), text);
        }
        check(object(warm) == object(fresh), "enum conditions agree cold and resident");
      };
      verify(initial, root);
      const auto before = object(warm);
      verify(moved, root);
      const auto relocated = object(warm);
      verify(changed, root);
      check(before && relocated && before != relocated && relocated != object(warm),
            "editing the two field locations and then only Done changes the comparison");
      verify(changed, reversed);
      verify(edit(initial, "status;", "other;"), root, "status");
      verify(edit(initial, "*ptr;", "*other;"), root, "ptr");
      verify(edit(initial, "enum Status status", "volatile enum Status status"), root, "status");
      verify(edit(initial, "*ptr;", "*volatile ptr;"), root, "ptr");
      verify(initial, edit(root, "*p)", "*p, int State)"), ")p->ptr");
      warm.db().set<pp::FileContent>(pp::path_id(header), edit(initial, "struct Hidden *ptr", "const struct Hidden *ptr"));
      warm.set_source(tu, file, edit(root, "(State *)", "(const State *)"), "use.o", {}, config);
      check(object(warm).has_value(), "the grouped cast can retain the const pointee");
      verify(initial, root);
      check(before && before == object(warm), "repair restores the enum comparison and both member paths");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), initial);
      cpp.set_source(tu, "/opaque-condition/use.cpp", edit(root, "(State *)p->ptr", "reinterpret_cast<State *>(p->ptr)"),
                     "use.o", {}, config);
      check(object(cpp).has_value(), "C++ reads the enum through an explicit pointer reinterpretation");
    }
  }
}

// #4054. N3096 §§6.3.1.3, 6.3.2.1 and 6.5.2.2. Adapt 09ca07e3e
// to the common argument conversions and the prototype diagnostic.
void direct_call_local_reads() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-call-local-reads/relay.c";
  constexpr std::string_view initial =
      "typedef unsigned int Flags;\n"
      "struct Record { unsigned long stamp; }; struct Other { unsigned long stamp; };\n"
      "unsigned int make_flags(int); void *select_record(int);\n"
      "int consume(const struct Record *, int, int);\n"
      "int relay(int code, int mode) {\n"
      "  const struct Record *selected;\n"
      "  Flags comp_flags = 64U | make_flags(mode), alternate = 0x80000001U;\n"
      "  selected = (const struct Record *)select_record(code);\n"
      "  return consume(selected, comp_flags, code);\n"
      "}\n";
  const auto native = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto substitute = [](std::string_view text, std::string_view before, std::string_view after) {
    return std::string(text).replace(text.find(before), before.size(), after);
  };
  const auto edited = substitute(initial, "consume(selected, comp_flags", "consume(selected, alternate");
  const auto inspect = [&](pl::Session& session, std::string_view text, bool changed) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto relay = std::ranges::find(unit.entities, std::string_view("relay"), &pl::Entity::name);
    const auto consume = std::ranges::find(unit.entities, std::string_view("consume"), &pl::Entity::name);
    if (relay == unit.entities.end() || consume == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, relay->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    const auto locals = in.seqs.elements(fn->body.locals);
    const auto flag_slot = changed ? 4u : 3u;
    const bool assigned = text.contains("unsigned int comp_flags;");
    if (stmts.size() != (assigned ? 5u : 4u) || locals.size() != (assigned ? 4u : 5u) ||
        !tree.is<ast::Return>(stmts.back().id)) return false;
    if (assigned && (!(locals[3].flags & ast::local_flag::indeterminate) ||
                     !tree.is<ast::LocalVar>(locals[3].decl) ||
                     tree.get<ast::LocalVar>(locals[3].decl).init.id != ast::NodeId::none)) return false;
    const auto returned = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::Call>(returned.id)) return false;
    const auto call = tree.get<ast::Call>(returned.id);
    const auto args = tree.children(call.args);
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto uint_type = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto pointer = in.canonical(locals[2].type);
    const auto signature = in.canonical(consume->type);
    if (!in.types.is<ast::TFunction>(signature)) return false;
    const auto parameters = in.seqs.elements(in.types.get<ast::TFunction>(signature).params);
    if (call.function != consume->id || call.info.type != int_type || args.size() != 3 ||
        parameters.size() != 3 || parameters[0] != pointer || parameters[1] != int_type ||
        !ast::is_pointer(in, pointer) || ast::cv_of(ast::pointee_of(in, pointer)) != ast::Cv::const_) return false;
    const auto read = [&](ast::NodeId node, ast::u32 slot, ast::QualType type) {
      if (!tree.is<ast::ImplicitConversion>(node)) return false;
      const auto load = tree.get<ast::ImplicitConversion>(node);
      if (load.conversion != ast::ConversionKind::lvalue_to_rvalue ||
          load.info.category != ast::ValueCategory::prvalue || in.canonical(load.info.type) != type ||
          load.operand.at != 0 || tree.width(node) != 1 || !tree.is<ast::LocalRef>(load.operand.id)) return false;
      const auto object = tree.get<ast::LocalRef>(load.operand.id);
      return object.local == slot && object.info.category == ast::ValueCategory::lvalue &&
          in.canonical(object.info.type) == type && tree.width(load.operand.id) == 1;
    };
    if (!read(args[0].id, 2, pointer) || !read(args[2].id, 0, int_type) ||
        !tree.is<ast::ImplicitConversion>(args[1].id)) return false;
    const auto convert = tree.get<ast::ImplicitConversion>(args[1].id);
    if (convert.conversion != ast::ConversionKind::integral || convert.operand.at != 0 ||
        convert.info.category != ast::ValueCategory::prvalue || convert.info.type != int_type ||
        tree.width(args[1].id) != 1 || !read(convert.operand.id, flag_slot, uint_type)) return false;
    const auto call_at = fn->body_offset + stmts.back().at + returned.at;
    const auto at = [&](ast::u32 offset) { return session.byte_offset(tu, {fn->item, call_at + offset}); };
    if (at(0) != text.rfind("consume(") || at(args[0].at) != text.rfind("selected,") ||
        at(args[1].at) != text.rfind(changed ? "alternate," : "comp_flags,") ||
        at(args[2].at) != text.rfind("code)")) return false;

    const auto& generated = session.get<pl::FunctionIr>({tu, relay->id});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    const auto place = [&](ir::ValueId value, ast::QualType type) -> std::optional<ir::ValueId> {
      if (body.value(value).type != ir::Ty::of(type) || body.value(value).param) return std::nullopt;
      const auto node = ir::NodeId(body.value(value).def);
      const auto operands = body.operands_of(node);
      if (body.node(node).op != ir::Op::load || operands.size() != 2 ||
          (body.node(node).flags & ir::bit(ir::Flag::volatile_))) return std::nullopt;
      return operands[1];
    };
    unsigned calls = 0;
    std::optional<ir::ValueId> record_place;
    std::optional<ir::ValueId> flags_place;
    for (auto node : body.nodes_of(ir::BlockId{0})) {
      if (body.node(node).op != ir::Op::call) continue;
      const auto imms = body.imms_of(node);
      if (imms.empty() || imms.front() != std::to_underlying(consume->id)) continue;
      ++calls;
      const auto inputs = body.operands_of(node);
      if (inputs.size() != 4 || body.value(inputs[2]).type != ir::Ty::of(int_type) || body.value(inputs[2]).param)
        return false;
      record_place = place(inputs[1], pointer);
      const auto integer = ir::NodeId(body.value(inputs[2]).def);
      const auto operands = body.operands_of(integer);
      if (body.node(integer).op != ir::Op::iconv || operands.size() != 1) return false;
      flags_place = place(operands[0], uint_type);
    }
    const auto reads_of = [&](ir::ValueId address) {
      return std::ranges::count_if(body.nodes_of(ir::BlockId{0}), [&](auto node) {
        const auto operands = body.operands_of(node);
        return body.node(node).op == ir::Op::load && operands.size() == 2 && operands[1] == address;
      });
    };
    return calls == 1 && record_place && flags_place && record_place != flags_place &&
        reads_of(*record_place) == 1 && reads_of(*flags_place) == 1;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& session, std::string_view text) {
        session.set_source(tu, file, std::string(text), "call-local.o", {}, config);
      };
      pl::Session warm;
      install(warm, initial);
      const auto before = native(warm);
      check(before && inspect(warm, initial, false),
            "pass the nominal pointer and convert one unsigned local read to int in the written argument order");
      install(warm, edited);
      pl::Session cold;
      install(cold, edited);
      const auto after = native(warm);
      check(before && after && after != before && after == native(cold) &&
            inspect(warm, edited, true) && inspect(cold, edited, true),
            "switching only the argument name changes the local slot and agrees with a fresh build");

      const auto assigned = substitute(initial, "Flags comp_flags = 64U | make_flags(mode), alternate = 0x80000001U;",
                                       "unsigned int comp_flags; comp_flags = 64U;");
      install(warm, assigned);
      check(native(warm) && inspect(warm, assigned, false),
            "the unsigned local has no initializer and receives its value by assignment before conversion");
      const auto reject = [&](std::string_view text) {
        const auto rejects_in = [&](pl::Session& session) {
          install(session, text);
          const auto& front = session.get<pl::TuFront>(tu);
          if (!front.has_errors() || front.messages.size() != 1 || native(session)) return false;
          const auto& error = front.messages.front();
          if (error.offset != text.rfind("selected,") || error.notes.size() != 1 ||
              !error.notes.front().source) return false;
          const auto& note = *error.notes.front().source;
          return note.file == file && note.first.line == 4 && note.first.column == 5;
        };
        pl::Session fresh;
        check(rejects_in(warm) && rejects_in(fresh), text);
      };
      constexpr auto first_store = "selected = (const struct Record *)select_record(code);";
      const auto no_pointer_store = substitute(initial, first_store, "");
      reject(no_pointer_store);
      reject(substitute(no_pointer_store, "*selected;", "*volatile selected;"));
      reject(substitute(initial, "consume(const struct Record *", "consume(const struct Other *"));
      reject(substitute(initial, "consume(const struct Record *", "consume(struct Record *"));
      reject(substitute(initial, first_store, std::format("if (mode) goto use; {} use: code = 1;", first_store)));
      install(warm, initial);
      check(before && native(warm) == before && inspect(warm, initial, false),
            "repair restores the initial converted argument and object after rejected edits");
    }
  }
}

// #4043. N3096 §§6.3.2.1 and 6.5.2.2–3. Adapt 9e0e61957 and
// 64bcb0d08 to the shared direct and indirect call checks.
void pointer_member_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-member-argument/dispatch.c";
  constexpr auto header = "/c23-member-argument/layout.h";
  constexpr std::string_view prefix = "typedef int (*Visit)(void *, int, const void *);\nstruct VisitRecord {\n  int marker;\n";
  const std::string layout = std::string(prefix) + "  Visit visit;\n  void *context;\n  void *const alternate;\n};\n";
  const std::string reordered = std::string(prefix) + "  void *const alternate;\n  Visit visit;\n  void *context;\n};\n";
  const auto program = [](std::string_view call, std::string_view receiver = "const struct VisitRecord *table") {
    return std::format("#include \"layout.h\"\nint deliver(void *, int, const void *);\n"
                       "int dispatch({}, int code) {{ return {}; }}\n", receiver, call);
  };
  const auto put_layout = [&](pl::Session& session, const std::string& definition) {
    session.db().set<pp::FileContent>(pp::path_id(header), definition);
  };
  struct Field {
    std::string_view name;
    ast::u32 original, reordered;
  };
  constexpr Field context{"context", 2, 3};
  constexpr Field alternate{"alternate", 3, 1};
  const auto inspect = [&](pl::Session& session, std::string_view text, std::string_view records, bool direct, bool edited) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("dispatch"), &pl::Entity::name);
    if (entity == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto returned = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::Call>(returned.id)) return false;
    const auto call = tree.get<ast::Call>(returned.id);
    const auto args = tree.children(call.args);
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto const_pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, ast::Cv::const_));
    if (args.size() != 3 || call.info.type != ast::builtin(in, ast::Builtin::int_) ||
        direct != (call.function != ast::EntityId::none)) return false;
    const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto opcode = direct ? ir::Op::call : ir::Op::call_ind;
    if (std::ranges::count(body.nodes, opcode, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, direct ? ir::Op::call_ind : ir::Op::call, &ir::Node::op) != 0 ||
        std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != (direct ? 2 : 3)) return false;
    const auto invoked = std::ranges::find(body.nodes, opcode, &ir::Node::op);
    const auto inputs = body.operands_of(ir::NodeId(static_cast<ast::u32>(invoked - body.nodes.begin())));
    const auto first_input = direct ? 1u : 2u;
    if (inputs.size() != first_input + args.size()) return false;

    const auto check_field = [&](std::size_t index, Field field, bool qualifier) {
      const auto ordinal = edited ? field.reordered : field.original;
      auto value = args[index].id;
      if (qualifier) {
        if (!tree.is<ast::ImplicitConversion>(value)) return false;
        const auto conversion = tree.get<ast::ImplicitConversion>(value);
        if (conversion.conversion != ast::ConversionKind::qualification ||
            in.canonical(conversion.info.type) != const_pointer || conversion.operand.at != 0) return false;
        value = conversion.operand.id;
      }
      if (!tree.is<ast::ImplicitConversion>(value)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(value);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != pointer ||
          read.operand.at != 0 || !tree.is<ast::Member>(read.operand.id)) return false;
      const auto member = tree.get<ast::Member>(read.operand.id);
      if (!member.arrow || member.reference || member.field != ordinal || member.member == ast::EntityId::none ||
          member.info.category != ast::ValueCategory::lvalue ||
          in.canonical(member.info.type) != ast::with_cv(pointer, ast::Cv::const_)) return false;
      const auto written = text.find(std::format("table->{}", field.name));
      const auto use = written + std::string_view("table->").size();
      const auto location = fn->body_offset + stmts.front().at + returned.at + args[index].at;
      const auto width = tree.width(args[index].id);
      if (width != 3 || session.byte_offset(tu, {fn->item, location}) != written ||
          session.byte_offset(tu, {fn->item, location + width - 1}) != use) return false;
      const auto destination = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      if (!destination || destination->path != header || destination->offset != records.find(std::format("{};", field.name)))
        return false;

      auto source = ir::NodeId(body.value(inputs[first_input + index]).def);
      if (body.node(source).op == ir::Op::ptr_cast) source = ir::NodeId(body.value(body.operands_of(source).front()).def);
      const auto operands = body.operands_of(source);
      if (body.node(source).op != ir::Op::load || operands.size() != 2 ||
          (body.node(source).flags & ir::bit(ir::Flag::volatile_)) != 0) return false;
      const auto address = ir::NodeId(body.value(operands[1]).def);
      if (body.node(address).op != ir::Op::ptr_member) return false;
      const auto path = body.imms_of(address);
      return path.size() == 3 && path[1] == 1 && path[2] == ir::encode({ir::Step::field, ordinal});
    };
    return check_field(0, direct ? alternate : context, false) && check_field(2, direct ? context : alternate, true);
  };

  const auto indirect = program("table->visit(table->context, code, table->alternate)");
  const auto direct = program("deliver(table->alternate, code, table->context)");
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& s, const std::string& text) {
        s.set_source(tu, file, text, "dispatch.o", {}, config);
      };
      for (const bool named : {false, true}) {
        const auto& text = named ? direct : indirect;
        pl::Session warm;
        put_layout(warm, layout);
        install(warm, text);
        const auto before = warm.get<pl::Tu>({tu}).object;
        check(before && inspect(warm, text, layout, named, false),
              "a pointer member argument keeps its typed read, call operand, written span and field definition");
        put_layout(warm, reordered);
        pl::Session cold;
        put_layout(cold, reordered);
        install(cold, text);
        const auto after = warm.get<pl::Tu>({tu}).object;
        check(before && after && after != before && after == cold.get<pl::Tu>({tu}).object &&
              inspect(warm, text, reordered, named, true) && inspect(cold, text, reordered, named, true),
              "reordering the header moves both argument fields and updates resident and cold native code together");

        const auto rejects = [&](const std::string& body, std::string_view marker, std::string_view message,
                                 bool note = false) {
          install(warm, body);
          const auto& front = warm.get<pl::TuFront>(tu);
          check(front.has_errors() && front.messages.size() == 1 && !warm.get<pl::Tu>({tu}).object &&
                front.messages.front().offset == body.rfind(marker) && front.messages.front().text == message &&
                (!note || (front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
                           front.messages.front().notes.front().source->file == header)), body);
        };
        const auto first_context = named ? program("deliver(table->context, code, table->alternate)") : indirect;
        auto volatile_field = layout;
        volatile_field.replace(volatile_field.find("*context;"), 1, "*volatile ");
        put_layout(warm, volatile_field);
        rejects(first_context, "context", "C argument requires a supported nonvolatile pointer field", true);
        auto const_field = layout;
        const_field.insert(const_field.find("void *context;"), "const ");
        put_layout(warm, const_field);
        rejects(first_context, "context", "C context argument discards pointed-to qualifiers", true);
        put_layout(warm, layout);
        if (!named) {
          rejects(program("table->visit(table->missing, code, table->alternate)"), "missing", "no such C record member");
          rejects(program("table->visit(nullptr, code, table->alternate)"), "nullptr",
                  "invalid or unsupported C function call");
        } else {
          install(warm, program("deliver(nullptr, code, table->alternate)"));
          check(warm.get<pl::Tu>({tu}).object.has_value(), "direct calls still accept a null pointer constant");
        }

        put_layout(warm, layout);
        install(warm, text);
        check(before && warm.get<pl::Tu>({tu}).object == before && inspect(warm, text, layout, named, false),
              "repair restores the argument field sites, typed reads, and target object");
      }
    }
  }
}

// #4720. N3096 §§6.5.2.3, 6.5.6 and 6.5.16.2.
void integer_pointer_member_steps() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/pointer-step/use.c";
  constexpr auto header = "/pointer-step/cursor.h";
  const std::string first = "struct Cursor { const unsigned char *source; int *target; };\n";
  const std::string moved = "struct Cursor { int *target; const unsigned char *source; };\n";
  const std::string include = "#include \"cursor.h\"\n";
  const auto root = include +
      "int advance(struct Cursor *p, int n) { p->source += n++; p->target -= n; return n; }";
  const auto frozen = include + "void f(const struct Cursor *p, int n) { p->target -= n; }";
  const auto wrong = include + "void f(struct Cursor *p, int *n) { p->target += n; }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto byte = ast::builtin(in, ast::Builtin::unsigned_char, ast::Cv::const_);
    const std::array types{ast::pointer_to(in, byte), ast::pointer_to(in, integer)};
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 3) return false;
    const pl::FnKey key{tu, fn.entity};
    const auto& generated = s.get<pl::FunctionIr>(key);
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::ptr_member) != 2 || count(ir::Op::ptr_add) != 2 ||
        count(ir::Op::neg) != 1 || count(ir::Op::add) != 1) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto ordinal = layout == moved ? 1u - i : i;
      if (!cpp) {
        if (!tree.is<ast::ExprStmt>(stmts[i].id)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmts[i].id).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
          return false;
        const auto step = tree.get<ast::ScalarAssign>(discard.operand.id);
        if (step.op != (i ? ast::AssignOp::sub : ast::AssignOp::add) || step.info.type != types[i] ||
            step.info.category != ast::ValueCategory::prvalue || step.computation != types[i] ||
            !tree.is<ast::Member>(step.lhs.id)) return false;
        const auto member = tree.get<ast::Member>(step.lhs.id);
        if (!member.arrow || member.info.category != ast::ValueCategory::lvalue ||
            member.info.type != types[i] || member.field != ordinal) return false;
        if (!i && (!tree.is<ast::Unary>(step.rhs.id) ||
                   tree.get<ast::Unary>(step.rhs.id).op != ast::UnaryOp::post_inc)) return false;
        const auto name = i ? "target" : "source";
        const auto use = root.find(name);
        const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
        const auto at = fn.body_offset + stmts[i].at + expr.at + discard.operand.at;
        if (!site || site->path != header || site->offset != layout.find(name) ||
            s.byte_offset(tu, {fn.item, at + step.lhs.at + 2}) != use ||
            s.byte_offset(tu, {fn.item, at + step.rhs.at}) != root.find(i ? "n;" : "n++", use)) return false;
      }

      std::optional<ir::ValueId> address, old;
      unsigned writes = 0;
      for (auto node : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(node).op;
        const auto inputs = graph.operands_of(node);
        if (op == ir::Op::ptr_member) {
          const auto path = graph.imms_of(node);
          if (path.size() == 3 && path.back() == ir::encode({ir::Step::field, ordinal}))
            address = graph.results_of(node).front();
        }
        if (!address || (op != ir::Op::load && op != ir::Op::store) || inputs[1] != *address) continue;
        if (graph.node(node).flags & ir::bit(ir::Flag::volatile_)) return false;
        if (op == ir::Op::load) {
          if (old) return false;
          old = graph.results_of(node).back();
          if (graph.value(*old).type != ir::Ty::of(types[i])) return false;
          continue;
        }
        const auto value = graph.value(inputs.back());
        if (!old || value.param || value.type != ir::Ty::of(types[i])) return false;
        const auto advance = ir::NodeId(value.def);
        const auto args = graph.operands_of(advance);
        if (graph.node(advance).op != ir::Op::ptr_add || args.size() != 2 || args.front() != *old ||
            graph.value(args.back()).param) return false;
        const auto delta = ir::NodeId(graph.value(args.back()).def);
        if ((graph.node(delta).op == ir::Op::neg) != (i == 1)) return false;
        ++writes;
      }
      if (writes != 1) return false;
    }
    const auto& lowered = s.get<pl::Lower>(key);
    if (!lowered.body) return false;
    const auto& native = lowered.body->f;
    unsigned scaled = 0;
    for (ast::u32 n = 0; n < native.nodes.size(); ++n) {
      if (native.nodes[n].op != l2::Op::mul) continue;
      for (auto operand : native.operands_of(ir::NodeId(n))) {
        const auto value = native.value(operand);
        if (value.param || native.nodes[value.def].op != l2::Op::const_) continue;
        const auto imms = native.imms_of(ir::NodeId(value.def));
        if (!imms.empty() && imms.front() == 4) ++scaled;
      }
    }
    return scaled == 1;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (error.empty()) check(object(*s) && inspect(*s, layout, false), layout);
          else check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                     front.messages.front().offset == text.find(error), text);
        }
        check(object(warm) == object(cold), "pointer member updates agree cold and resident");
      };
      verify(root, first);
      const auto before = object(warm);
      verify(root, moved);
      check(before && before != object(warm), "reordering the header moves both pointer stores");
      verify(frozen, first, "target");
      verify(wrong, first, "+=");
      verify(root, "struct Cursor { const unsigned char *const source; int *target; };", "source");
      verify(root, "struct Cursor { const unsigned char *volatile source; int *target; };", "source");
      if (mode == ast::Compatibility::spec)
        verify(root, "struct Cursor { void *source; int *target; };", "source");
      verify(root, first);
      check(before && object(warm) == before, "repair restores both pointer updates and their strides");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first);
      cpp.set_source(tu, "/pointer-step/use.cpp", root, "use.o", {}, config);
      check(object(cpp) && inspect(cpp, first, true), "C++ uses the same byte and int pointer strides");
    }
  }
}

// #4715. N3096 §§6.3.2.1, 6.3.2.3, 6.5.2.2–3 and 6.5.16.1.
void integer_pointer_field_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/pointer-fields/use.c";
  constexpr auto header = "/pointer-fields/io.h";
  const std::string first = "struct IO { const unsigned char *bytes; unsigned char *output; };\n";
  const std::string moved = "struct IO { unsigned char *const output; const unsigned char *bytes; };\n";
  const std::string contracts =
      "void send(const void *, void *);\nint copy_bytes(const void *, void *);\n"
      "typedef enum { Failed = -1, Done = 1 } Status;\nStatus convert(const void *, void *);\n";
  const std::string include = "#include \"io.h\"\n";
  const auto single = include + "void emit(const struct IO *p) { send(p->bytes, p->output); }\n";
  const auto root = single +
      "int copy(const struct IO *p) { return copy_bytes(p->bytes, p->output); }\n"
      "int run(const struct IO *p) { Status s; s = convert(p->bytes, p->output); return s; }\n";
  const auto effect = include + "int run(const struct IO *p, int i) { return step(p->bytes, p->output, i++); }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 3) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    constexpr std::array names{"send", "copy_bytes", "convert"};
    for (unsigned i = 0; i < 3; ++i) {
      const auto& fn = unit.functions[i];
      const auto callee = std::ranges::find(unit.entities, std::string_view(names[i]), &pl::Entity::name);
      if (callee == unit.entities.end() || !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != (i == 2 ? 3u : 1u)) return false;
      const auto stmt = stmts[i == 2 ? 1 : 0];
      if (i == 1 ? !tree.is<ast::Return>(stmt.id) : !tree.is<ast::ExprStmt>(stmt.id)) return false;
      auto expr = i == 1 ? tree.get<ast::Return>(stmt.id).value : tree.get<ast::ExprStmt>(stmt.id).expr;
      auto base = fn.body_offset + stmt.at + expr.at;
      if (i == 2) {
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto assignment = tree.get<ast::ImplicitConversion>(expr.id).operand;
        if (!tree.is<ast::ScalarAssign>(assignment.id)) return false;
        expr = tree.get<ast::ScalarAssign>(assignment.id).rhs;
        base += assignment.at + expr.at;
      }
      if (!tree.is<ast::Call>(expr.id)) return false;
      const auto call = tree.get<ast::Call>(expr.id);
      const auto args = tree.children(call.args);
      const auto result = in.canonical(call.info.type);
      if (call.function != callee->id || args.size() != 2 ||
          (i == 2 ? !in.types.is<ast::TEnum>(result) :
                    result != ast::builtin(in, i ? ast::Builtin::int_ : ast::Builtin::void_))) return false;

      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
      if (count(ir::Op::call) != 1 || count(ir::Op::ptr_member) != 2 || count(ir::Op::load) != (i == 2 ? 5 : 4))
        return false;
      const auto node = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
      const auto inputs = graph.operands_of(node);
      const auto outputs = graph.results_of(node);
      if (inputs.size() != 3 || outputs.size() != (i ? 2u : 1u) || graph.imms_of(node).empty() ||
          graph.imms_of(node).front() != std::to_underlying(callee->id) ||
          (i && graph.value(outputs.back()).type != ir::Ty::of(result))) return false;
      for (unsigned j = 0; j < 2; ++j) {
        const auto cv = j ? ast::Cv::none : ast::Cv::const_;
        const auto source = ast::pointer_to(in, ast::builtin(in, ast::Builtin::unsigned_char, cv));
        const auto formal = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, cv));
        const auto ordinal = layout == moved ? 1 - j : j;
        if (!tree.is<ast::ImplicitConversion>(args[j].id)) return false;
        const auto cast = tree.get<ast::ImplicitConversion>(args[j].id);
        if (cast.conversion != ast::ConversionKind::pointer || cast.info.type != formal ||
            !tree.is<ast::ImplicitConversion>(cast.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != source ||
            !tree.is<ast::Member>(read.operand.id)) return false;
        const auto member = tree.get<ast::Member>(read.operand.id);
        if (!member.arrow || member.field != ordinal || member.info.type != ast::with_cv(source, ast::Cv::const_))
          return false;
        const auto name = j ? "output" : "bytes";
        const auto use = root.find(name, root.find('(', root.find(names[i])));
        const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
        if (!site || site->path != header || site->offset != layout.find(name) ||
            s.byte_offset(tu, {fn.item, base + args[j].at + 2}) != use) return false;
        const auto arg = graph.value(inputs[j + 1]);
        if (arg.param || arg.type != ir::Ty::of(formal) || graph.node(ir::NodeId(arg.def)).op != ir::Op::ptr_cast)
          return false;
        const auto pointer = graph.value(graph.operands_of(ir::NodeId(arg.def)).front());
        if (pointer.param || pointer.type != ir::Ty::of(source)) return false;
        const auto load = ir::NodeId(pointer.def);
        if (graph.node(load).op != ir::Op::load || (graph.node(load).flags & ir::bit(ir::Flag::volatile_))) return false;
        const auto address = ir::NodeId(graph.value(graph.operands_of(load).back()).def);
        const auto path = graph.imms_of(address);
        if (graph.node(address).op != ir::Op::ptr_member || path.size() != 3 ||
            path.back() != ir::encode({ir::Step::field, ordinal})) return false;
      }
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, const std::string& declarations,
                              std::string_view error = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout + declarations);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty())
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.find(error), text);
          else if (text == root)
            check(object(*s) && inspect(*s, layout), layout);
          else
            check(object(*s).has_value(), text);
        }
        check(object(warm) == object(fresh), "direct calls using pointer fields agree cold and resident");
      };
      verify(root, first, contracts);
      const auto before = object(warm);
      verify(root, moved, contracts);
      check(before && before != object(warm), "moving the two pointer fields changes the loaded addresses");
      verify(single, first, "void send(const unsigned char *, unsigned char *);");
      verify(single, first, "void send(const unsigned char *, const unsigned char *);");
      verify(effect, first, "int step(const void *, void *, int);");
      const auto sequenced = [&] {
        const auto& unit = warm.get<pl::TuUnit>(tu);
        if (unit.functions.size() != 1) return false;
        const auto& fn = unit.functions.front();
        const auto& tree = warm.interners().ast;
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id) ||
            !tree.is<ast::UnsequencedCall>(tree.get<ast::Return>(stmts.front().id).value.id)) return false;
        const auto& ir_fn = warm.get<pl::FunctionIr>({tu, fn.entity});
        return ir_fn.body && ir::verify(*ir_fn.body) &&
            std::ranges::count(ir_fn.body->nodes, ir::Op::add, &ir::Node::op) == 1;
      };
      check(sequenced(), "the two pointer reads preserve the unsequenced sibling increment");
      verify(single, first, "void send(void *, void *);", "p->bytes");
      verify(single, first, "void send(const void *, int *);", "p->output");
      verify(single, "struct IO { const unsigned char *bytes; unsigned char *volatile output; };", contracts, "output");
      verify(single, "struct IO { const unsigned char *other; unsigned char *output; };", contracts, "bytes");
      verify(root, first, contracts);
      check(before && object(warm) == before, "repair restores all three result types and pointer conversions");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first + contracts);
      cpp.set_source(tu, "/pointer-fields/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ accepts the same pointed-to qualifications");
    }
  }
}

// #4663. N3096 §§6.5.2.2, 6.5.16.1 and 6.8.6.4.
// Change the callback width and the ABI of the record independently.
void wide_record_callbacks() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/score/use.c";
  constexpr auto header = "/score/types.h";
  const std::string root = "#include \"types.h\"\n"
      "Score apply(struct Block b, int i, Score seed, Visitor cb) { return cb(b, i++, seed); }\n";
  const auto types = [](const char* score, unsigned lanes, const char* tail) {
    return std::format("typedef {} Score; struct Block {{ int lane[{}]; }};\n"
                       "typedef Score (*Visitor)(struct Block, int, {});\n", score, lanes, tail);
  };
  const auto initial = types("int", 2, "Score");
  const auto wide = types("long long", 2, "Score");
  const auto large = types("long long", 6, "Score");
  const auto missing = types("long long", 6, "Score, int");
  const auto inspect = [](pl::Session& s, bool widened) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    const auto& nodes = graph.nodes;
    const auto count = [&](ir::Op op) { return std::ranges::count(nodes, op, &ir::Node::op); };
    if (graph.byval_params != 1 || count(ir::Op::call_ind) != 1 || count(ir::Op::add) != 1 ||
        count(ir::Op::copy) != 1) return false;
    const auto copy = std::ranges::find(nodes, ir::Op::copy, &ir::Node::op);
    const auto call = std::ranges::find(nodes, ir::Op::call_ind, &ir::Node::op);
    if (copy >= call) return false;
    const auto id = ir::NodeId(call - nodes.begin());
    const auto operands = graph.operands_of(ir::NodeId(copy - nodes.begin()));
    const auto inputs = graph.operands_of(id);
    const auto results = graph.results_of(id);
    const auto index = ir::Ty::of(ast::builtin(s.interners(), ast::Builtin::int_));
    const auto score = widened ? ir::Ty::of(ast::builtin(s.interners(), ast::Builtin::long_long)) : index;
    return inputs.size() == 5 && results.size() == 2 && operands.size() >= 3 &&
           operands[1] != operands[2] && inputs[2] == operands[1] && graph.value(inputs[3]).type == index &&
           graph.value(inputs[4]).type == score && graph.value(results[1]).type == score;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&initial, &wide, &large, &missing, &large, &wide, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.rfind(");"), "an added formal identifies the closing parenthesis");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout != &initial),
                  "one copy and index update feed the indirect call with matching score argument and result");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "score edits, record layout changes and signature repair match a cold compile");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/score/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), large);
      check(cpp.get<pl::Tu>({tu}).object && inspect(cpp, true), "C++ passes the same record copy and wide score");
    }
  }
}

// #4585. N3096 §§6.2.1, 6.3.2.1, 6.5.2.2 and 6.9.1.
// The local callback must hide the incompatible file-scope function.
void callback_parameter_calls() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/callbacks/method.h";
  constexpr auto file = "/callbacks/use.c";
  const std::string root = "#include \"method.h\"\n"
      "int pick(int, int);\n"
      "int apply(Method const pick, int n) { return pick(n); }\n"
      "int invoke(void) { return apply(bump, 9); }\n";
  const std::string initial = "typedef int (*Method)(int); int bump(int);\n";
  const std::string pair = "typedef int (*Method)(int, int); int bump(int, int);\n";
  const std::string mismatch = "typedef int (*Method)(int); int bump(int, int);\n";
  const auto inspect = [&](pl::Session& s, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto bump = std::ranges::find(unit.entities, std::string_view("bump"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 2 || bump == unit.entities.end()) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 2) return false;
    const auto slot = in.canonical(slots[0].type);
    const auto pointer = ast::without_cv(slot);
    if (ast::cv_of(slot) != ast::Cv::const_ || !ast::is_pointer(in, pointer) ||
        !in.types.is<ast::TFunction>(ast::pointee_of(in, pointer))) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!cpp) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
        const auto result = tree.get<ast::Return>(stmts.front().id).value;
        if (!tree.is<ast::Call>(result.id)) return false;
        const auto call = tree.get<ast::Call>(result.id);
        const auto args = tree.children(call.args);
        if (call.info.type != integer || args.size() != i + 1 ||
            (call.function == ast::EntityId::none) != (i == 0)) return false;
        const auto value = i ? args.front() : call.callee;
        const auto at = fn.body_offset + stmts.front().at + result.at + value.at;
        if (!tree.is<ast::ImplicitConversion>(value.id) ||
            s.byte_offset(tu, {fn.item, at}) != root.find(i ? "bump" : "pick(n)")) return false;
        const auto convert = tree.get<ast::ImplicitConversion>(value.id);
        if (in.canonical(convert.info.type) != pointer) return false;
        if (i == 0) {
          if (convert.conversion != ast::ConversionKind::lvalue_to_rvalue ||
              !tree.is<ast::LocalRef>(convert.operand.id) || tree.get<ast::LocalRef>(convert.operand.id).local != 0)
            return false;
        } else if (convert.conversion != ast::ConversionKind::function_to_pointer ||
                   !tree.is<ast::DeclRef>(convert.operand.id) || tree.get<ast::DeclRef>(convert.operand.id).entity != bump->id)
          return false;
      }
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::call_ind, &ir::Node::op) != (i ? 0 : 1) ||
          std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != (i ? 1 : 0)) return false;
      for (auto n : graph.nodes_of(ir::BlockId{0})) {
        const auto op = graph.node(n).op;
        if (op != ir::Op::call && op != ir::Op::call_ind) continue;
        const auto inputs = graph.operands_of(n);
        if (inputs.size() != 3 || graph.value(inputs[2]).type != ir::Ty::of(integer)) return false;
        const auto handler = graph.value(inputs[1]);
        if (handler.param || handler.type != ir::Ty::of(pointer) ||
            graph.node(ir::NodeId(handler.def)).op != (i ? ir::Op::func_addr : ir::Op::load)) return false;
      }
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&initial, &pair, &mismatch, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &initial)
            check(!front.has_errors() && native.object && inspect(*s, false),
                  "the formal hides pick, while bump decays to the callback argument");
          else
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == (layout == &pair ? root.find(");", root.find("pick(n)")) : root.find("bump")),
                  "callback arity and argument mismatch retain their distinct call sites");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "callback declaration changes and repair agree with cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/callbacks/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), initial);
      check(inspect(cpp, true), "C++ lowers the same parameter call and function decay");
    }
  }
  pl::Session s;
  // #4642. N3096 §6.5.2.2. Even one argument is unsequenced
  // relative to the read of the indirect designator.
  for (auto [expr, op] : std::array{std::pair{"i++", ast::UnaryOp::post_inc}, std::pair{"++i", ast::UnaryOp::pre_inc},
                                    std::pair{"i--", ast::UnaryOp::post_dec}, std::pair{"--i", ast::UnaryOp::pre_dec}}) {
    const auto text = initial + std::format("int f(Method cb) {{ int i = 2; return cb({}); }}", expr);
    source(s, file, text);
    const auto inspect_update = [&] {
      const auto& unit = s.get<pl::TuUnit>(tu);
      if (unit.front_failed || unit.functions.size() != 1) return false;
      const auto& tree = s.interners().ast;
      const auto root_id = unit.functions.front().body.tree;
      if (!tree.is<ast::Compound>(root_id)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(root_id).stmts);
      if (stmts.size() != 2 || !tree.is<ast::Return>(stmts.back().id)) return false;
      const auto result = tree.get<ast::Return>(stmts.back().id).value;
      if (!tree.is<ast::UnsequencedCall>(result.id)) return false;
      const auto args = tree.children(tree.get<ast::UnsequencedCall>(result.id).args);
      if (args.size() != 1 || !tree.is<ast::Unary>(args.front().id)) return false;
      const auto update = tree.get<ast::Unary>(args.front().id);
      return update.op == op && tree.is<ast::LocalRef>(update.operand.id) &&
             tree.get<ast::LocalRef>(update.operand.id).local == 1;
    };
    check(s.get<pl::Tu>({tu}).object && inspect_update(), text);
  }
  for (auto tail : {"int f(Method volatile cb) { return cb(1); }",
                    "int f(Method cb) { volatile int i = 1; return cb(i++); }",
                    "int f(Method cb) { const int i = 1; return cb(--i); }",
                    "int f(Method cb) { int bump = 7; return f(bump); }",
                    "int f(Method cb) { return cb(1, 2); }"}) {
    source(s, file, initial + tail);
    check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object, tail);
  }
}

// #4603. N3096 §§6.5.2.1–2, 6.5.3.2, 6.5.6 and 6.5.13.
// Element addresses passed to callbacks do not read the selected objects.
void callback_element_addresses() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  constexpr auto file = "/compare/dispatch.c";
  constexpr auto header = "/compare/rules.h";
  const std::string root = "#include \"rules.h\"\n"
      "int pair(Before before, const struct Row *rows, int i) { int j = i;\n"
      "  return before(&rows[j + 1], &rows[j - 1]); }\n"
      "int guarded(struct Rules *rules, const struct Row *rows, int j) {\n"
      "  return j > 0 && rules->before(&rows[j], &rows[j - 1]); }\n";
  const std::string row = "struct Row { int key; int tag; };\n";
  const std::string rules = "typedef int (*Before)(const struct Row *, const struct Row *);\n"
                            "struct Rules { Before before; };\n";
  const auto first = row + rules;
  const auto wide = "struct Row { int key; int tag; int extra; };\n" + rules;
  const auto opaque = "struct Row;\n" + rules;
  const auto lost = row + "typedef int (*Before)(const struct Row *, struct Row *);\n"
                          "struct Rules { Before before; };\n";
  const auto wrong = row + "struct Other { int key; int tag; };\n"
                           "typedef int (*Before)(const struct Row *, const struct Other *);\n"
                           "struct Rules { Before before; };\n";
  const auto inspect = [&](pl::Session& s, unsigned stride, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto locals = in.seqs.elements(fn.body.locals);
      if (locals.size() < 3) return false;
      const auto pointer = in.canonical(locals[1].type);
      const auto element = ast::pointee_of(in, pointer);
      if (!in.types.is<ast::TClass>(element) || ast::cv_of(element) != ast::Cv::const_) return false;
      if (!cpp && !i) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.size() != 2 || !tree.is<ast::Return>(stmts.back().id)) return false;
        const auto value = tree.get<ast::Return>(stmts.back().id).value;
        if (!tree.is<ast::Call>(value.id)) return false;
        const auto call = tree.get<ast::Call>(value.id);
        const auto args = tree.children(call.args);
        if (call.function != ast::EntityId::none || args.size() != 2) return false;
        for (unsigned n = 0; n < 2; ++n) {
          const auto at = fn.body_offset + stmts.back().at + value.at + args[n].at;
          if (s.byte_offset(tu, {fn.item, at}) != root.find(n ? "&rows[j -" : "&rows[j +") ||
              !tree.is<ast::Unary>(args[n].id)) return false;
          const auto address = tree.get<ast::Unary>(args[n].id);
          if (address.op != ast::UnaryOp::address_of || address.info.type != pointer ||
              !tree.is<ast::Unary>(address.operand.id)) return false;
          const auto selected = tree.get<ast::Unary>(address.operand.id);
          if (selected.op != ast::UnaryOp::deref || selected.info.type != element ||
              !tree.is<ast::Binary>(selected.operand.id)) return false;
          const auto add = tree.get<ast::Binary>(selected.operand.id);
          if (add.op != ast::BinaryOp::add || add.info.type != pointer || !tree.is<ast::Binary>(add.rhs.id) ||
              tree.get<ast::Binary>(add.rhs.id).op != (n ? ast::BinaryOp::sub : ast::BinaryOp::add)) return false;
        }
      }
      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != 2 ||
          std::ranges::count(graph.nodes, ir::Op::call_ind, &ir::Node::op) != 1) return false;
      ir::BlockId block{0};
      if (i) {
        const auto branch = graph.terminator(block);
        if (graph.node(branch).op != ir::Op::cond_br || graph.succs_of(branch).size() != 2) return false;
        block = graph.succs_of(branch)[0].target;
      }
      unsigned addresses = 0, calls = 0;
      for (auto n : graph.nodes_of(block)) {
        const auto op = graph.node(n).op;
        if (op == ir::Op::ptr_add) ++addresses;
        if (op == ir::Op::load) {
          const auto input = graph.value(graph.operands_of(n)[1]);
          if (!input.param && graph.node(ir::NodeId(input.def)).op == ir::Op::ptr_add) return false;
        }
        if (op != ir::Op::call_ind) continue;
        const auto inputs = graph.operands_of(n);
        if (inputs.size() != 4 || inputs[2] == inputs[3]) return false;
        for (auto arg : {inputs[2], inputs[3]}) {
          const auto input = graph.value(arg);
          if (input.param || input.type != ir::Ty::of(pointer) ||
              graph.node(ir::NodeId(input.def)).op != ir::Op::ptr_add) return false;
        }
        ++calls;
      }
      if (addresses != 2 || calls != 1) return false;
      const auto& lowered = s.get<pl::Lower>(key);
      if (!lowered.body) return false;
      const auto& body = lowered.body->f;
      bool scaled = false;
      for (ast::u32 n = 0; n < body.nodes.size(); ++n) {
        if (body.nodes[n].op != l2::Op::mul) continue;
        for (auto arg : body.operands_of(ir::NodeId(n))) {
          const auto v = body.value(arg);
          if (v.param || body.nodes[v.def].op != l2::Op::const_) continue;
          const auto imms = body.imms_of(ir::NodeId(v.def));
          if (!imms.empty() && imms.front() == stride) scaled = true;
        }
      }
      if (!scaled) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "dispatch.o", {}, config);
      for (auto text : {&first, &wide, &lost, &wrong, &opaque, &wide, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "dispatch.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &first || text == &wide)
            check(!front.has_errors() && native.object && inspect(*s, text == &first ? 8 : 12, false),
                  "indirect calls receive typed element addresses only on the evaluated path");
          else
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find(text == &opaque ? "[" : "&rows[j -"),
                  "incomplete element or incompatible callback argument at its source operand");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "callback address layout and signature edits recover identically to cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/compare/dispatch.cpp", root, "dispatch.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), wide);
      check(inspect(cpp, 12, true), "C++ also guards address calculation and uses the current element stride");
    }
  }
  pl::Session s;
  const auto prefix = first + "int f(Before before, struct Row *p) { ";
  source(s, file, prefix + "return before(&p[0], &p[2 + 1]); }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "add const and permit the one-past address for three rows");
  const auto rejected_at = [&](const std::string& text, const char* anchor) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(anchor), text);
  };
  rejected_at(prefix + "int i = 1; return before(&p[0], &p[i++]); }", "[");
  rejected_at(prefix + "int i; return before(&p[0], &p[i]); }", "[");
  // Volatile locals and parameters are currently rejected at their declarations,
  // before the subscript is checked.
  rejected_at(prefix + "volatile int i = 1; return before(&p[0], &p[i]); }", "volatile");
  rejected_at(first + "int f(Before before, struct Row *p, volatile int i) { "
                      "return before(&p[0], &p[i]); }", "volatile");
}

// #4568. N3096 §§6.5.2.2, 6.5.2.3 and 6.5.9. Each call can change
// the handler through its first argument, so the next call must reload it.
void automatic_callback_dispatch() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/dispatch/meter.h";
  constexpr auto file = "/dispatch/run.c";
  const std::string root = "#include \"meter.h\"\n"
      "int run(int i) { struct Meter m = {START}; int stream[] = {7, 19};\n"
      "  if (m.step(&m, stream[i]) != 1) return 7;\n"
      "  if (m.step != idle) return 8;\n"
      "  return m.step(&m, stream[i]) + 3; }\n";
  const std::string prefix = "struct Meter; typedef int (*Handler)(struct Meter *, int); int idle(struct Meter *, int);\n";
  const std::string first = prefix + "struct Meter { Handler step; int count; };\n#define START idle, 0\n";
  const std::string moved = prefix + "struct Meter { int count; Handler step; };\n#define START 0, idle\n";
  const std::string wrong = "struct Meter; typedef int (*Handler)(struct Meter *, unsigned int); "
                            "int idle(struct Meter *, unsigned int);\n"
                            "struct Meter { int count; Handler step; };\n#define START 0, idle\n";
  const auto inspect = [](pl::Session& s, unsigned ordinal) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 3 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.empty() || !tree.is<ast::Return>(stmts.back().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::Binary>(result.id)) return false;
    const auto sum = tree.get<ast::Binary>(result.id);
    if (sum.op != ast::BinaryOp::add || !tree.is<ast::Call>(sum.lhs.id)) return false;
    const auto call = tree.get<ast::Call>(sum.lhs.id);
    const auto args = tree.children(call.args);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto receiver = ast::pointer_to(in, locals[1].type);
    if (call.function != ast::EntityId::none || call.info.type != integer || args.size() != 2 ||
        !tree.is<ast::ImplicitConversion>(call.callee.id) || !tree.is<ast::Unary>(args[0].id) ||
        !tree.is<ast::ImplicitConversion>(args[1].id)) return false;
    const auto callee = tree.get<ast::ImplicitConversion>(call.callee.id);
    if (callee.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Member>(callee.operand.id)) return false;
    const auto field = tree.get<ast::Member>(callee.operand.id);
    const auto address = tree.get<ast::Unary>(args[0].id);
    const auto input = tree.get<ast::ImplicitConversion>(args[1].id);
    if (field.arrow || field.field != ordinal || field.info.category != ast::ValueCategory::lvalue ||
        !tree.is<ast::LocalRef>(field.object.id) || tree.get<ast::LocalRef>(field.object.id).local != 1 ||
        address.op != ast::UnaryOp::address_of || in.canonical(address.info.type) != receiver ||
        !tree.is<ast::LocalRef>(address.operand.id) || tree.get<ast::LocalRef>(address.operand.id).local != 1 ||
        input.conversion != ast::ConversionKind::lvalue_to_rvalue || input.info.type != integer ||
        !tree.is<ast::Unary>(input.operand.id) || tree.get<ast::Unary>(input.operand.id).op != ast::UnaryOp::deref)
      return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    std::vector<ir::ValueId> handlers;
    for (ast::u32 i = 0; i < graph.nodes.size(); ++i) {
      if (graph.nodes[i].op != ir::Op::call_ind) continue;
      const auto inputs = graph.operands_of(ir::NodeId(i));
      if (inputs.size() != 4 || graph.value(inputs[1]).param || graph.value(inputs[2]).type != ir::Ty::of(receiver) ||
          graph.value(inputs[3]).type != ir::Ty::of(integer)) return false;
      const auto load = ir::NodeId(graph.value(inputs[1]).def);
      if (graph.node(load).op != ir::Op::load) return false;
      const auto slot = graph.value(graph.operands_of(load)[1]);
      if (slot.param) return false;
      const auto member = ir::NodeId(slot.def);
      const auto path = graph.imms_of(member);
      if (graph.node(member).op != ir::Op::ptr_member || graph.operands_of(member).front() != inputs[2] ||
          path.size() != 3 || path[2] != ir::encode({ir::Step::field, ordinal})) return false;
      handlers.push_back(inputs[1]);
    }
    return handlers.size() == 2 && handlers[0] != handlers[1];
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      warm.set_source(tu, file, root, "run.o", {}, config);
      for (auto layout : {&first, &moved, &wrong, &moved, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "run.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &wrong)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("step"), "unsupported signature at the first callback call");
          else
            check(!front.has_errors() && native.object && inspect(*s, layout == &moved ? 1 : 0),
                  "each dot call reloads the current callback from the same object passed by address");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "callback signature and offset edits and repair match cold compilation");
      }
    }
  }
  pl::Session s;
  const auto reject = [&](std::string_view expr, std::string_view marker) {
    const auto text = first + "int other(int); int f(int i) { struct Meter m = {START}; "
        "int stream[] = {4, 9}; return " + std::string(expr) + "; }";
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(marker), text);
  };
  reject("m.step != other", "other");
  reject("m.step(&m)", ");");
  // #4642. A direct update of the int slot is supported independently
  // of side effects in the subscript of an array argument.
  source(s, file, first + "int f(int i) { struct Meter m = {START}; return m.step(&m, i++); }");
  const auto updated = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& tree = s.interners().ast;
    const auto body = unit.functions.front().body.tree;
    if (!tree.is<ast::Compound>(body)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(body).stmts);
    if (stmts.size() != 2 || !tree.is<ast::Return>(stmts.back().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::UnsequencedCall>(result.id)) return false;
    const auto args = tree.children(tree.get<ast::UnsequencedCall>(result.id).args);
    if (args.size() != 2 || !tree.is<ast::Unary>(args[1].id)) return false;
    const auto update = tree.get<ast::Unary>(args[1].id);
    return update.op == ast::UnaryOp::post_inc && tree.is<ast::LocalRef>(update.operand.id) &&
           tree.get<ast::LocalRef>(update.operand.id).local == 0;
  };
  check(s.get<pl::Tu>({tu}).object && updated(), "the dot-selected callback preserves the postfix argument");
  reject("m.step(&m, stream[i++])", "stream");
  const auto forward = first + "int f(struct Meter *p) { return p->step(p, 1); }";
  source(s, file, forward);
  check(s.get<pl::Tu>({tu}).object.has_value(), "forward a compatible record pointer to an arrow-selected handler");
  const auto drop = first + "int f(const struct Meter *p) { return p->step(p, 1); }";
  source(s, file, drop);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == drop.rfind("p, 1"), "the callback argument cannot discard pointee const");
}

// #4029. N3096 §6.5.2.2. Adapt 6edb33aa8 for three profiles and use a
// macro literal here so enumerator expression support is independent.
void callback_member_calls() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-callback-call/invoke.c";
  constexpr auto header = "/c23-callback-call/layout.h";
  constexpr std::string_view layout_prefix =
      "typedef int (*Evaluate)(int, int, int);\n"
      "typedef unsigned int (*WrongResult)(int, int, int);\n"
      "typedef int (*WrongFormal)(int, unsigned int, int);\n"
      "typedef int (*Variadic)(int, ...);\n"
      "#define Accent 9\n"
      "struct DispatchTable {\n"
      "  int marker;\n";
  constexpr std::string_view layout_suffix =
      "  Evaluate volatile unstable;\n"
      "};\n";
  const std::string layout = std::string(layout_prefix) +
      "  Evaluate const selected;\n  Evaluate alternate;\n" + std::string(layout_suffix);
  const std::string reordered = std::string(layout_prefix) +
      "  Evaluate alternate;\n  Evaluate const selected;\n" + std::string(layout_suffix);
  constexpr std::string_view prefix =
      "#include \"layout.h\"\n"
      "int direct(int, int, int);\n"
      "int inspect(const struct DispatchTable *table, int left, int right) { ";
  const auto program = [&](std::string_view expression) {
    return std::string(prefix) + std::format("return {}; }}\n", expression);
  };
  const auto original = program("table->selected(right, Accent, left)");
  const auto object = [&](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto install_layout = [&](pl::Session& session, const std::string& records) {
    session.db().set<pp::FileContent>(pp::path_id(header), records);
  };

  const auto inspect = [&](pl::Session& session, const ast::Target& target, const std::string& records,
                           std::uint32_t ordinal) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (statements.size() != 1 || !tree.is<ast::Return>(statements.front().id)) return false;
    const auto result = tree.get<ast::Return>(statements.front().id).value;
    if (!tree.is<ast::Call>(result.id)) return false;
    const auto call = tree.get<ast::Call>(result.id);
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto args = tree.children(call.args);
    if (call.function != ast::EntityId::none || call.builtin != ast::LibraryBuiltin::none ||
        call.info.type != int_type || call.info.category != ast::ValueCategory::prvalue ||
        call.callee.at != 0 || args.size() != 3 || !tree.is<ast::ImplicitConversion>(call.callee.id)) return false;
    const auto callee = tree.get<ast::ImplicitConversion>(call.callee.id);
    if (callee.conversion != ast::ConversionKind::lvalue_to_rvalue || callee.operand.at != 0 ||
        !tree.is<ast::Member>(callee.operand.id)) return false;
    const auto member = tree.get<ast::Member>(callee.operand.id);
    const auto pointer = in.canonical(callee.info.type);
    if (!member.arrow || member.reference || member.field != ordinal || member.member == ast::EntityId::none ||
        member.info.category != ast::ValueCategory::lvalue ||
        in.canonical(member.info.type) != ast::with_cv(pointer, ast::Cv::const_) ||
        ast::cv_of(pointer) != ast::Cv::none || !ast::is_pointer(in, pointer)) return false;
    const auto fn_type = in.canonical(ast::pointee_of(in, pointer));
    if (!in.types.is<ast::TFunction>(fn_type)) return false;
    const auto signature = in.types.get<ast::TFunction>(fn_type);
    if (signature.ret != int_type || signature.linkage != ast::LangLinkage::c || signature.variadic ||
        !std::ranges::equal(in.seqs.elements(signature.params), std::array{int_type, int_type, int_type})) return false;

    const auto local_read = [&](ast::NodeId id, std::uint32_t slot, ast::QualType type) {
      if (!tree.is<ast::ImplicitConversion>(id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(id);
      return read.conversion == ast::ConversionKind::lvalue_to_rvalue && in.canonical(read.info.type) == type &&
          tree.is<ast::LocalRef>(read.operand.id) && tree.get<ast::LocalRef>(read.operand.id).local == slot;
    };
    const auto formals = in.seqs.elements(fn.body.locals);
    if (formals.size() != 3 ||
        !local_read(member.object.id, 0, in.canonical(formals[0].type)) ||
        !local_read(args[0].id, 2, int_type) || !local_read(args[2].id, 1, int_type) ||
        !tree.is<ast::Literal>(args[1].id)) return false;
    const auto accent = tree.get<ast::Literal>(args[1].id);
    if (accent.info.type != int_type || accent.value != ast::int_value(in, target, int_type, 9)) return false;

    const auto at = [&](ast::u32 child) { return session.byte_offset(tu, {fn.item, fn.body_offset + child}); };
    const auto call_at = statements.front().at + result.at;
    const auto written = original.find("table->selected");
    const auto field = original.find("selected", written);
    if (at(call_at) != written || at(call_at + tree.width(result.id) - 1) != original.find(')', field) ||
        at(call_at + args[0].at) != original.find("right", field) ||
        at(call_at + args[1].at) != original.find("Accent", field) ||
        at(call_at + args[2].at) != original.find("left", field)) return false;
    const auto& front = session.get<pl::TuFront>(tu);
    const auto field_byte = records.find("selected");
    const auto field_site = std::ranges::find_if(front.declared, [&](const auto& declaration) {
      return declaration.first == member.member && session.byte_offset(tu, declaration.second) == field_byte;
    });
    const auto definition = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(field)});
    if (field_site == front.declared.end() || !definition || definition->path != header ||
        definition->offset != field_byte) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    if (std::ranges::count(body.nodes, ir::Op::call_ind, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 0 ||
        std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != 1) return false;
    const auto node_of = [&](ir::Op op) {
      const auto found = std::ranges::find(body.nodes, op, &ir::Node::op);
      return ir::NodeId(static_cast<std::uint32_t>(found - body.nodes.begin()));
    };
    const auto invocation = node_of(ir::Op::call_ind);
    const auto inputs = body.operands_of(invocation);
    const auto results = body.results_of(invocation);
    if (inputs.size() != 5 || results.size() != 2 || body.value(inputs[0]).type != ir::Ty::state() ||
        body.value(inputs[1]).type != ir::Ty::of(pointer) || body.value(results[0]).type != ir::Ty::state() ||
        body.value(results[1]).type != ir::Ty::of(int_type) ||
        !std::ranges::all_of(inputs.subspan(2), [&](auto input) {
          return body.value(input).type == ir::Ty::of(int_type);
        })) return false;
    const auto address = node_of(ir::Op::ptr_member);
    const auto steps = body.imms_of(address);
    if (steps.size() != 3 || steps[1] != 1 || steps[2] != ir::encode({ir::Step::field, ordinal})) return false;
    const auto slot = body.results_of(address).front();
    if (body.value(inputs[1]).param) return false;
    const auto load = ir::NodeId(body.value(inputs[1]).def);
    const auto load_args = body.operands_of(load);
    if (body.node(load).op != ir::Op::load || load_args.size() != 2 || load_args[1] != slot ||
        (body.node(load).flags & ir::bit(ir::Flag::volatile_)) != 0) return false;
    const auto nodes = body.nodes_of(ir::BlockId{0});
    if (std::ranges::count_if(nodes, [&](auto node) {
          const auto inputs = body.operands_of(node);
          return body.node(node).op == ir::Op::load && inputs.size() == 2 && inputs[1] == slot;
        }) != 1) return false;
    const auto term = body.terminator(ir::BlockId{0});
    const auto returned = body.operands_of(term);
    if (body.node(term).op != ir::Op::ret || returned.size() != 2 || returned[1] != results[1]) return false;
    // The scalar result flows directly to ret. Ending parameter lifetimes
    // and releasing automatic storage can advance the call's state token.
    auto state = returned[0];
    for (std::size_t depth = 0; state != results[0]; ++depth) {
      if (depth >= nodes.size() || body.value(state).param) return false;
      const auto cleanup = ir::NodeId(body.value(state).def);
      const auto op = body.node(cleanup).op;
      if (op != ir::Op::obj__end && op != ir::Op::dealloc) return false;
      const auto operands = body.operands_of(cleanup);
      if (operands.size() != 2 || body.value(operands[0]).type != ir::Ty::state()) return false;
      state = operands[0];
    }
    return true;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "invoke.o", {}, config);
      };
      pl::Session warm;
      install_layout(warm, layout);
      install(warm, original);
      const auto first = object(warm);
      check(first && inspect(warm, *target, layout, 1),
            "a C callback return keeps its member identity, typed arguments, written sites and one indirect L1 call");
      if (first) {
        const auto defined = std::ranges::find_if(first->symbols, [](const auto& symbol) {
          return symbol.name_view() == "inspect" || symbol.name_view() == "_inspect";
        });
        check(defined != first->symbols.end() && defined->section && defined->bind == obj::binding::global &&
              std::ranges::none_of(first->symbols, [](const auto& symbol) {
                return symbol.name_view() == "selected" || symbol.name_view() == "_selected" ||
                       symbol.name_view() == "alternate" || symbol.name_view() == "_alternate";
              }), "the receiver field needs no named callback symbol");
      }

      // #4476, N3096 §§6.7.2.1 and 6.7.6.1–3. Changing only the
      // declarator spelling must retain the typed call and its field offset.
      const std::string grouped = std::string(layout_prefix) +
          "  int (*const selected)(int left, int middle, int right);\n  Evaluate alternate;\n" +
          std::string(layout_suffix);
      install_layout(warm, grouped);
      pl::Session direct;
      install_layout(direct, grouped);
      install(direct, original);
      check(first && object(warm) == first && object(direct) == first &&
            inspect(warm, *target, grouped, 1) && inspect(direct, *target, grouped, 1),
            "a grouped callback field and a pointer typedef produce equivalent calls cold and resident");

      install_layout(warm, reordered);
      pl::Session cold;
      install_layout(cold, reordered);
      install(cold, original);
      const auto moved = object(warm);
      check(first && moved && moved != first && moved == object(cold) &&
            inspect(warm, *target, reordered, 2) && inspect(cold, *target, reordered, 2),
            "a header reorder changes member offsets, definition sites and target objects equally cold and resident");

      const auto rejects = [&](const std::string& text, std::string_view marker, std::string_view diagnostic,
                               std::string_view previous = {}, std::string_view records = {}) {
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        const bool matches = front.has_errors() && front.messages.size() == 1 && !object(warm) &&
            front.messages.front().offset == text.rfind(marker) && !front.messages.front().text.empty() &&
            (diagnostic.empty() || front.messages.front().text.contains(diagnostic));
        check(matches, text);
        if (matches && !previous.empty()) {
          const auto& notes = front.messages.front().notes;
          if (records.empty()) records = layout;
          const auto byte = records.find(previous);
          const auto line = std::ranges::count(records.substr(0, byte), '\n') + 1;
          check(notes.size() == 1 && notes.front().source && notes.front().source->file == header &&
                notes.front().source->first.line == line &&
                notes.front().source->first.column == byte - records.rfind('\n', byte),
                "the rejected callback access cites the field declaration in the header");
        }
      };
      auto changed = grouped;
      changed.insert(changed.find("int middle"), "unsigned ");
      install_layout(warm, changed);
      rejects(original, "selected", unsupported_callback, "selected)", changed);
      install_layout(warm, grouped);
      check(first && object(warm) == first && inspect(warm, *target, grouped, 1),
            "repair of a grouped parameter type restores navigation and indirect call code");

      for (const std::string_view replacement : {"WrongResult", "WrongFormal", "Variadic"}) {
        auto wrong = layout;
        wrong.replace(wrong.find("Evaluate const selected"), std::string_view("Evaluate").size(), replacement);
        install_layout(warm, wrong);
        rejects(original, "selected", unsupported_callback, "selected;", wrong);
      }

      install_layout(warm, layout);
      constexpr auto unsupported = "invalid or unsupported C function call";
      constexpr auto arity = "incorrect number of C function arguments";
      rejects(program("table->selected(right, left)"), ");", arity);
      rejects(program("table->selected(right, Accent, left, 7)"), "7)", arity);
      rejects(program("table->selected(right, Accent, 7U)"), "7U", unsupported);
      for (auto expression : {"table->selected(right++, Accent, left)", "table->selected(++left, Accent, right)",
                              "table->selected(right--, -3, left)", "table->selected(--left, Accent, right)"}) {
        install(warm, program(expression));
        check(object(warm).has_value(), expression);
      }
      rejects(program("table->selected(right, left = 2, 1)"), "=", unsupported);
      rejects(program("table->selected(right, Accent, left + 1)"), "+", unsupported);
      rejects(program("table->selected(direct(1, 2, 3), Accent, left)"), "direct(", unsupported);
      rejects(program("table->selected(table->marker, Accent, left)"), "table->marker", unsupported);
      install(warm, program("table->selected(right, Accent, left) + 1"));
      check(object(warm).has_value(), "use an arrow-selected callback result in arithmetic");
      rejects(program("table->missing(right, Accent, left)"), "missing", "no such C record member");
      constexpr auto bad_member = "C callback access requires a nonvolatile function pointer member";
      rejects(program("table->marker(right, Accent, left)"), "marker", bad_member, "marker;");
      rejects(program("table->unstable(right, Accent, left)"), "unstable", bad_member, "unstable;");
      rejects(program("direct(right, left)"), ");", arity);
      rejects(program("table->selected(right,,left)"), ",left", {});
      // Current callback argument subset only. The dead arm prevents an
      // indeterminate read, so this is not a C constraint or runtime failure.
      const auto guarded_local = [&](std::string_view declaration) {
        return std::string(prefix) + std::format(
            "{} if (0) return table->selected(saved, 9, left); return 0; }}\n", declaration);
      };
      rejects(guarded_local("int saved;"), "saved,", unsupported);
      rejects(guarded_local("static int saved = 1;"), "saved,", unsupported);
      install(warm, guarded_local("int saved = 1;"));
      check(object(warm).has_value(), "the same guarded call accepts an initialized automatic slot");
      const auto local = std::string(prefix) +
          "int saved = right; return table->selected(saved, 9, left); }\n";
      install(warm, local);
      check(object(warm).has_value(), "an initialized ordinary int local can supply an order-insensitive argument");
      install(warm, program("direct(right, 9, left)"));
      check(object(warm).has_value(), "a matching direct call remains available after rejected callback calls");

      install(warm, original);
      pl::Session fresh;
      install_layout(fresh, layout);
      install(fresh, original);
      check(first && object(warm) == first && object(fresh) == first &&
            inspect(warm, *target, layout, 1) && inspect(fresh, *target, layout, 1),
            "repair restores original field identity, typed L1 and exact target object");
    }
  }
}

// #4066. N3096 §§6.3.2.1, 6.5.2.3, 6.5.3.3 and 6.5.14.
// Adapt f750e6f3b and 216c36d11. The pointer is read, its pointee is not.
void object_pointer_member_negation() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/c23-object-member-truth/guard.c";
  constexpr auto header = "/c23-object-member-truth/records.h";
  const std::string records =
      "struct Pending;\n"
      "struct Stream { int marker; const volatile struct Pending *const state; };\n";
  const std::string program =
      "#include \"records.h\"\n"
      "int guard(const struct Stream *const stream) { if (!(stream->state)) return 43; return -5; }\n";
  const auto install = [&](pl::Session& session, const std::string& layout, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), layout);
    source(session, file, text);
  };
  const auto inspect = [&](pl::Session& session) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.functions.size() != 1) return false;
    const auto& function = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(function.body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(function.body.tree).stmts);
    if (statements.size() != 2 || !tree.is<ast::If>(statements.front().id)) return false;
    const auto branch = tree.get<ast::If>(statements.front().id);
    if (!tree.is<ast::Return>(branch.then_.id) || !tree.is<ast::Return>(statements.back().id)) return false;

    auto expression = branch.condition;
    const auto boolean = ast::builtin(in, ast::Builtin::bool_);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto convert = [&](ast::ConversionKind kind, ast::QualType type) {
      if (!tree.is<ast::ImplicitConversion>(expression.id)) return false;
      const auto node = tree.get<ast::ImplicitConversion>(expression.id);
      if (node.conversion != kind || node.info.type != type) return false;
      expression = {node.operand.id, expression.at + node.operand.at};
      return true;
    };
    if (!convert(ast::ConversionKind::boolean, boolean) || !convert(ast::ConversionKind::integral, integer) ||
        !tree.is<ast::Unary>(expression.id)) return false;
    const auto bang = expression.at;
    const auto negate = tree.get<ast::Unary>(expression.id);
    if (negate.op != ast::UnaryOp::not_ || negate.info.type != boolean) return false;
    expression = {negate.operand.id, expression.at + negate.operand.at};
    if (!convert(ast::ConversionKind::boolean, boolean) || !tree.is<ast::ImplicitConversion>(expression.id))
      return false;
    const auto read = tree.get<ast::ImplicitConversion>(expression.id);
    const auto pointer = in.canonical(read.info.type);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || ast::cv_of(pointer) != ast::Cv::none ||
        !ast::is_pointer(in, pointer) || !tree.is<ast::Paren>(read.operand.id)) return false;
    const auto pointee = in.canonical(ast::pointee_of(in, pointer));
    if (!in.types.is<ast::TClass>(pointee) || ast::cv_of(pointee) != ast::Cv::const_volatile)
      return false;

    const auto group_at = expression.at + read.operand.at;
    const auto group = tree.get<ast::Paren>(read.operand.id);
    if (!tree.is<ast::Member>(group.operand.id)) return false;
    const auto member = tree.get<ast::Member>(group.operand.id);
    const auto qualified = in.canonical(member.info.type);
    if (!member.arrow || member.field != 1 || member.info.category != ast::ValueCategory::lvalue ||
        ast::cv_of(qualified) != ast::Cv::const_ || ast::without_cv(qualified) != pointer ||
        in.canonical(group.info.type) != qualified || !tree.is<ast::ImplicitConversion>(member.object.id)) return false;
    const auto object = tree.get<ast::ImplicitConversion>(member.object.id);
    if (object.conversion != ast::ConversionKind::lvalue_to_rvalue || !ast::is_pointer(in, object.info.type) ||
        !tree.is<ast::LocalRef>(object.operand.id))
      return false;
    const auto receiver = tree.get<ast::LocalRef>(object.operand.id);
    if (receiver.local != 0 || ast::cv_of(in.canonical(receiver.info.type)) != ast::Cv::const_ ||
        ast::cv_of(in.canonical(ast::pointee_of(in, object.info.type))) != ast::Cv::const_) return false;

    const auto at = [&](std::uint32_t offset) {
      return session.byte_offset(tu, {function.item, function.body_offset + statements.front().at + offset});
    };
    const auto use = program.find("stream->state");
    const auto member_at = group_at + group.operand.at;
    const auto name = static_cast<ast::u32>(use + std::string_view("stream->").size());
    const auto definition = session.get<pl::DefinitionAt>({tu, pp::path_id(file), name});
    return at(bang) == program.find('!') && at(group_at) == use - 1 && at(member_at) == use &&
           at(member_at + 2) == name && definition && definition->path == header &&
           definition->offset == records.find("state;");
  };
  pl::Session warm;
  install(warm, records, program);
  const auto initial = object_bytes(warm);
  check(initial && inspect(warm),
        "member negation preserves pointee qualification and the field declaration and yields C int");
  const auto reject = [&](const std::string& layout, const std::string& text, std::string_view name,
                          std::string_view message, bool declaration) {
    const auto rejected = [&](pl::Session& session) {
      install(session, layout, text);
      const auto& front = session.get<pl::TuFront>(tu);
      if (!front.has_errors() || front.messages.size() != 1 || object_bytes(session)) return false;
      const auto& error = front.messages.front();
      if (error.offset != text.rfind(name) || error.text != message) return false;
      if (!declaration) return true;
      const auto at = layout.find("state;");
      return error.notes.size() == 1 && error.notes.front().source && error.notes.front().source->file == header &&
             error.notes.front().source->first.line == 2 &&
             error.notes.front().source->first.column == at - layout.rfind('\n', at);
    };
    pl::Session cold;
    check(rejected(warm) && rejected(cold), text);
  };
  auto unstable = records;
  unstable.insert(unstable.find("state;"), "volatile ");
  reject(unstable, program, "state", "C pointer member negation currently requires a nonvolatile pointer field", true);
  auto missing = program;
  missing.replace(missing.find("state"), 5, "absent");
  reject(records, missing, "absent", "no such C record member", false);
  const std::string call =
      "#include \"records.h\"\n"
      "int guard(const struct Stream *stream) { return stream->state(0); }";
  reject(records, call, "state", "C callback access requires a nonvolatile function pointer member", true);
  install(warm, records, program);
  pl::Session fresh;
  install(fresh, records, program);
  check(initial && object_bytes(warm) == initial && object_bytes(fresh) == initial && inspect(warm) && inspect(fresh),
        "repair restores the qualified member and original object cold and resident");

  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  config.target = &ast::x86_64_linux;
  pl::Session cpp;
  cpp.db().set<pp::FileContent>(pp::path_id(header), records);
  cpp.set_source(tu, "/c23-object-member-truth/guard.cpp", program, "guard.o", {}, config);
  check(object_bytes(cpp).has_value(), "C++ accepts the same grouped pointer test without completing Pending");
}

// #3886 and #4023. Adapt 32b15dcdb with const-aware inspection from 48c242bb8.
void callback_member_null_comparisons() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-callback-members/consumer.c";
  constexpr auto header = "/c23-callback-members/records.h";
  const std::string definitions =
      "typedef void *(*Reserve)(void *, unsigned int, unsigned int);\n"
      "typedef void (*Release)(void *, void *);\n"
      "typedef struct StateRecord {\n"
      "    int attempts;\n"
      "    Reserve open;\n"
      "    Release clear;\n"
      "    void *payload;\n"
      "} StateRecord;\n"
      "typedef StateRecord *StateHandle;\n"
      "typedef Reserve ReserveAlias;\n"
      "typedef const StateRecord *ConstStateHandle;\n"
      "typedef void *VoidPtr;\n";
  const std::string include = "#include \"records.h\"\n";
  const std::string program = include +
      "int guarded(StateHandle state) {\n"
      "    if (state == 0 || state->open == (Reserve)0 || state->clear == (Release)0) return 71;\n"
      "    return 37;\n}\n"
      "int first_missing(ConstStateHandle state) {\n"
      "    if (state == 0 || state->open == (ReserveAlias)0) return 71;\n"
      "    return 37;\n}\n"
      "int qualified_open(ConstStateHandle state) { return (ReserveAlias)0 != state->open; }\n"
      "int open_missing(StateHandle state) { return state->open == (Reserve)0; }\n"
      "int open_present(StateHandle state) { return nullptr != state->open; }\n"
      "int clear_missing(StateHandle state) { return state->clear == 0; }\n"
      "int raw_null(StateHandle state) { return state->open == ((void *)0); }\n"
      "int alias_null(StateHandle state) { return (VoidPtr)0 != state->clear; }\n"
      "int grouped(const StateRecord *state) { if (!((state->open))) return 1; return 0; }\n"
      "int no_payload(ConstStateHandle state) { if (!state || !state->payload) return 1; return 0; }\n"
      "int missing_any(StateHandle state) { if (!state || !state->open || !state->payload) return 1; return 0; }\n";
  // N3096 §§6.5.2.3p4, 6.5.9p4–6 and N3220 §§6.5.3.4p4, 6.5.10p4–6.
  const auto function = [](pl::Session& session, std::string_view name) -> const pl::FunctionDef* {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, name, &pl::Entity::name);
    if (entity == unit.entities.end()) return nullptr;
    const auto definition = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    return definition == unit.functions.end() ? nullptr : &*definition;
  };
  struct MemberCheck {
    std::string_view function, field;
    std::uint32_t ordinal;
    ast::Cv cv;
    ast::BinaryOp comparison;
    bool null_first;
  };
  const auto inspect = [&](pl::Session& session, const std::string& records, MemberCheck expected) {
    const auto* definition = function(session, expected.function);
    const auto& in = session.interners();
    if (!definition || !in.ast.is<ast::Compound>(definition->body.tree)) return false;
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(definition->body.tree).stmts);
    if (statements.size() != 1 || !in.ast.is<ast::Return>(statements.front().id)) return false;
    const auto result = in.ast.get<ast::Return>(statements.front().id).value.id;
    if (!in.ast.is<ast::ImplicitConversion>(result)) return false;
    const auto integer = in.ast.get<ast::ImplicitConversion>(result);
    if (ast::builtin_of(in, integer.info.type) != ast::Builtin::int_ || ast::cv_of(integer.info.type) != ast::Cv::none ||
        integer.conversion != ast::ConversionKind::integral || !in.ast.is<ast::Binary>(integer.operand.id)) return false;
    const auto comparison = in.ast.get<ast::Binary>(integer.operand.id);
    if (comparison.op != expected.comparison || ast::builtin_of(in, comparison.info.type) != ast::Builtin::bool_ ||
        ast::cv_of(comparison.info.type) != ast::Cv::none) return false;
    const auto read_id = (expected.null_first ? comparison.rhs : comparison.lhs).id;
    const auto null_id = (expected.null_first ? comparison.lhs : comparison.rhs).id;
    if (!in.ast.is<ast::ImplicitConversion>(read_id) || !in.ast.is<ast::ImplicitConversion>(null_id)) return false;
    const auto read = in.ast.get<ast::ImplicitConversion>(read_id);
    const auto null = in.ast.get<ast::ImplicitConversion>(null_id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || null.conversion != ast::ConversionKind::null_pointer ||
        !in.ast.is<ast::Member>(read.operand.id)) return false;
    const auto member = in.ast.get<ast::Member>(read.operand.id);
    if (!member.arrow || member.reference || member.field != expected.ordinal ||
        member.info.category != ast::ValueCategory::lvalue || ast::cv_of(in.canonical(member.info.type)) != expected.cv ||
        !in.ast.is<ast::ImplicitConversion>(member.object.id)) return false;
    const auto base = in.ast.get<ast::ImplicitConversion>(member.object.id);
    if (base.conversion != ast::ConversionKind::lvalue_to_rvalue || !ast::is_pointer(in, base.info.type)) return false;
    const auto owner = in.canonical(ast::pointee_of(in, base.info.type));
    if (!in.types.is<ast::TClass>(owner)) return false;
    const auto& front = session.get<pl::TuFront>(tu);
    const auto shape = std::ranges::find(front.shapes.classes, in.types.get<ast::TClass>(owner).entity, &pl::ClassShape::entity);
    if (front.has_errors() || shape == front.shapes.classes.end() || member.field >= shape->fields.size() ||
        member.field >= shape->field_names.size() || in.names.spelling(shape->field_names[member.field]) != expected.field)
      return false;
    const auto declared_type = in.canonical(shape->fields[member.field]);
    if (!ast::is_pointer(in, declared_type) || !in.types.is<ast::TFunction>(ast::pointee_of(in, declared_type)) ||
        in.canonical(read.info.type) != declared_type || in.canonical(null.info.type) != declared_type) return false;
    const auto declaration_start = records.find(std::format(" {};", expected.field));
    const auto member_use = program.find(std::format("state->{}", expected.field), program.find(expected.function));
    if (declaration_start == std::string::npos || member_use == std::string::npos) return false;
    const auto declaring_byte = declaration_start + 1;
    const auto field_site = std::ranges::find_if(front.declared, [&](const auto& declaration) {
      return declaration.first == member.member && session.byte_offset(tu, declaration.second) == declaring_byte;
    });
    const auto resolves = session.get<pl::DefinitionAt>(
        {tu, pp::path_id(file), static_cast<std::uint32_t>(member_use + std::string_view("state->").size())});
    return field_site != front.declared.end() && resolves && resolves->path == header && resolves->offset == declaring_byte;
  };
  const auto guard_l1 = [&](pl::Session& session, std::string_view name, std::uint32_t field) {
    const auto* definition = function(session, name);
    if (!definition) return false;
    const auto& generated = session.get<pl::FunctionIr>({tu, definition->entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    const auto entry = body.terminator(ir::BlockId{0});
    const auto edges = body.succs_of(entry);
    if (body.node(entry).op != ir::Op::cond_br || edges.size() != 2 || edges[0].target == edges[1].target) return false;
    const auto members = body.nodes_of(edges[1].target);
    const auto address = std::ranges::find(members, ir::Op::ptr_member, [&](ir::NodeId node) { return body.node(node).op; });
    if (address == members.end() || std::ranges::count(body.nodes, ir::Op::ptr_member, &ir::Node::op) != 1) return false;
    const auto imms = body.imms_of(*address);
    if (imms.size() != 3 || imms[1] != 1 || imms[2] != ir::encode({ir::Step::field, field})) return false;
    const auto slot = body.results_of(*address).front();
    return std::ranges::count_if(members, [&](ir::NodeId node) {
      const auto operands = body.operands_of(node);
      return body.node(node).op == ir::Op::load && operands.size() == 2 && operands.back() == slot &&
             (body.node(node).flags & ir::bit(ir::Flag::volatile_)) == 0;
    }) == 1;
  };
  const auto matches = [&](pl::Session& session, const std::string& text, std::uint32_t first, std::uint32_t second) {
    const auto grouped = session.get<pl::DefinitionAt>(
        {tu, pp::path_id(file), static_cast<ast::u32>(program.find("state->open", program.find("int grouped(")) + 7)});
    return grouped && grouped->path == header && grouped->offset == text.find("open;") &&
           inspect(session, text, {"qualified_open", "open", first, ast::Cv::const_, ast::BinaryOp::ne, true}) &&
           inspect(session, text, {"open_missing", "open", first, ast::Cv::none, ast::BinaryOp::eq, false}) &&
           inspect(session, text, {"open_present", "open", first, ast::Cv::none, ast::BinaryOp::ne, true}) &&
           inspect(session, text, {"clear_missing", "clear", second, ast::Cv::none, ast::BinaryOp::eq, false}) &&
           inspect(session, text, {"raw_null", "open", first, ast::Cv::none, ast::BinaryOp::eq, false}) &&
           inspect(session, text, {"alias_null", "clear", second, ast::Cv::none, ast::BinaryOp::ne, true}) &&
           guard_l1(session, "first_missing", first) && guard_l1(session, "no_payload", 3);
  };
  const auto set_header = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  const std::string fields = "    Reserve open;\n    Release clear;\n";
  auto reordered = definitions;
  reordered.replace(reordered.find(fields), fields.size(), "    Release clear;\n    Reserve open;\n");
  auto widened = definitions;
  widened.replace(widened.find("attempts;"), std::string_view("attempts;").size(), "attempts[3];");
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "callbacks.o", {}, config);
      };
      const auto open = [&](pl::Session& session, const std::string& records) {
        set_header(session, records);
        install(session, program);
      };
      pl::Session resident;
      open(resident, definitions);
      const auto initial = resident.get<pl::Tu>({tu}).object;
      check(initial && matches(resident, definitions, 1, 2),
            "the written callback comparisons retain field identity and CV, and the guarded load belongs to the nonnull branch");
      const auto edit = [&](const std::string& records, std::uint32_t first, std::uint32_t second) {
        set_header(resident, records);
        const auto changed = resident.get<pl::Tu>({tu}).object;
        pl::Session cold;
        open(cold, records);
        return initial && changed && changed != initial && changed == cold.get<pl::Tu>({tu}).object &&
            matches(resident, records, first, second) && matches(cold, records, first, second);
      };
      check(edit(reordered, 2, 1), "reordering equal-size callback fields updates their ordinal, definitions and native object");
      check(edit(widened, 1, 2), "widening the preceding field changes native layout at the same callback ordinal");

      const auto comparison_source = [&](std::string_view expression) {
        return include + std::format("int inspect_callback(StateHandle state) {{ return {}; }}\n", expression);
      };
      const auto rejects = [&](const std::string& invalid, std::string_view token, std::string_view diagnostic,
                               unsigned previous_line = 0, unsigned previous_column = 0) {
        const auto& front = resident.get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == invalid.rfind(token) &&
              front.messages.front().text.contains(diagnostic) && !resident.get<pl::Tu>({tu}).object &&
              (!previous_line || (front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
                  front.messages.front().notes.front().source->file == header &&
                  front.messages.front().notes.front().source->first.line == previous_line &&
                  front.messages.front().notes.front().source->first.column == previous_column)),
              "an invalid callback comparison identifies the offending token and emits no native object");
      };
      set_header(resident, definitions);
      const auto missing = comparison_source("state->missing == 0");
      install(resident, missing);
      rejects(missing, "missing", "no such C record member");
      const auto wrong_cast = comparison_source("state->open == (Release)0");
      install(resident, wrong_cast);
      rejects(wrong_cast, "Release", "incompatible C function pointer types", 5, 13);
      const auto nested = include + "int consume(int);\n"
          "int inspect_callback(StateHandle state) { return consume(state->open == (Release)0); }\n";
      install(resident, nested);
      rejects(nested, "Release", "incompatible C function pointer types", 5, 13);
      // Grouping preserves postfix binding before logical negation (N3096 §§6.5.2–3).
      for (const auto expression : {"!(state->open)[0]", "!(state->open)()"}) {
        const auto postfix = comparison_source(expression);
        install(resident, postfix);
        rejects(postfix, "open", "C scalar member read requires a nonvolatile int", 5, 13);
      }
      const auto nonzero = comparison_source("state->open == 1");
      install(resident, nonzero);
      rejects(nonzero, "1", "C pointer equality requires a pointer or a null pointer constant");
      // N3096 §§6.3.2.3/3 and 6.5.9/2. A void pointer object is not a null pointer constant.
      for (const auto expression : {"state->open == other", "other != state->clear"}) {
        const auto ordinary_pointer = include + std::format(
            "int compare(StateHandle state, void *other) {{ return {}; }}\n", expression);
        install(resident, ordinary_pointer);
        rejects(ordinary_pointer, "other", "C pointer equality requires a pointer or a null pointer constant");
      }
      const auto typed_nonzero = comparison_source("(Reserve)3 == state->open");
      install(resident, typed_nonzero);
      rejects(typed_nonzero, "3", "C callback null cast currently requires a zero integer literal");
      const auto absent_guard = comparison_source("!state->missing");
      install(resident, absent_guard);
      rejects(absent_guard, "missing", "no such C record member");
      // #4493 and #4498. Integer fields also support equality and negation.
      // Preserve the independent restrictions for callback fields.
      constexpr auto comparison_field =
          "unsupported C member comparison (expected a nonvolatile integer, record link or callback)";
      const auto attempts = comparison_source("state->attempts == 0");
      install(resident, attempts);
      check(resident.get<pl::Tu>({tu}).object.has_value(), "compare an ordinary int next to callback fields");
      const auto comparison_error = [&](const std::string& text, std::string_view marker, std::string_view message) {
        install(resident, text);
        const auto& front = resident.get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 && front.messages.front().text == message &&
              front.messages.front().offset == text.rfind(marker) && !resident.get<pl::Tu>({tu}).object, text);
      };
      comparison_error("struct N { struct N *volatile next; }; int f(struct N *p) { return p->next == p; }",
                       "next", comparison_field);
      comparison_error("struct N; int f(struct N *p) { return p->next == p; }",
                       "p->next", "C member comparison requires a visible complete struct");
      install(resident, "typedef int (*Fn)(int); struct Slot { Fn open; }; "
                        "int f(void) { struct Slot local = {}; return local.open == 0; }");
      check(resident.get<pl::Tu>({tu}).object.has_value(), "compare a zero-initialized dot-selected callback");
      constexpr auto wrong_field = "C callback access requires a nonvolatile function pointer member";
      const auto ordinary = comparison_source("!state->attempts");
      install(resident, ordinary);
      check(resident.get<pl::Tu>({tu}).object.has_value(), "negate an ordinary int next to callback fields");
      const auto payload = comparison_source("!state->payload");
      install(resident, payload);
      check(resident.get<pl::Tu>({tu}).object.has_value(), "negate a void pointer next to callback fields");
      const auto negated = comparison_source("!state->open");
      install(resident, negated);
      const auto valid_guard = resident.get<pl::Tu>({tu}).object;
      auto qualified = definitions;
      qualified.insert(qualified.find("Reserve open"), "volatile ");
      set_header(resident, qualified);
      rejects(negated, "open", wrong_field, 5, 22);
      set_header(resident, definitions);
      check(valid_guard && resident.get<pl::Tu>({tu}).object == valid_guard,
            "removing volatile restores the callback negation after a header-only error");
      const auto typed = comparison_source("state->open == (ReserveAlias)0");
      install(resident, typed);
      check(resident.get<pl::Tu>({tu}).object.has_value(), "the matching typed null produces an object before a field-type edit");
      auto wrong_type = definitions;
      wrong_type.replace(wrong_type.find("Reserve open"), std::string_view("Reserve").size(), "Release");
      set_header(resident, wrong_type);
      rejects(typed, "ReserveAlias", "incompatible C function pointer types", 5, 13);
      open(resident, definitions);
      pl::Session repaired_cold;
      open(repaired_cold, definitions);
      check(initial && resident.get<pl::Tu>({tu}).object == initial && repaired_cold.get<pl::Tu>({tu}).object == initial &&
            matches(resident, definitions, 1, 2) && matches(repaired_cold, definitions, 1, 2),
            "repair restores field resolution, short-circuit lowering and cold native output");
    }
  }
}

void resident(const std::optional<std::filesystem::path>& output) {
  constexpr auto file = "/c23-address/call.c";
  const std::string provider = "int read_value(const int *point) { return *point; }\n";
  const std::string initial = provider + "int main(void) { int stored = 42; return read_value(&stored); }\n";
  const std::string changed = provider + "int main(void) { int stored = 47; return read_value(&stored); }\n";
  pl::Session warm;
  source(warm, file, initial);
  const auto first = image(warm);
  check(first.has_value(), "a direct local address call compiles and links");
  source(warm, file, changed);
  const auto updated = image(warm);
  check(first && updated && first != updated, "native caller output tracks an edit to the pointed-to object's initializer");
  pl::Session cold;
  source(cold, file, changed);
  check(updated && image(cold) == updated, "cold and resident native images agree after the initializer edit");

  const auto bad_call = provider + "int main(void) { int stored = 47; return read_value(stored); }\n";
  source(warm, file, bad_call);
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().text == "expected a C pointer, nullptr or a zero integer literal" &&
        invalid.messages.front().offset == bad_call.rfind("stored") && !image(warm),
        "an int argument at the pointer slot is diagnosed at the written token without native output");
  source(warm, file, initial);
  const auto restored = image(warm);
  check(first && restored == first, "repair restores the original native image");

  if (output && first && updated && restored) {
    check(!pl::write_file(*output / "initial", *first, true), "write the first native image");
    check(!pl::write_file(*output / "edited", *updated, true), "write the edited native image");
    check(!pl::write_file(*output / "restored", *restored, true), "write the restored native image");
  }
}

// N3096 §§6.3.2.3, 6.5.2.2 and 6.5.9. Exercise lowering through
// the shared native linker as well as invalidation of a bad argument.
void resident_null() {
  constexpr auto file = "/c23-address/null-call.c";
  const std::string provider =
      "int inspect(const void *p, int *q) { return p == nullptr && 0 == q; }\n";
  const auto typed = provider + "int main(void) { return inspect(nullptr, (nullptr)); }\n";
  const auto zeros = provider + "int main(void) { return inspect(0x0UL, 0); }\n";
  pl::Session warm;
  source(warm, file, typed);
  check(image(warm).has_value(), "link a C program passing and comparing nullptr");
  source(warm, file, zeros);
  const auto first = image(warm);
  check(first.has_value(), "link after replacing both arguments with integer zero literals");
  const auto bad = provider + "int main(void) { return inspect(0x1UL, 0); }\n";
  source(warm, file, bad);
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().text == "nonzero C integer literal does not convert implicitly to a pointer" &&
        invalid.messages.front().offset == bad.find("0x1UL") && !image(warm),
        "a nonzero edit diagnoses the literal and suppresses native output");
  source(warm, file, zeros);
  const auto restored = image(warm);
  pl::Session cold;
  source(cold, file, zeros);
  check(first && restored == first && image(cold) == first, "repair restores the same native image as a cold build");
}

// #4051. N3096 §§6.3.2.3, 6.5.2.2 and 6.5.16.1. Adapt b607c7d15
// to the shared null pointer and integer constant expression readers.
void grouped_null_call_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-grouped-null/call.c";
  constexpr auto header = "/c23-grouped-null/nullable.h";
  const std::string layout =
      "#define CALL_NULL ((void *)0x0UL)\n"
      "typedef int (*Action)(int);\n"
      "struct Marker { int code; };\n"
      "int inspect_nulls(Action, const struct Marker *, volatile unsigned char *, const void *, int);\n";
  auto changed = layout;
  changed.replace(changed.find("((void *)0x0UL)"), std::string_view("((void *)0x0UL)").size(), "(nullptr)");
  const auto program = [](std::string_view arguments, std::string_view parameters = "int label") {
    return std::format("#include \"nullable.h\"\nint subject({}) {{ return inspect_nulls({}); }}\n",
                       parameters, arguments);
  };
  const auto original = program("CALL_NULL, CALL_NULL, ((0b0'0UL)), (nullptr), label");
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto put_header = [&](pl::Session& session, const std::string& records) {
    session.db().set<pp::FileContent>(pp::path_id(header), records);
  };
  const auto inspect = [&](pl::Session& session, const ast::Target& target, bool macro_cast) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entry = std::ranges::find(unit.entities, std::string_view("subject"), &pl::Entity::name);
    const auto callee = std::ranges::find(unit.entities, std::string_view("inspect_nulls"), &pl::Entity::name);
    if (entry == unit.entities.end() || callee == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entry->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto type = in.canonical(callee->type);
    if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree) ||
        !in.types.is<ast::TFunction>(type)) return false;
    const auto formals = in.seqs.elements(in.types.get<ast::TFunction>(type).params);
    const auto stmts = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    if (formals.size() != 5 || stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto returned = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::Call>(returned.id)) return false;
    const auto call = tree.get<ast::Call>(returned.id);
    const auto args = tree.children(call.args);
    if (call.function != callee->id || args.size() != 5 ||
        !ast::is_pointer(in, formals[0]) || !ast::is_pointer(in, formals[1])) return false;
    const auto fn_type = in.canonical(ast::pointee_of(in, formals[0]));
    const auto record = in.canonical(ast::pointee_of(in, formals[1]));
    const auto byte = ast::builtin(in, ast::Builtin::unsigned_char, ast::Cv::volatile_);
    if (!in.types.is<ast::TFunction>(fn_type) || !in.types.is<ast::TClass>(record) ||
        ast::cv_of(record) != ast::Cv::const_ ||
        in.canonical(formals[2]) != ast::pointer_to(in, byte) ||
        in.canonical(formals[3]) != ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, ast::Cv::const_)))
      return false;
    const auto at = [&](ast::u32 offset) {
      return session.byte_offset(tu, {fn->item, fn->body_offset + stmts.front().at + returned.at + offset});
    };
    const auto void_pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto ulong = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto first = original.find("CALL_NULL");
    const auto second = original.rfind("CALL_NULL");
    const std::array written{first, second, original.find("((0b"), original.find("(nullptr)")};
    for (std::size_t i = 0; i < written.size(); ++i) {
      if (!tree.is<ast::ImplicitConversion>(args[i].id) || at(args[i].at) != written[i]) return false;
      const auto outer = tree.get<ast::ImplicitConversion>(args[i].id);
      const auto width = i < 2 ? (macro_cast ? 7u : 3u) : i == 2 ? 5u : 3u;
      if (outer.conversion != ast::ConversionKind::null_pointer ||
          in.canonical(outer.info.type) != in.canonical(formals[i]) || outer.operand.at != 0 ||
          tree.width(args[i].id) != width || !tree.is<ast::Paren>(outer.operand.id)) return false;
      auto value = tree.get<ast::Paren>(outer.operand.id).operand;
      if (i == 2 && tree.is<ast::Paren>(value.id)) {
        const auto inner = tree.get<ast::Paren>(value.id).operand;
        if (value.at != 1 || inner.at != 1) return false;
        value = {inner.id, value.at + inner.at};
      }
      if (value.at != (i == 2 ? 2u : 1u)) return false;
      if (i < 2 && macro_cast) {
        if (!tree.is<ast::ImplicitConversion>(value.id)) return false;
        const auto cast = tree.get<ast::ImplicitConversion>(value.id);
        if (cast.conversion != ast::ConversionKind::null_pointer || cast.info.type != void_pointer ||
            cast.operand.at != 4) return false;
        value = cast.operand;
      } else if (i == 2) {
        if (at(args[i].at + value.at) != original.find("0b0'0UL") ||
            at(args[i].at + 4) != original.find(")), (nullptr)") + 1) return false;
      }
      if (!tree.is<ast::Literal>(value.id)) return false;
      const auto literal = tree.get<ast::Literal>(value.id);
      if (i == 2 || (i < 2 && macro_cast)) {
        if (literal.info.type != ulong || literal.value != ast::int_value(in, target, ulong, 0)) return false;
      } else if (literal.info.type != ast::builtin(in, ast::Builtin::nullptr_t) ||
                 !in.values.is<ast::VNullptr>(literal.value)) return false;
    }

    if (macro_cast) {
      const auto& region = session.get<pp::Pp>(pp::FileId{tu.n});
      bool from_first = false;
      bool from_second = false;
      for (std::size_t i = 0; i < region.tokens.size(); ++i) {
        const auto spell = region.locs[i];
        if (spell.expansion == 0 || region.files[spell.file] != header || spell.offset != layout.find("0x0UL"))
          continue;
        const auto expansion = region.site(i);
        if (region.files[expansion.file] != file) continue;
        from_first |= expansion.offset == first;
        from_second |= expansion.offset == second;
      }
      if (!from_first || !from_second) return false;
    }

    const auto& generated = session.get<pl::FunctionIr>({tu, entry->id});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    if (std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
    const auto position = std::ranges::find(body.nodes, ir::Op::call, &ir::Node::op);
    const auto invocation = ir::NodeId(static_cast<ast::u32>(position - body.nodes.begin()));
    const auto operands = body.operands_of(invocation);
    if (operands.size() != 6 || body.imms_of(invocation).empty() ||
        body.imms_of(invocation).front() != std::to_underlying(callee->id)) return false;
    for (std::size_t i = 0; i < written.size(); ++i) {
      const auto operand = operands[i + 1];
      const auto source = ir::NodeId(body.value(operand).def);
      const auto imms = body.imms_of(source);
      if (body.value(operand).type != ir::Ty::of(in.canonical(formals[i])) || body.node(source).op != ir::Op::const_ ||
          imms.size() != 1 || !in.values.is<ast::VNullptr>(static_cast<ast::ConstId>(imms.front()))) return false;
    }
    return body.value(operands.back()).type == ir::Ty::of(ast::builtin(in, ast::Builtin::int_));
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "null-arguments.o", {}, config);
      };
      pl::Session warm;
      put_header(warm, layout);
      install(warm, original);
      const auto initial = object(warm);
      check(initial && inspect(warm, *target, true),
            "macro void casts, grouped integer zero and grouped nullptr retain written ranges and exact formal types");

      put_header(warm, changed);
      pl::Session cold;
      put_header(cold, changed);
      install(cold, original);
      const auto edited = object(warm);
      check(edited && edited == object(cold) && inspect(warm, *target, false) && inspect(cold, *target, false),
            "editing a header to grouped nullptr changes the written operand shape identically cold and resident");

      put_header(warm, layout);
      for (auto zero : {"0", "nullptr", "((1-1))", "(1)-1", "false"}) {
        const auto text = program(std::format("{}, (nullptr), (0), nullptr, label", zero));
        install(warm, text);
        check(object(warm).has_value(), text);
      }

      const auto rejects = [&](const std::string& text, std::string_view marker, bool nonzero = false,
                               unsigned line = 4, unsigned column = 5) {
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        if (!front.has_errors() || front.messages.size() != 1 || object(warm)) {
          check(false, text);
          return;
        }
        const auto& error = front.messages.front();
        check(error.offset == text.find(marker, text.find("inspect_nulls(")) &&
              (!nonzero || error.text == "nonzero C integer literal does not convert implicitly to a pointer") &&
              error.notes.size() == 1 && error.notes.front().source && error.notes.front().source->file == header &&
              error.notes.front().source->first.line == line && error.notes.front().source->first.column == column, text);
      };
      auto bad_definition = layout;
      bad_definition.replace(bad_definition.find("0x0UL"), 5, "0x1UL");
      put_header(warm, bad_definition);
      rejects(original, "CALL_NULL", true);
      put_header(warm, layout);
      const auto bad = [&](std::string_view first, std::string_view marker, bool nonzero = false) {
        rejects(program(std::format("{}, (nullptr), (0), nullptr, label", first)), marker, nonzero);
      };
      bad("((7UL))", "7UL", true);
      bad("((0))+1", "((0))");
      bad("(0", ", (nullptr)");
      bad("((const void *)0)", "((const");
      bad("label", "label");
      bad("((void *)label)", "label");
      const auto void_argument = program("table->opaque, nullptr, 0, nullptr, label",
                                         "const struct Provider *table, int label");
      put_header(warm, layout + "struct Provider { void *opaque; };\n");
      rejects(void_argument, "opaque", false, 5, 25);
      put_header(warm, layout);
      rejects(program("value, nullptr, 0, nullptr, label", "void *value, int label"), "value");

      install(warm, original);
      check(initial && object(warm) == initial && inspect(warm, *target, true),
            "repair restores the original macro origins, typed null arguments and target object");

      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      put_header(cpp, changed);
      cpp.set_source(tu, "/c23-grouped-null/call.cpp", program("CALL_NULL, nullptr, nullptr, nullptr, label"),
                     "null-arguments.o", {}, config);
      check(object(cpp).has_value(), "C++ accepts a grouped nullptr for the same function pointer formal");
      put_header(cpp, layout);
      check(cpp.get<pl::TuFront>(tu).has_errors() && !object(cpp),
            "C++ cannot convert a void pointer null value to a function pointer");
    }
  }
}

std::string single_l1(pl::Session& session) {
  const auto& unit = session.get<pl::TuUnit>(tu);
  if (unit.functions.size() != 1) return std::string{};
  const auto& ir = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
  return ir.body && ycxx::ir::verify(*ir.body) ? pl::FunctionIr::show(ir) : std::string{};
}

// N3096 §6.5.3.2/3. Neither &* nor &[] evaluates the implied
// indirection. Require the same L1 as the equivalent pointer value.
void address_cancellation() {
  constexpr auto file = "/c23-address/cancellation.c";
  pl::Session session;
  const auto lower = [&](std::string body) {
    source(session, file, "int main(void) { " + body + " }");
    return single_l1(session);
  };
  const auto null = lower("int *p = nullptr; return &*p == 0;");
  check(!null.empty() && null == lower("int *p = nullptr; return p == 0;"),
        "taking the address through a null pointer performs no pointee load");
  const auto end = lower("int a[2] = {1, 2}; return &a[2] == a + 2;");
  check(!end.empty() && end == lower("int a[2] = {1, 2}; return a + 2 == a + 2;"),
        "a one-past address computes the pointer without reading an element");
}

// N3096 §§6.3.2.1, 6.5.1 and 6.5.2.2 (#4321). Parentheses
// preserve the direct callee while moving the argument's source location.
void grouped_call_edits() {
  constexpr auto file = "/c23-address/grouped.c";
  constexpr auto header = "/c23-address/decl.h";
  const auto edit = [&](pl::Session& session, std::string declaration) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(declaration));
  };
  const auto program = [](std::string_view designator) {
    return std::format("#include \"decl.h\"\nint relay(int x) {{ return {}(x); }}\n", designator);
  };
  constexpr auto declaration = "int fn(int);\n";
  pl::Session warm, cold;
  edit(warm, declaration);
  source(warm, file, program("fn"));
  const auto direct = single_l1(warm);
  const auto original = warm.get<pl::Tu>({tu}).object;
  const auto grouped = program("((fn))");
  source(warm, file, grouped);
  check(!direct.empty() && single_l1(warm) == direct && original && warm.get<pl::Tu>({tu}).object == original &&
        std::ranges::any_of(original->symbols, [](const auto& s) { return !s.defined() && s.name_view() == "fn"; }),
        "grouping a direct call preserves L1 and the native reference to its declared callee");
  edit(warm, "int fn(int *);\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().offset == grouped.rfind('x') &&
        !warm.get<pl::Tu>({tu}).object, "the edited prototype rejects the argument after both closing parentheses");
  edit(warm, declaration);
  edit(cold, declaration);
  source(cold, file, grouped);
  check(original && single_l1(warm) == direct && warm.get<pl::Tu>({tu}).object == original &&
        cold.get<pl::Tu>({tu}).object == original, "repair reproduces the direct object in warm and cold builds");
}

void resident_address() {
  constexpr auto file = "/c23-address/lvalue.c";
  const std::string global = "int value = 17; int read(int *p) { return *p; } "
                             "int main(void) { return read(&(value)); }";
  const std::string local = "int value = 17; int read(int *p) { return *p; } "
                            "int main(void) { int value = 31; return read(&(value)); }";
  pl::Session warm;
  source(warm, file, global);
  const auto initial = image(warm);
  source(warm, file, local);
  const auto shadowed = image(warm);
  check(initial && shadowed && initial != shadowed, "a new local hides the external address");
  auto invalid = local;
  invalid.insert(invalid.find("int value = 31"), "const ");
  source(warm, file, invalid);
  const auto& front = warm.get<pl::TuFront>(tu);
  check(front.has_errors() && front.messages.size() == 1 &&
        front.messages.front().offset == invalid.find('&') && !image(warm),
        "a const edit rejects the address at the argument without stale native output");
  source(warm, file, local);
  check(shadowed && image(warm) == shadowed, "removing const restores the local address");
  source(warm, file, global);
  pl::Session cold;
  source(cold, file, global);
  check(initial && image(warm) == initial && image(cold) == initial,
        "removing the local restores the external address and matches a cold build");
}

void resident_null_header() {
  constexpr auto file = "/c23-address/store.c";
  constexpr auto text = "#include \"null.h\"\n"
                        "int main(void) { const int *p = nullptr; p = NULL; return p == 0; }\n";
  const auto header = [](pl::Session& session, std::string replacement) {
    session.db().set<pp::FileContent>(pp::path_id("/c23-address/null.h"), "#define NULL " + replacement + "\n");
  };
  pl::Session warm;
  source(warm, file, text);
  header(warm, "((void *)0)");
  const auto original = image(warm);
  check(original.has_value(), "link a store of the grouped void-pointer null macro");
  header(warm, "((void *)1)");
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && invalid.messages.size() == 1 && !image(warm),
        "a header-only edit invalidates the pointer store and its native output");
  header(warm, "0UL");
  check(image(warm).has_value(), "repair with a zero integer macro");
  header(warm, "((void *)0)");
  const auto restored = image(warm);
  pl::Session cold;
  source(cold, file, text);
  header(cold, "((void *)0)");
  check(original && restored == original && image(cold) == original,
        "restoring the header recovers the initial and cold executable without editing the source");
}

// #4053. N3096 §§6.3.2.2, 6.5.2.2, 6.8.4.1 and 6.8.6.4.
// Adapt 35598bb39 and 3587eff3a to the shared compound statement reader.
void calls_in_returning_guards() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-guard-call-return/guard.c";
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto program = [](std::string_view result, std::string_view predicate, std::string_view statements) {
    return std::format("{} observe(int *, int);\nint run(int take, int code) {{\n"
                       "  int storage = 7;\n  if ({}) {{\n{}  }}\n  return 89;\n}}\n",
                       result, predicate, statements);
  };
  constexpr std::string_view guard = "    observe(&storage, code);\n    return storage;\n";
  const auto original = program("int", "take != 0", guard);
  const auto edited = program("void", "take == 0", guard);

  const auto inspect = [&](pl::Session& session, std::string_view text, bool returns_void) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entity = std::ranges::find(unit.entities, std::string_view("run"), &pl::Entity::name);
    const auto observer = std::ranges::find(unit.entities, std::string_view("observe"), &pl::Entity::name);
    if (entity == unit.entities.end() || observer == unit.entities.end()) return false;
    const auto def = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (def == unit.functions.end() || !tree.is<ast::Compound>(def->body.tree)) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(def->body.tree).stmts);
    if (statements.size() != 3 || !tree.is<ast::If>(statements[1].id) ||
        !tree.is<ast::Return>(statements[2].id)) return false;
    const auto branch = tree.get<ast::If>(statements[1].id);
    if (branch.else_.id != ast::NodeId::none || !tree.is<ast::Compound>(branch.then_.id)) return false;
    const auto block = tree.children(tree.get<ast::Compound>(branch.then_.id).stmts);
    if (block.size() != 2 || !tree.is<ast::ExprStmt>(block[0].id) || !tree.is<ast::Return>(block[1].id))
      return false;
    const auto expression = tree.get<ast::ExprStmt>(block[0].id).expr;
    if (!tree.is<ast::Call>(expression.id)) return false;
    const auto call = tree.get<ast::Call>(expression.id);
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto result = returns_void ? ast::builtin(in, ast::Builtin::void_) : int_type;
    if (call.function != observer->id || in.canonical(call.info.type) != result ||
        call.info.category != ast::ValueCategory::prvalue) return false;
    const auto args = tree.children(call.args);
    if (args.size() != 2 || !tree.is<ast::Unary>(args[0].id)) return false;
    const auto address = tree.get<ast::Unary>(args[0].id);
    if (address.op != ast::UnaryOp::address_of || address.info.type != ast::pointer_to(in, int_type) ||
        !tree.is<ast::LocalRef>(address.operand.id) || tree.get<ast::LocalRef>(address.operand.id).local != 2)
      return false;

    const auto at = [&](ast::u32 offset) { return session.byte_offset(tu, {def->item, def->body_offset + offset}); };
    const auto compound_at = statements[1].at + branch.then_.at;
    const auto statement_at = compound_at + block[0].at;
    const auto call_at = statement_at + expression.at;
    const auto written_call = text.find("observe(&storage");
    const auto written_return = text.find("return storage");
    if (at(compound_at) != text.find('{', text.find("if (")) ||
        at(compound_at + tree.width(branch.then_.id) - 1) != text.find('}', written_return) ||
        at(call_at) != written_call ||
        at(call_at + tree.width(expression.id) - 1) != text.find(')', written_call) ||
        at(call_at + args[0].at) != text.find("&storage") ||
        at(call_at + args[1].at) != text.find("code);", written_call) ||
        at(statement_at + tree.width(block[0].id) - 1) != text.find(';', written_call) ||
        at(compound_at + block[1].at) != written_return) return false;
    const auto destination = session.get<pl::DefinitionAt>(
        {tu, pp::path_id(file), static_cast<ast::u32>(written_call)});
    if (!destination || destination->path != file || destination->offset != text.find("observe(")) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto entry = body.terminator(ir::BlockId{0});
    const auto edges = body.succs_of(entry);
    if (body.node(entry).op != ir::Op::cond_br || edges.size() != 2 || edges[0].target == edges[1].target ||
        std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, ir::Op::call_ind, &ir::Node::op) != 0) return false;
    const auto active = edges[0].target;
    const auto nodes = body.nodes_of(active);
    const auto invocation = std::ranges::find_if(nodes, [&](auto node) { return body.node(node).op == ir::Op::call; });
    if (invocation == nodes.end()) return false;
    const auto inputs = body.operands_of(*invocation);
    const auto results = body.results_of(*invocation);
    const auto imms = body.imms_of(*invocation);
    if (imms.empty() || imms.front() != std::to_underlying(observer->id) ||
        inputs.size() != 3 || results.size() != (returns_void ? 1u : 2u) ||
        body.value(results.front()).type != ir::Ty::state() ||
        (!returns_void && body.value(results.back()).type != ir::Ty::of(int_type))) return false;

    const auto taken = body.terminator(active);
    if (body.node(taken).op != ir::Op::ret || body.node(body.terminator(edges[1].target)).op != ir::Op::ret)
      return false;
    const auto returned = body.operands_of(taken);
    if (returned.size() != 2 || body.value(returned.back()).type != ir::Ty::of(int_type)) return false;
    const auto load = ir::NodeId(body.value(returned.back()).def);
    const auto read = body.operands_of(load);
    return body.node(load).op == ir::Op::load && read.size() == 2 &&
        read.front() == results.front() && read.back() == inputs[1];
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "guard-call.o", {}, config);
      };
      pl::Session warm;
      install(warm, original);
      const auto before = object(warm);
      check(before && inspect(warm, original, false),
            "a discarded int call runs only in the taken guard and sequences its mutation before the return read");
      install(warm, edited);
      pl::Session cold;
      install(cold, edited);
      const auto changed = object(warm);
      check(before && changed && changed != before && changed == object(cold) &&
            inspect(warm, edited, true) && inspect(cold, edited, true),
            "a resident edit changes the branch and preserves the void call ABI and source spans");

      // The compound statement is ordinary C. A guarded call need not
      // be the sole effect, nor must the controlled statement return.
      for (const auto& text : {
               program("int", "take", "observe(&storage, code);"),
               program("void", "take", "observe(&storage, code); observe(&storage, code); return storage;"),
               program("void", "take", "observe(&storage, code); return storage; observe(&storage, code);"),
               program("int", "take", "observe(&storage, ++code); return storage;"),
               program("int", "take", "observe(&storage, code) + 1; return storage;"),
               program("int", "take", "storage = code; return storage;"),
               std::string("void observe(int *, int); int run(int take, int code) { int storage = 7; "
                           "if (take) observe(&storage, code); return storage; }")}) {
        install(warm, text);
        check(object(warm).has_value(), text);
      }
      const auto rejects = [&](const std::string& text, std::string_view token, std::string_view message = {}) {
        const auto fails = [&](pl::Session& session) {
          install(session, text);
          const auto& errors = session.get<pl::TuFront>(tu);
          return errors.has_errors() && errors.messages.size() == 1 && !object(session) &&
                 errors.messages.front().offset == text.rfind(token) &&
                 (message.empty() || errors.messages.front().text == message);
        };
        pl::Session fresh;
        check(fails(warm) && fails(fresh), text);
      };
      rejects(program("int", "take", "observe(&storage); return storage;"),
              "); return", "incorrect number of C function arguments");
      rejects(program("void", "take", "observe(storage, code); return storage;"), "storage, code");
      rejects(program("void", "take", "observe(&storage, code) + 1; return storage;"), "+");
      rejects(program("int", "take", "missing(&storage, code); return storage;"),
              "missing(", "call to an undeclared C function");
      rejects(program("void", "take", "observe(&(int){7}, code); return storage;"),
              "{7}", "braced operand in C expression is not supported");

      install(warm, original);
      check(before && object(warm) == before && inspect(warm, original, false),
            "repair restores the original guarded call sites, ABI result and target object");
    }
  }
}

void discarded_call_results() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-address/discarded-call.c";
  const auto program = [](std::string_view result) {
    return std::format("{} note_sample(int); int read_samples(void); "
                       "int inspect_samples(int n) {{ note_sample(n); return read_samples(); }}", result);
  };
  const auto verify_l1 = [](pl::Session& session, bool returns_void) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.functions.size() != 1) return false;
    const auto& generated = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    std::vector<ir::NodeId> calls;
    for (std::uint32_t index = 0; index < body.nodes.size(); ++index)
      if (body.nodes[index].op == ir::Op::call) calls.push_back(ir::NodeId(index));
    if (calls.size() != 2) return false;
    const auto note = std::ranges::find(unit.entities, std::string_view("note_sample"), &pl::Entity::name);
    const auto read = std::ranges::find(unit.entities, std::string_view("read_samples"), &pl::Entity::name);
    if (note == unit.entities.end() || read == unit.entities.end()) return false;
    const auto& effect = body.node(calls.front());
    const auto& observer = body.node(calls.back());
    return effect.nres == (returns_void ? 1u : 2u) && observer.nres == 2 &&
           body.values[effect.res0].type == ir::Ty::state() &&
           body.imms_of(calls.front()).front() == std::to_underlying(note->id) &&
           body.imms_of(calls.back()).front() == std::to_underlying(read->id) &&
           body.operands_of(calls.back()).front() == ir::ValueId(effect.res0);
  };
  const auto object = [](pl::Session& session) {
    return session.get<pl::Tu>({tu}).object;
  };

  pl::Session warm;
  source(warm, file, program("int"));
  const auto original = object(warm);
  check(original && verify_l1(warm, false), "one discarded int call still emits its value ABI and state");
  source(warm, file, program("void"));
  const auto changed = object(warm);
  pl::Session cold;
  source(cold, file, program("void"));
  check(changed && changed == object(cold) && verify_l1(warm, true) && verify_l1(cold, true),
        "one true void call only threads state to the observer in cold and resident C");

  source(warm, file, program("int"));
  check(original && object(warm) == original && verify_l1(warm, false),
        "restoring the integer prototype restores the discarded result and object");

  pl::Session cxx;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  config.target = &ast::x86_64_linux;
  cxx.set_source(tu, "/c23-address/discarded-call.cpp", "extern \"C\" { " + program("void") + " }",
                 "local-address.o", {}, config);
  check(object(cxx) && verify_l1(cxx, true), "the equivalent C++ call has the same result and state shape");
}

// N3096 §§6.5/3, 6.5.2.2 and 6.5.16. The argument evaluations
// precede the call and can be unsequenced with each other. Keep the
// written and read objects distinct in these defined examples.
void assignment_arguments() {
  namespace ir = ycxx::ir;
  pl::Session session;
  for (const std::string_view args : {"x, y", "x=1, y", "x, y=1", "sizeof(x=1), y",
                                      "x++, y", "x, --y", "sizeof(x++), y", "x, sizeof(--y)", "x, y"}) {
    const auto text = std::format("int pair(int,int); int f(int x, int y) {{ return pair({}); }}", args);
    source(session, "/c23-address/assignment-arguments.c", text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    check(unit.functions.size() == 1, text);
    if (unit.functions.size() != 1) continue;
    const auto& generated = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    check(generated.body && ir::verify(*generated.body), text);
    if (!generated.body) continue;
    const auto& nodes = generated.body->nodes;
    const auto count = [&](ir::Op op) { return std::ranges::count(nodes, op, &ir::Node::op); };
    const bool store_first = args == "x=1, y" || args == "x++, y";
    const bool evaluated = store_first || args == "x, y=1" || args == "x, --y";
    check(count(ir::Op::call) == 1 && count(ir::Op::useq__begin) == evaluated &&
          count(ir::Op::useq__next) == evaluated && count(ir::Op::useq__end) == evaluated, text);
    if (!evaluated) continue;
    const auto find = [&](ir::Op op) { return std::ranges::find(nodes, op, &ir::Node::op); };
    const auto first = find(ir::Op::useq__begin);
    const auto next = find(ir::Op::useq__next);
    const auto last = find(ir::Op::useq__end);
    const auto call = find(ir::Op::call);
    check(first < next && next < last && last < call && call != nodes.end() &&
          std::ranges::count(first, next, store_first ? ir::Op::store : ir::Op::load, &ir::Node::op) == 1 &&
          std::ranges::count(next, last, store_first ? ir::Op::load : ir::Op::store, &ir::Node::op) == 1,
          "the write and sibling read are separate operands and the call is outside the group");
  }
}

// N3096 §§6.5.2.4, 6.5.3.1 and 6.5.3.4. Count the evaluations
// of a nested designator independently of its new or old result.
void value_updates() {
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-address/update.c";
  pl::Session warm;
  const auto verify = [&](const char* text, auto shape) {
    source(warm, file, text);
    const auto& unit = warm.get<pl::TuUnit>(tu);
    check(unit.functions.size() == 1, text);
    if (unit.functions.size() != 1) return;
    const auto& generated = warm.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    const auto count = [&](ir::Op op) { return std::ranges::count(generated.body->nodes, op, &ir::Node::op); };
    check(generated.body && ir::verify(*generated.body) && shape(count), text);
  };
  // N3096 §§6.5.2.2 and 6.5.3.4 (#4321). Neither declaration
  // needs a definition. The argument's division and object read are unevaluated.
  verify("int missing(int); extern int n; int main(void) { return sizeof (missing)(1 / 0 + n); }", [](auto count) {
    return !count(ir::Op::call) && !count(ir::Op::sdiv) && !count(ir::Op::load);
  });
  check(image(warm).has_value(), "a grouped call in sizeof links without either external definition");
  verify("int next(void); int f(int *p) { p[next()] = 8; return 1; }", [](auto count) {
    return count(ir::Op::call) == 1 && count(ir::Op::ptr_add) == 1 && count(ir::Op::load) == 1;
  });
  verify("int f(int *p, int n) { *p++ = n++; return n; }", [](auto count) {
    return count(ir::Op::ptr_add) == 1 && count(ir::Op::add) == 1 &&
           count(ir::Op::useq__begin) == 1 && count(ir::Op::useq__next) == 1 && count(ir::Op::useq__end) == 1;
  });
  verify("int f(int *p) { return *p++ = 8; }", [](auto count) {
    return count(ir::Op::ptr_add) == 1 && count(ir::Op::load) == 1;
  });
  verify("int next(void); int f(int *p) { return sizeof(p[next()] = 8); }", [](auto count) {
    return !count(ir::Op::call) && !count(ir::Op::ptr_add) && !count(ir::Op::load);
  });
  verify("int next(void); int f(int *p) { return ++p[next()]; }", [](auto count) {
    return count(ir::Op::call) == 1 && count(ir::Op::ptr_add) == 1 && count(ir::Op::add) == 1;
  });
  verify("int f(int *p, int i) { return p[i++]++; }", [](auto count) {
    return count(ir::Op::ptr_add) == 1 && count(ir::Op::add) == 2;
  });
  verify("int f(int *p) { return *p++; }", [](auto count) {
    return count(ir::Op::ptr_add) == 1 && count(ir::Op::load) == 2;
  });
  verify("extern int number; int f(void) { return ++number; }", [](auto count) {
    return count(ir::Op::global) == 1 && count(ir::Op::load) == 1 && count(ir::Op::store) == 1;
  });
  verify("extern int number; int f(void) { return sizeof ++number + sizeof(number--); }", [](auto count) {
    return !count(ir::Op::global) && !count(ir::Op::load) && !count(ir::Op::store);
  });
  verify("int f(void) { bool flag = true; return ++flag; }", [](auto count) {
    return count(ir::Op::add) == 1 && count(ir::Op::tobool) == 1;
  });
  constexpr auto post = "int main(void) { int n = 3; return n++; }";
  constexpr auto pre = "int main(void) { int n = 3; return ++n; }";
  source(warm, file, post);
  const auto initial = image(warm);
  source(warm, file, pre);
  const auto changed = image(warm);
  check(initial && changed && initial != changed, "moving ++ changes the observable return value");
  constexpr std::string_view invalid = "int main(void) { const int n = 3; return ++n; }";
  source(warm, file, std::string(invalid));
  const auto& front = warm.get<pl::TuFront>(tu);
  check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == invalid.find("++") &&
        !image(warm), "a const edit diagnoses the update and suppresses native output");
  source(warm, file, pre);
  pl::Session cold;
  source(cold, file, pre);
  check(changed && image(warm) == changed && image(cold) == changed, "repair matches the cold prefix result");

  // C++ [expr.pre.incr] still yields a modifiable lvalue.
  constexpr auto assign = "int f(int n) { (++n) = 7; return n; }";
  pp::Config config;
  config.target = &ycxx::ast::x86_64_linux;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  warm.set_source(tu, "/c23-address/update.cpp", assign, "update.o", {}, config);
  const auto& cpp = warm.get<pl::Tu>({tu});
  check(cpp.errors.empty() && cpp.object, "C++ can store through the prefix result");
}

// N3096 §§6.5.13, 6.5.16, 6.8.6.4. The first call passes a null
// destination. Short-circuiting must bypass even its address evaluation.
void resident_indirect_store() {
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-address/indirect.c";
  const std::string initial =
      "bool place(int enabled, int *slot, int *count) { "
      "*count += 1; return enabled && (*slot = 42); }\n"
      "int main(void) { int n = 0, out; if (place(0, nullptr, &n)) return 1; "
      "if (!place(1, &out, &n)) return 2; return n == 2 ? out : 3; }\n";
  pl::Session warm;
  source(warm, file, initial);
  const auto first = image(warm);
  const auto& unit = warm.get<pl::TuUnit>(tu);
  check(first && unit.functions.size() == 2, "a Boolean result and indirect stores link through native C");
  if (unit.functions.size() != 2) return;
  const auto& lowered = warm.get<pl::FunctionIr>({tu, unit.functions.front().entity});
  check(lowered.body && ir::verify(*lowered.body), "verify the pointer round-trip helper");
  if (lowered.body) {
    const auto& graph = *lowered.body;
    const auto edges = graph.succs_of(graph.terminator(ir::BlockId{0}));
    const auto count = [&](ir::BlockId block, ir::Op op) {
      return std::ranges::count(graph.nodes_of(block), op, [&](auto id) { return graph.node(id).op; });
    };
    check(edges.size() == 2 && count(edges[0].target, ir::Op::load) == 1 &&
          count(edges[0].target, ir::Op::store) == 1 && !count(edges[1].target, ir::Op::load) &&
          !count(edges[1].target, ir::Op::store), "only the true edge loads the pointer and stores through it");
  }
  auto changed = initial;
  changed.replace(changed.find("42"), 2, "47");
  source(warm, file, changed);
  const auto edited = image(warm);
  check(first && edited && first != edited, "the indirect RHS edit changes the linked image");
  auto invalid = changed;
  invalid.insert(invalid.find("int *slot"), "const ");
  source(warm, file, invalid);
  const auto& front = warm.get<pl::TuFront>(tu);
  check(front.has_errors() && front.messages.size() == 1 &&
        front.messages.front().offset == invalid.find("= 47") && !image(warm),
        "const pointee blocks the assignment at its equals sign and removes stale output");
  source(warm, file, changed);
  pl::Session cold;
  source(cold, file, changed);
  check(edited && image(warm) == edited && image(cold) == edited,
        "repairing the pointed-to type restores the cold native image");
}

// #4462. N3096 §§6.3.2.1, 6.5.2.3 and 6.5.16.1. The const RHS
// receiver qualifies the link lvalue, not the record reached through it.
void record_link_edits() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/links/links.h";
  const std::string root =
      "#include \"links.h\"\nvoid splice(struct Link *a, const struct Link *b) { a->prev->next = b->next; }\n";
  const std::string original = "struct Link { int id; struct Link *prev; struct Link *next; };\n";
  const std::string moved = "struct Link { struct Link *next; int id; struct Link *prev; };\n";
  const std::string locked = "struct Link { struct Link *next; int id; const struct Link *prev; };\n";
  const auto inspect = [&](pl::Session& session, const std::string& header_text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::ExprStmt>(stmts[0].id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts[0].id).expr;
    const auto discarded = tree.get<ast::ImplicitConversion>(expr.id);
    if (discarded.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discarded.operand.id))
      return false;
    const auto store = tree.get<ast::ScalarAssign>(discarded.operand.id);
    const auto target = tree.get<ast::Member>(store.lhs.id);
    const auto read_link = tree.get<ast::ImplicitConversion>(target.object.id);
    const auto prev = tree.get<ast::Member>(read_link.operand.id);
    const auto read_rhs = tree.get<ast::ImplicitConversion>(store.rhs.id);
    const auto next = tree.get<ast::Member>(read_rhs.operand.id);
    const auto pointer = in.canonical(target.info.type);
    if (store.op != ast::AssignOp::assign || store.info.category != ast::ValueCategory::prvalue ||
        !ast::is_pointer(in, pointer) || in.canonical(store.computation) != pointer ||
        target.info.category != ast::ValueCategory::lvalue || !target.arrow || !prev.arrow || !next.arrow ||
        target.member != next.member || prev.member == next.member ||
        prev.field != (header_text == moved ? 2u : 1u) || next.field != (header_text == moved ? 0u : 2u) ||
        read_link.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read_link.info.type) != pointer ||
        read_rhs.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read_rhs.info.type) != pointer ||
        in.canonical(next.info.type) != ast::with_cv(pointer, ast::Cv::const_)) return false;
    const auto base = fn.body_offset + stmts[0].at + expr.at + discarded.operand.at;
    if (session.byte_offset(tu, {fn.item, base + store.lhs.at + 4}) != root.find("next =") ||
        session.byte_offset(tu, {fn.item, base + store.rhs.at + 2}) != root.rfind("next")) return false;
    const auto& front = session.get<pl::TuFront>(tu);
    if (!std::ranges::any_of(front.declared, [&](const auto& decl) {
          return decl.first == next.member && session.byte_offset(tu, decl.second) == header_text.find("next;");
        })) return false;
    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    unsigned reads = 0, writes = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      const auto op = graph.node(node).op;
      if (op != ir::Op::load && op != ir::Op::store) continue;
      const auto address = graph.value(graph.operands_of(node)[1]);
      if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::ptr_member) continue;
      if (op == ir::Op::load) ++reads;
      else ++writes;
    }
    return reads == 2 && writes == 1;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& session) {
        session.set_source(tu, "/links/splice.c", root, "splice.o", {}, config);
      };
      pl::Session warm;
      open(warm);
      const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
      warm.db().set<pp::FileContent>(pp::path_id(header), original);
      const auto before = object(warm);
      check(before && inspect(warm, original), "one nested assignment reads two links and writes one");
      for (const auto* text : {&moved, &locked, &original}) {
        pl::Session cold;
        open(cold);
        for (auto* session : {&warm, &cold}) {
          session->db().set<pp::FileContent>(pp::path_id(header), *text);
          if (text == &locked) {
            const auto& bad = session->get<pl::TuFront>(tu);
            check(bad.has_errors() && bad.messages.size() == 1 && !object(*session) &&
                  bad.messages.front().text == "C assignment requires a modifiable struct member" &&
                  bad.messages.front().offset == root.find("next =") && bad.messages.front().notes.size() == 1 &&
                  bad.messages.front().notes.front().source &&
                  bad.messages.front().notes.front().source->first.column == locked.find("next;") + 1,
                  "a const intermediate pointee disables the final store and cites the selected declaration");
          } else {
            const auto after = object(*session);
            check(after && (after == before) == (text == &original) && inspect(*session, *text),
                  "a link reorder changes field offsets and restoring the layout restores the object");
          }
        }
        check(object(warm) == object(cold), "resident and cold link edits agree through failure and repair");
      }
    }
  }
}

// #4461. Completing the pointee preserves the call ABI. Changing a
// formal's nominal type or dropping pointee const invalidates the call.
void void_record_forwarding() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  const std::string root = "#include \"jobs.h\"\n"
      "void relay(struct Job *at, const struct Job *job) { attach(job, at); }\n";
  const std::string opaque = "struct Job; void attach(const struct Job *, struct Job *);\n";
  const std::string complete = "struct Job { int id; }; void attach(const struct Job *, const struct Job *);\n";
  const std::string wrong = "struct Job; struct Other; void attach(const struct Job *, struct Other *);\n";
  const std::string loss = "struct Job; void attach(struct Job *, struct Job *);\n";
  const auto state_only = [](pl::Session& session) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.functions.size() != 1) return false;
    const auto& result = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!result.body || !ir::verify(*result.body)) return false;
    const auto& graph = *result.body;
    const auto ret = graph.terminator(ir::BlockId{0});
    if (graph.node(ret).op != ir::Op::ret || graph.operands_of(ret).size() != 1 ||
        std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
    for (auto node : graph.nodes_of(ir::BlockId{0}))
      if (graph.node(node).op == ir::Op::call)
        return graph.operands_of(node).size() == 3 && graph.results_of(node).size() == 1 &&
               graph.value(graph.results_of(node).front()).type == ir::Ty::state();
    return false;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto open = [&](pl::Session& session) {
        session.set_source(tu, "/jobs/relay.c", root, "relay.o", {}, config);
      };
      pl::Session warm;
      open(warm);
      for (const auto* text : {&opaque, &complete, &wrong, &loss, &opaque}) {
        pl::Session cold;
        open(cold);
        for (auto* session : {&warm, &cold}) {
          session->db().set<pp::FileContent>(pp::path_id("/jobs/jobs.h"), *text);
          const auto& front = session->get<pl::TuFront>(tu);
          const auto& native = session->get<pl::Tu>({tu});
          if (text == &wrong || text == &loss) {
            const auto at = root.rfind(text == &wrong ? "at)" : "job,");
            check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == at &&
                  !native.object, "the changed header invalidates the object at the mismatched argument");
          } else {
            check(!front.has_errors() && native.object && state_only(*session),
                  "forward both pointers in one direct void call and return without a value");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "cold and resident void calls agree through completion, conflicts and recovery");
      }
    }
  }
}

// N3096 §§6.8.3 and 6.8.6.4. Both paths end in a state-only return.
// No result value is manufactured for a discarded void call.
void void_definitions() {
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-address/notify.c";
  const auto program = [](std::string_view ending) {
    return std::format("void sink(int); void notify(void) {{ sink(4); sink(5); {} }}", ending);
  };
  const auto verify = [](pl::Session& session) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.functions.size() != 1) return false;
    const auto& result = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!result.body || !ir::verify(*result.body)) return false;
    const auto& graph = *result.body;
    const auto block = ir::BlockId{0};
    const auto end = graph.terminator(block);
    std::vector<ir::NodeId> calls;
    for (const auto node : graph.nodes_of(block))
      if (graph.node(node).op == ir::Op::call) calls.push_back(node);
    return calls.size() == 2 && graph.results_of(calls[0]).size() == 1 && graph.results_of(calls[1]).size() == 1 &&
           graph.operands_of(calls[1]).front() == graph.results_of(calls[0]).front() &&
           graph.node(end).op == ir::Op::ret && graph.operands_of(end).size() == 1 &&
           graph.operands_of(end).front() == graph.results_of(calls[1]).front();
  };
  pl::Session warm;
  source(warm, file, program(""));
  check(verify(warm) && warm.get<pl::Tu>({tu}).object, "fallthrough returns the state after both calls");
  source(warm, file, program("return 1;"));
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().offset == program("return 1;").find('1') && !warm.get<pl::Tu>({tu}).object,
        "an invalid value return invalidates the prior object at the expression");
  source(warm, file, program("return;"));
  pl::Session cold;
  source(cold, file, program("return;"));
  const auto& repaired = warm.get<pl::Tu>({tu});
  check(verify(warm) && verify(cold) && repaired.object && repaired.object == cold.get<pl::Tu>({tu}).object,
        "a bare return restores the ordered calls and agrees with a cold native build");
}

// N3096 §§6.3.2.2, 6.5.15, 6.8.3 and [expr.cond] (#4324).
// Only the selected call runs. Neither arm supplies a scalar to the join.
void conditional_void_calls() {
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-address/route.c";
  constexpr auto header = "/c23-address/actions.h";
  const std::string declarations = "void left(void); void right(void);\n";
  const std::string body = "void route(int flag) { flag ? left() : right(); }\n";
  const auto text = "#include \"actions.h\"\n" + body;
  const auto edit = [&](pl::Session& session, std::string contents) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(contents));
  };
  const auto verify = [](pl::Session& session) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& result = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!result.body || !ir::verify(*result.body)) return false;
    const auto& graph = *result.body;
    const auto branch = graph.terminator(ir::BlockId{0});
    const auto edges = graph.succs_of(branch);
    if (graph.node(branch).op != ir::Op::cond_br || edges.size() != 2 || edges[0].target == edges[1].target ||
        std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 2) return false;
    const auto arm = [&](ir::BlockId block, std::string_view name) {
      const auto callee = std::ranges::find(unit.entities, name, &pl::Entity::name);
      if (callee == unit.entities.end()) return false;
      for (const auto id : graph.nodes_of(block)) {
        if (graph.node(id).op != ir::Op::call) continue;
        const auto results = graph.results_of(id);
        const auto exits = graph.succs_of(graph.terminator(block));
        return results.size() == 1 && graph.value(results.front()).type == ir::Ty::state() &&
               !graph.imms_of(id).empty() && graph.imms_of(id).front() == std::to_underlying(callee->id) &&
               exits.size() == 1 && std::ranges::equal(graph.args_of(exits.front()), results);
      }
      return false;
    };
    const auto yes = graph.succs_of(graph.terminator(edges[0].target));
    const auto no = graph.succs_of(graph.terminator(edges[1].target));
    return arm(edges[0].target, "left") && arm(edges[1].target, "right") &&
           yes.size() == 1 && no.size() == 1 && yes.front().target == no.front().target;
  };
  pl::Session warm, cold, cpp;
  source(warm, file, text);
  edit(warm, declarations);
  const auto first = warm.get<pl::Tu>({tu}).object;
  check(first && verify(warm), "the true and false edges each call only their own state-only action");
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  config.target = &ycxx::ast::x86_64_linux;
  cpp.set_source(tu, "/c23-address/route.cpp", "extern \"C\" { " + declarations + body + " }",
                 "local-address.o", {}, config);
  check(verify(cpp) && cpp.get<pl::Tu>({tu}).object, "C++ uses the same branch and void call shape");

  edit(warm, "void left(void); int right(void);\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().offset == text.find('?') &&
        !warm.get<pl::Tu>({tu}).object, "changing one result type diagnoses mixed arms at the question mark");
  edit(warm, declarations);
  source(cold, file, text);
  edit(cold, declarations);
  check(first && verify(warm) && verify(cold) && warm.get<pl::Tu>({tu}).object == first &&
        cold.get<pl::Tu>({tu}).object == first, "repair restores the cold conditional and its native object");
}

// N3096 §§6.3.1.1, 6.5.2.1, 6.5.15 and [conv.prom], [expr.sub], [expr.cond].
// Both languages evaluate the byte load only on the selected path. Its
// unsigned extension is independent of the target's plain-char signedness.
void conditional_byte_load() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  const auto verify = [](pl::Session& session) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.functions.size() != 1) return false;
    const pl::FnKey key{tu, unit.functions.front().entity};
    const auto& generated = session.get<pl::FunctionIr>(key);
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    if (std::ranges::count(graph.nodes, ir::Op::ptr_add, &ir::Node::op) != 1 ||
        std::ranges::count(graph.nodes, ir::Op::cond_br, &ir::Node::op) != 1) return false;
    const auto& result = session.get<pl::Lower>(key);
    if (!result.body) return false;
    const auto& lowered = result.body->f;
    unsigned loads = 0, extensions = 0;
    for (std::uint32_t i = 0; i < lowered.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      const auto& node = lowered.node(id);
      if (node.op == l2::Op::load && node.nres && lowered.type(lowered.result(id)) == l2::Type::i8) {
        if (node.block == 0) return false;
        ++loads;
      }
      if (node.op != l2::Op::zext || node.nres != 1 || lowered.operands_of(id).size() != 1) continue;
      const auto operand = lowered.operands_of(id).front();
      if (lowered.type(operand) == l2::Type::i8 && lowered.type(lowered.result(id)) == l2::Type::i32 &&
          !lowered.value(operand).param && lowered.nodes[lowered.value(operand).def].op == l2::Op::load)
        ++extensions;
    }
    return loads == 1 && extensions == 1;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const bool cpp : {false, true}) {
      pl::Session session;
      pp::Config config;
      config.target = target;
      config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      const auto text = std::format("{}int pick(int flag, const unsigned char *p) {{ return flag ? p[1] : 7; }}",
                                    cpp ? "extern \"C\" " : "");
      session.set_source(tu, cpp ? "/c23-address/pick.cpp" : "/c23-address/pick.c", text, "pick.o", {}, config);
      check(verify(session), text);
    }
  }
}

// N3096 §§6.3.1.2–3, 6.5.4, 6.7.10 and [conv.integral], [conv.bool].
// Trace the initializer from wide arithmetic through the explicit cast
// and the implicit conversion to the local's int type in both languages.
void integer_casts() {
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  using T = l2::Type;
  using Op = l2::Op;
  struct Case {
    std::string_view spelling;
    T intermediate;
    Op extension;
  };
  const auto matches = [](const l2::Function& f, Case test) {
    for (std::uint32_t i = 0; i < f.nodes.size(); ++i) {
      const auto id = ir::NodeId(i);
      if (f.node(id).op != test.extension || f.type(f.result(id)) != T::i32) continue;
      const auto narrow = f.operands_of(id).front();
      if (f.type(narrow) != test.intermediate || f.value(narrow).param) continue;
      const auto conversion = ir::NodeId(f.value(narrow).def);
      if (test.intermediate == T::i1) {
        if (f.node(conversion).op != Op::icmp || f.imms_of(conversion).empty() ||
            f.imms_of(conversion).front() != std::to_underlying(ir::Pred::ne)) continue;
      } else if (f.node(conversion).op != Op::trunc) continue;
      const auto source = f.operands_of(conversion).front();
      if (f.type(source) == T::i64 && !f.value(source).param && f.nodes[f.value(source).def].op == Op::add)
        return true;
    }
    return false;
  };
  for (const auto test : {Case{"signed char", T::i8, Op::sext}, Case{"unsigned char", T::i8, Op::zext},
                          Case{"short", T::i16, Op::sext}, Case{"unsigned short", T::i16, Op::zext},
                          Case{"bool", T::i1, Op::zext}}) {
    for (const bool cpp : {false, true}) {
      pl::Session session;
      pp::Config config;
      config.target = &ycxx::ast::x86_64_linux;
      config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      const auto text = std::format("{}int probe(unsigned long x) {{ int n = ({})(x + 4294967296UL); return n; }}",
                                    cpp ? "extern \"C\" " : "", test.spelling);
      session.set_source(tu, cpp ? "cast.cpp" : "cast.c", text, "cast.o", {}, config);
      const auto& unit = session.get<pl::TuUnit>(tu);
      check(unit.functions.size() == 1, text);
      if (unit.functions.size() != 1) continue;
      const pl::FnKey key{tu, unit.functions.front().entity};
      const auto& generated = session.get<pl::FunctionIr>(key);
      const auto& lowered = session.get<pl::Lower>(key);
      check(generated.body && ir::verify(*generated.body) && lowered.body && matches(lowered.body->f, test), text);
    }
  }
}

// #3755 and #3769. N3096 §§6.5.2.2 and 6.8.6.4. System V AMD64 ABI §3.2.3,
// AAPCS64 §§6.8–6.9. Keep the complete unsigned long value on these LP64 targets.
void resident_wide_forwarding() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-forward/wrappers.c";
  constexpr auto header = "/c23-forward/api.h";
  const std::string text =
      "#include \"api.h\"\n"
      "static inline Count relay(Handle p, Count n) { return limit(p, n); }\n"
      "Count bound(Handle stream, Count source_len) { return relay(stream, source_len); }\n"
      "Count probe(Handle p) { return relay(p, WIDE); }\n"
      "int pack(unsigned char *dst, Count *len, const unsigned char *src, Count n) {\n"
      "    return encode(dst, len, src, n);\n}\n";
  std::string original =
      "typedef unsigned long Count; typedef struct Stream *Handle; struct Other;\n"
      "Count limit(struct Stream *, unsigned long);\n"
      "int encode(unsigned char *, Count *, const unsigned char *, Count);\n"
      "#define WIDE 0x100000007UL\n";
  auto changed = original;
  changed.replace(changed.find("0x1"), 3, "0x2");
  auto wrong_tag = changed;
  wrong_tag.replace(wrong_tag.find("Stream *,"), 6, "Other");
  auto wrong_cv = changed;
  wrong_cv.erase(wrong_cv.find("const "), 6);
  const auto inspect = [&](pl::Session& session, std::uint64_t expected) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed) return false;
    auto& in = session.interners();
    const auto wide = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto& tree = in.ast;
    for (std::string_view name : {"bound", "probe"}) {
      const auto entity = std::ranges::find(unit.entities, name, &pl::Entity::name);
      if (entity == unit.entities.end()) return false;
      const auto fn = std::ranges::find_if(unit.functions, [&](const auto& f) { return f.entity == entity->id; });
      if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree)) return false;
      const auto statements = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
      if (statements.size() != 1 || !tree.is<ast::Return>(statements[0].id)) return false;
      const auto value = tree.get<ast::Return>(statements[0].id).value;
      if (!tree.is<ast::Call>(value.id)) return false;
      const auto args = tree.children(tree.get<ast::Call>(value.id).args);
      if (args.size() != 2) return false;
      const auto offset = fn->body_offset + statements[0].at + value.at + args[1].at;
      if (session.byte_offset(tu, {fn->item, offset}) != text.rfind(name == "bound" ? "source_len" : "WIDE"))
        return false;
      if (name == "probe") {
        if (!tree.is<ast::Literal>(args[1].id)) return false;
        const auto number = tree.get<ast::Literal>(args[1].id);
        if (number.info.type != wide || ast::int_bits(in, number.value) != ast::Bits128{expected, 0}) return false;
      }
      const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
      if (!lowered.body || !ir::verify(*lowered.body)) return false;
      const auto& graph = *lowered.body;
      const auto ret = graph.terminator(ir::BlockId{0});
      if (graph.node(ret).op != ir::Op::ret || graph.operands_of(ret).size() != 2) return false;
      const auto result = graph.operands_of(ret).back();
      if (graph.value(result).type != ir::Ty::of(wide) || graph.value(result).param) return false;
      const auto call = ir::NodeId(graph.value(result).def);
      if (graph.node(call).op != ir::Op::call || graph.operands_of(call).size() != 3 ||
          graph.value(graph.operands_of(call).back()).type != ir::Ty::of(wide) ||
          std::ranges::any_of(graph.nodes, [](const auto& node) { return node.op == ir::Op::iconv; })) return false;
    }
    return true;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, text, "wrappers.o", {}, config);
      const auto edit = [&](pl::Session& session, const std::string& contents) {
        session.db().set<pp::FileContent>(pp::path_id(header), contents);
      };
      edit(warm, original);
      const auto initial = warm.get<pl::Tu>({tu}).object;
      check(initial && inspect(warm, 0x100000007ULL), "preserve wide operands, direct return and macro use sites");
      for (const auto* contents : {&changed, &wrong_tag, &wrong_cv, &original}) {
        pl::Session cold;
        cold.set_source(tu, file, text, "wrappers.o", {}, config);
        for (auto* session : {&warm, &cold}) {
          edit(*session, *contents);
          const auto& front = session->get<pl::TuFront>(tu);
          const auto& result = session->get<pl::Tu>({tu});
          if (contents == &wrong_tag || contents == &wrong_cv) {
            const auto site = contents == &wrong_tag ? text.find("p, n)") : text.rfind("src, n)");
            check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == site &&
                  !result.object, "a tag or pointee qualifier mismatch diagnoses the argument and invalidates output");
          } else {
            const bool restored = contents == &original;
            check(initial && !front.has_errors() && result.object && (result.object == initial) == restored &&
                  inspect(*session, restored ? 0x100000007ULL : 0x200000007ULL),
                  "changing only the upper word alters native code and repair restores the wide relay");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "resident and cold wrapper objects agree through header edits and recovery");
      }
    }
  }
}

// N3096 §§6.3.1.2–3, 6.5.2.2, 6.8.6.4 and [conv.bool], [conv.integral].
// Compare the conversion function in shared L1. For calls, verify the
// declared types before lowering and the incoming ABI width afterwards.
void narrow_abi() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  using B = ast::Builtin;
  using T = l2::Type;
  struct Case { const char* spelling; B kind; T width; };
  for (const auto test : {Case{"char", B::char_, T::i8}, Case{"signed char", B::signed_char, T::i8},
                          Case{"unsigned char", B::unsigned_char, T::i8}, Case{"short", B::short_, T::i16},
                          Case{"unsigned short", B::unsigned_short, T::i16}, Case{"bool", B::bool_, T::i1}}) {
    pl::Session session;
    const auto text = std::format("{0} narrow(unsigned long n) {{ return n; }} {0} relay({0}); "
                                  "int bridge(unsigned long n) {{ relay(n); return relay(n); }}", test.spelling);
    const auto lower = [&](pl::TuId id, bool cpp) -> std::string {
      pp::Config config;
      config.target = &ast::x86_64_linux;
      config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      session.set_source(id, cpp ? "bridge.cpp" : "bridge.c", cpp ? "extern \"C\" { " + text + " }" : text,
                         "bridge.o", {}, config);
      const auto& unit = session.get<pl::TuUnit>(id);
      if (unit.functions.size() != 2) return {};
      const auto type = ast::builtin(session.interners(), test.kind);
      const auto narrow = std::ranges::find(unit.entities, std::string_view("narrow"), &pl::Entity::name);
      const auto bridge = std::ranges::find(unit.entities, std::string_view("bridge"), &pl::Entity::name);
      if (narrow == unit.entities.end() || bridge == unit.entities.end()) return {};
      const auto& leaf = session.get<pl::FunctionIr>({id, narrow->id});
      if (!leaf.body || !ir::verify(*leaf.body)) return {};
      const auto& result = *leaf.body;
      const auto ret = result.terminator(ir::BlockId{0});
      if (result.node(ret).op != ir::Op::ret || result.operands_of(ret).size() != 2) return {};
      const auto value = result.operands_of(ret).back();
      const auto conversion = test.kind == B::bool_ ? ir::Op::tobool : ir::Op::iconv;
      check(result.value(value).type == ir::Ty::of(type) && !result.value(value).param &&
            result.nodes[result.value(value).def].op == conversion, text);
      const pl::FnKey key{id, bridge->id};
      const auto& caller = session.get<pl::FunctionIr>(key);
      if (!caller.body || !ir::verify(*caller.body)) return {};
      const auto& graph = *caller.body;
      unsigned calls = 0;
      for (const auto node : graph.nodes_of(ir::BlockId{0})) {
        if (graph.node(node).op != ir::Op::call) continue;
        ++calls;
        const auto args = graph.operands_of(node);
        const auto values = graph.results_of(node);
        check(args.size() == 2 && values.size() == 2 && graph.value(args.back()).type == ir::Ty::of(type) &&
              graph.value(values.back()).type == ir::Ty::of(type), "a discarded call retains its result ABI");
      }
      check(calls == 2, text);
      const auto& lowered = session.get<pl::Lower>(key);
      if (!lowered.body) return {};
      // System V AMD64 ABI §3.2.3. Ignore unspecified bits above the
      // declared width, even for a Boolean whose value occupies bit zero.
      const auto& f = lowered.body->f;
      bool truncated = false;
      for (std::uint32_t i = 0; i < f.nodes.size(); ++i) {
        const auto n = ir::NodeId(i);
        if (f.node(n).op != l2::Op::trunc || f.type(f.result(n)) != test.width) continue;
        const auto incoming = f.operands_of(n).front();
        if (f.type(incoming) == T::i32 && !f.value(incoming).param &&
            f.nodes[f.value(incoming).def].op == l2::Op::call) truncated = true;
      }
      check(truncated, text);
      return pl::FunctionIr::show(leaf);
    };
    const auto c = lower(tu, false);
    const auto cpp = lower(pl::TuId{1}, true);
    check(!c.empty() && c == cpp, text);
  }
}

// #4610. N3096 §§6.2.1, 6.6, 6.7.2.2, 6.7.6.2 and 6.7.8.
// The completed declarator starts the new binding, not the identifier token.
void enumerator_array_bounds() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/local-bounds/width.h";
  constexpr auto file = "/local-bounds/use.c";
  const std::string root = "#include \"width.h\"\n"
      "void scratch(void) { int i, j, a[1 + Width], b[Width + 1]; }\n"
      "unsigned long stride(void) { typedef int Word; Word matrix[2][Width]; return sizeof matrix[0]; }\n"
      "int alias(void) { typedef int Row[Width]; Row r = {7}; return r[0]; }\n"
      "void point(void) { int Width[Width]; }\n";
  const std::string first = "enum { Width = 3 };\n";
  const std::string moved = "\n  enum { Width = 7 };\n";
  const std::string zero = "enum { Width = 0 };\n";
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 4) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto width = layout == first ? 3u : 7u;
    const auto size = [&](unsigned n) { return ast::int_value(in, target, target.size_type, n); };
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto row = ast::array_of(in, target, integer, size(width));
    const auto plus_one = ast::array_of(in, target, integer, size(width + 1));
    const auto matrix = ast::array_of(in, target, row, size(2));
    for (unsigned i = 0; i < 4; ++i) {
      const auto& fn = unit.functions[i];
      const auto locals = in.seqs.elements(fn.body.locals);
      if (i == 0) {
        if (locals.size() != 4 || locals[2].type != plus_one || locals[3].type != plus_one) return false;
      } else if (locals.size() != 1 || in.canonical(locals[0].type) != (i == 1 ? matrix : row)) return false;
      if (i == 1) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (statements.empty() || !tree.is<ast::Return>(statements.back().id)) return false;
        const auto result = tree.get<ast::Return>(statements.back().id).value;
        if (!tree.is<ast::Literal>(result.id) || tree.get<ast::Literal>(result.id).value != size(4 * width))
          return false;
      }
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
    }
    for (auto pos : {root.find("Width]"), root.find("Width +"), root.find("Width]; return sizeof"),
                     root.find("Width]; Row"), root.rfind("Width]")}) {
      if (pos == std::string::npos) return false;
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(pos)});
      if (!site || site->path != header || site->offset != layout.find("Width")) return false;
    }
    const auto name = static_cast<ast::u32>(root.find("Width["));
    const auto declaration = s.get<pl::DefinitionAt>({tu, pp::path_id(file), name});
    return !declaration || declaration->path != header;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&first, &moved, &zero, &moved, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &zero)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("Width]; return sizeof"), "zero inner extent at use");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, *text),
                  "block bounds, aliases, stride and declaration sites track the visible enumerator");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "fixed bound changes and recovery match cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/local-bounds/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
      check(!cpp.get<pl::TuFront>(tu).has_errors() && cpp.get<pl::Tu>({tu}).object,
            "C++ also binds the outer enumerator before the local declarator is complete");
    }
  }
  pl::Session s;
  source(s, file, "enum { Width = 4096 }; void f(void) { int a[Width]; }");
  check(!s.get<pl::TuFront>(tu).has_errors(), "an enumerator can supply the last valid automatic extent");
  // The first three are variable bounds, outside fixed-array support.
  for (const auto& text : {first + "void f(int Width) { int a[Width]; }",
                           first + "void f(void) { int Width = 2, a[Width]; }",
                           first + "void f(int n) { int a[Width ? 2 : n]; }",
                           std::string("enum { Width = 4097 }; void f(void) { int a[Width]; }"),
                           std::string("void f(void) { int a[Width]; } enum { Width = 3 };")}) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.find(text.contains("n]") ? "n]" : "Width]"), text);
  }
}

// #4601. N3096 §§6.2.1, 6.5.1, 6.7.2.2, 6.8.4.1 and 6.8.5.
// The enclosing result type has no bearing on a controlling expression.
void enumerator_conditions() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/conditions/bounds.h";
  constexpr auto file = "/conditions/use.c";
  const std::string body =
      "  if (i == Limit) ++i; while (i < Limit) ++i;\n"
      "  do { --i; } while (i > Floor); for (int j = 0; j <= Limit; ++j) ++i;\n"
      "  { int Limit = 2; if (i < Limit) ++i; } if (i == Limit) --i;\n";
  const auto root = "#include \"bounds.h\"\nvoid step(int i) {\n" + body +
                    "}\nint control(int i) {\n" + body + "  return i; }\n";
  const std::string initial = "enum Bounds { Floor = 1, Limit = 3 };\n";
  const std::string edited = "\nenum Bounds { Floor = 1, Limit = 7 };\n";
  const std::string missing = "enum Bounds { Floor = 1, Other = 7 };\n";
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto limit = layout == initial ? 3 : 7;
    const auto comparison = [&](ast::Child cond, ast::BinaryOp op, std::optional<int> expected) {
      if (!tree.is<ast::ImplicitConversion>(cond.id)) return false;
      const auto truth = tree.get<ast::ImplicitConversion>(cond.id);
      if (truth.conversion != ast::ConversionKind::boolean ||
          !tree.is<ast::ImplicitConversion>(truth.operand.id)) return false;
      const auto result = tree.get<ast::ImplicitConversion>(truth.operand.id);
      if (result.info.type != integer || !tree.is<ast::Binary>(result.operand.id)) return false;
      const auto cmp = tree.get<ast::Binary>(result.operand.id);
      if (cmp.op != op) return false;
      if (!expected) {
        if (!tree.is<ast::ImplicitConversion>(cmp.rhs.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cmp.rhs.id);
        return read.conversion == ast::ConversionKind::lvalue_to_rvalue && tree.is<ast::LocalRef>(read.operand.id) &&
               tree.get<ast::LocalRef>(read.operand.id).local == 2;
      }
      if (!tree.is<ast::Literal>(cmp.rhs.id)) return false;
      const auto value = tree.get<ast::Literal>(cmp.rhs.id);
      return value.info.type == integer && value.value == ast::int_value(in, target, integer, *expected);
    };
    for (const auto& fn : unit.functions) {
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body) || !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() < 6 || !tree.is<ast::If>(stmts[0].id) || !tree.is<ast::While>(stmts[1].id) ||
          !tree.is<ast::Do>(stmts[2].id) || !tree.is<ast::For>(stmts[3].id) || !tree.is<ast::If>(stmts[5].id) ||
          !comparison(tree.get<ast::If>(stmts[0].id).condition, ast::BinaryOp::eq, limit) ||
          !comparison(tree.get<ast::While>(stmts[1].id).condition, ast::BinaryOp::lt, limit) ||
          !comparison(tree.get<ast::Do>(stmts[2].id).condition, ast::BinaryOp::gt, 1) ||
          !comparison(tree.get<ast::For>(stmts[3].id).condition, ast::BinaryOp::le, limit) ||
          !comparison(tree.get<ast::If>(stmts[5].id).condition, ast::BinaryOp::eq, limit)) return false;
      if (!tree.is<ast::Compound>(stmts[4].id)) return false;
      const auto block = tree.children(tree.get<ast::Compound>(stmts[4].id).stmts);
      if (block.size() != 2 || !tree.is<ast::If>(block[1].id) ||
          !comparison(tree.get<ast::If>(block[1].id).condition, ast::BinaryOp::lt, std::nullopt)) return false;
    }
    for (auto start : {root.find(body), root.rfind(body)}) {
      const auto site = [&](std::size_t pos) {
        return s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(start + pos)});
      };
      const auto hidden = site(body.find("Limit)", body.find("int Limit")));
      if (hidden && hidden->path == header) return false;
      for (auto pos : {body.find("Limit"), body.find("Floor"), body.rfind("Limit")}) {
        const auto found = site(pos);
        if (!found || found->path != header || found->offset != layout.find(body.substr(pos, 5))) return false;
      }
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&initial, &edited, &missing, &edited, &initial}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("Limit"), "missing bound at the first void condition");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, *text),
                  "typed if, while, do and for bounds in void and int bodies track visible declarations");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "condition header changes and restoration agree cold and resident");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/conditions/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), edited);
      check(!cpp.get<pl::TuFront>(tu).has_errors() && cpp.get<pl::Tu>({tu}).object,
            "the same four control forms and block hiding compile in C++");
    }
  }
  pl::Session s;
  const auto reject = [&](const std::string& text, std::string_view marker) {
    source(s, file, text);
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(marker), text);
  };
  reject("void f(int i) { if (i < Later) ++i; } enum { Later = 3 };", "Later)");
  reject("void f(int i) { { int End = 4; ++End; } while (i < End) ++i; }", "End)");
  reject("enum Fixed : int { Bound = 4 }; void f(int i) { if (i == Bound) ++i; }", "Bound)");
  // Case constants and return expressions retain their separate restrictions.
  reject(initial + "void f(int i) { switch (i) { case Limit: break; } }", "Limit");
  source(s, file, initial + "int take(unsigned long); int f(void) { return take(Limit); }");
  check(s.get<pl::Tu>({tu}).object.has_value(), "a visible enumerator converts to the unsigned long parameter");
  reject(initial + "unsigned long f(void) { return Limit; }", "Limit");
}

// #4716. N3096 §§6.2.1, 6.3.1.3, 6.5.2.2, 6.5.5 and 6.7.2.2.
void integer_enumerator_arguments() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/integer-args/use.c";
  constexpr auto header = "/integer-args/limits.h";
  const std::string prototype = "int space(unsigned long, unsigned char, unsigned int);\n";
  const std::string first = "enum Bounds { Span = 5, Offset = 259, Bias = -7 };\n";
  const std::string changed = "\nenum Bounds { Span = 11, Offset = 259, Bias = -7 };\n";
  const std::string missing = "enum Bounds { Other = 11, Offset = 259, Bias = -7 };\n";
  const std::string include = "#include \"limits.h\"\n";
  const std::string call = "return space(sizeof(int) * Span, Offset, Bias); }";
  const auto root = include + "int dispatch(void) { " + call;
  const auto hidden = include + "int dispatch(int Span) { " + call;
  const auto wrong = include + "int dispatch(int *Span) { " + call;
  const auto later = root + "\nenum { Span = 7 };\n";
  const auto conditional = include + "int f(int n) { return space(n ? Span : Offset, 2, Bias); }";
  const auto unselected = include + "int f(void) { return space(1 ? Span : Unknown, 2, Bias); }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& text,
                           const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::Call>(result.id)) return false;
    const auto args = tree.children(tree.get<ast::Call>(result.id).args);
    if (args.size() != 3 || !tree.is<ast::Binary>(args[0].id)) return false;
    const auto product = tree.get<ast::Binary>(args[0].id);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const std::array formals{ast::builtin(in, ast::Builtin::unsigned_long),
                             ast::builtin(in, ast::Builtin::unsigned_char), ast::builtin(in, ast::Builtin::unsigned_int)};
    if (product.op != ast::BinaryOp::mul || product.info.type != formals[0] ||
        !tree.is<ast::Literal>(product.lhs.id) ||
        tree.get<ast::Literal>(product.lhs.id).value != ast::int_value(in, target, formals[0], 4)) return false;
    const std::array values{layout == first ? 5 : 11, 259, -7};
    constexpr std::array names{"Span", "Offset", "Bias"};
    const auto base = fn.body_offset + stmts.front().at + result.at;
    for (unsigned i = 0; i < args.size(); ++i) {
      const auto operand = i ? args[i] : product.rhs;
      if (!tree.is<ast::ImplicitConversion>(operand.id)) return false;
      const auto cast = tree.get<ast::ImplicitConversion>(operand.id);
      const auto use = text.rfind(names[i]);
      const auto at = base + args[i].at + (i ? 0 : product.rhs.at) + cast.operand.at;
      if (cast.conversion != ast::ConversionKind::integral || cast.info.type != formals[i] ||
          s.byte_offset(tu, {fn.item, at}) != use) return false;
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(use)});
      if (!i && text == hidden) {
        if ((site && site->path == header) || !tree.is<ast::ImplicitConversion>(cast.operand.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cast.operand.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(read.operand.id) ||
            tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;
      } else {
        if (!site || site->path != header || site->offset != layout.find(names[i]) ||
            !tree.is<ast::Literal>(cast.operand.id)) return false;
        const auto literal = tree.get<ast::Literal>(cast.operand.id);
        if (literal.info.type != integer || literal.value != ast::int_value(in, target, integer, values[i])) return false;
      }
    }
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& graph = *generated.body;
    if (std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
    const auto node = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
    const auto inputs = graph.operands_of(node);
    if (inputs.size() != 4) return false;
    for (unsigned i = 0; i < formals.size(); ++i) {
      const auto arg = graph.value(inputs[i + 1]);
      if (arg.param || arg.type != ir::Ty::of(formals[i]) ||
          graph.node(ir::NodeId(arg.def)).op != (i ? ir::Op::iconv : ir::Op::mul)) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session cold;
        for (auto* s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout + prototype);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (error.empty())
            check(object(*s) && (text == conditional || inspect(*s, *target, text, layout)), text);
          else
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.rfind(error), text);
        }
        check(object(warm) == object(cold), "enumerator argument conversions agree cold and resident");
      };
      verify(root, first);
      const auto before = object(warm);
      verify(root, changed);
      check(before && before != object(warm), "the edited Span changes the unsigned long product");
      verify(hidden, changed);
      const auto shadowed = object(warm);
      verify(hidden, missing);
      check(shadowed && shadowed == object(warm), "removing a hidden enumerator leaves the parameter read intact");
      verify(root, missing, "Span");
      verify(later, missing, "Span,");
      verify(wrong, first, "Span,");
      verify(conditional, first);
      verify(unselected, first, "Unknown");
      verify(root, first);
      check(before && object(warm) == before, "repair restores all three ABI arguments");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), first + prototype);
      cpp.set_source(tu, "/integer-args/use.cpp", root, "use.o", {}, config);
      check(object(cpp).has_value(), "C++ promotes and converts ordinary enumerators for the same prototype");
    }
  }
}

// #4588. N3096 §§6.2.1, 6.5.1, 6.5.15, 6.5.16 and 6.7.2.2.
// The two uses of Bias name the file enumerator; the third is a parameter.
void enumerator_assignment_operands() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/enum-store/expr.h";
  constexpr auto file = "/enum-store/use.c";
  const std::string root = "#include \"expr.h\"\n"
      "int apply(const struct Expr *e, int *out, int n) { *out = e->op == Add ? Bias : n; return n; }\n"
      "int scatter(unsigned int *out, int n) { *out = n = Bias; return n; }\n"
      "int shadow(int *out, int Bias) { *out = Bias; return 0; }\n";
  const std::string first = "enum Op { Add = 2, Bias = 2 }; struct Expr { enum Op op; };\n";
  const std::string edited = "\nenum Op { Add = 3, Bias = -7 }; struct Expr { enum Op op; };\n";
  const std::string missing = "enum Op { Add = 2, Base = 2 }; struct Expr { enum Op op; };\n";
  const auto inspect = [&](pl::Session& s, const auto& target, const std::string& layout, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 3) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    for (unsigned i = 0; i != 3; ++i) {
      const auto& fn = unit.functions[i];
      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      // The pointer destination has the same stored type in both languages,
      // independent of the language-specific value category of assignment.
      const auto& graph = *generated.body;
      unsigned indirect = 0;
      for (ast::u32 n = 0; n < graph.nodes.size(); ++n) {
        if (graph.nodes[n].op != ir::Op::store) continue;
        const auto inputs = graph.operands_of(ir::NodeId(n));
        const auto destination = graph.value(inputs[1]);
        if (destination.param || graph.node(ir::NodeId(destination.def)).op != ir::Op::load) continue;
        if (graph.value(inputs.back()).type != ir::Ty::of(i == 1 ? word : integer)) return false;
        ++indirect;
      }
      if (indirect != 1) return false;
      if (cpp) continue;
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
      const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
      if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
      const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
      if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
        return false;
      const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
      if (store.info.category != ast::ValueCategory::prvalue || store.info.type != (i == 1 ? word : integer))
        return false;
      auto at = fn.body_offset + stmts.front().at + expr.at + discard.operand.at + store.rhs.at;
      auto id = store.rhs.id;
      if (i == 0) {
        if (!tree.is<ast::Conditional>(id)) return false;
        const auto choice = tree.get<ast::Conditional>(id);
        if (choice.info.type != integer) return false;
        at += choice.then_.at;
        id = choice.then_.id;
      } else if (i == 1) {
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto cast = tree.get<ast::ImplicitConversion>(id);
        if (cast.conversion != ast::ConversionKind::integral || cast.info.type != word ||
            !tree.is<ast::ScalarAssign>(cast.operand.id)) return false;
        const auto inner = tree.get<ast::ScalarAssign>(cast.operand.id);
        if (inner.info.type != integer || inner.info.category != ast::ValueCategory::prvalue) return false;
        at += cast.operand.at + inner.rhs.at;
        id = inner.rhs.id;
      } else {
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(read.operand.id) ||
            tree.get<ast::LocalRef>(read.operand.id).local != 1) return false;
        continue;
      }
      if (!tree.is<ast::Literal>(id) || tree.width(id) != 1 ||
          s.byte_offset(tu, {fn.item, at}) != root.find(i ? "Bias;" : "Bias :")) return false;
      const auto literal = tree.get<ast::Literal>(id);
      if (literal.info.type != integer || literal.value != ast::int_value(in, target, integer, layout == first ? 2 : -7))
        return false;
    }
    if (cpp) return true;
    for (const auto spelling : {"Add", "Bias :", "Bias;"}) {
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find(spelling))});
      if (!site || site->path != header || site->offset != layout.find(spelling[0] == 'A' ? "Add" : "Bias")) return false;
    }
    const auto hidden = s.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.rfind("Bias"))});
    return !hidden || hidden->path != header;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto text : {&first, &edited, &missing, &edited, &first}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *text);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing)
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.find("Bias"), "missing enumerator in a conditional store");
          else
            check(!front.has_errors() && native.object && inspect(*s, *target, *text, false),
                  "typed enumerator references survive chained conversion and respect parameter hiding");
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "enumerator value edits and recovery match cold compilation");
      }
      // In both languages the inner destination is int and only the outer
      // assignment converts the stored negative value to unsigned int.
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/enum-store/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), edited);
      check(inspect(cpp, *target, edited, true), "C++ lowers the conditional and chained stores with signed Bias");
    }
  }
  pl::Session s;
  const std::string late = "int f(int *p) { *p = Later; return 0; } enum { Later = 4 };";
  source(s, file, late);
  const auto& front = s.get<pl::TuFront>(tu);
  check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
        front.messages.front().offset == late.find("Later"), "assignment lookup cannot see a later enumerator");
}

// #4701. N3096 §§6.2.1, 6.3.1.1, 6.5.2.1, 6.5.10, 6.5.16.1 and 6.7.2.2.
void enumerator_subscripts() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto header = "/subscript/width.h";
  constexpr auto file = "/subscript/use.c";
  const std::string initial = "enum Bounds { Width = 8 };\n";
  const std::string edited = "\nenum Bounds { Other = 2, Width = 32 };\n";
  const std::string missing = "enum Bounds { Other = 2 };\n";
  const std::string start = "#include \"width.h\"\nvoid write_slot(short *p, int i, int n";
  const std::string store = "p[i & (Width - 1)] = (short)n;";
  const auto root = start + ") { " + store + " }";
  const auto shadow = start + ", int Width) { " + store + " }";
  const auto increment = start + ") { p[i++ & (Width - 1)] = (short)n; }";
  const auto nested = start + ") { { int Width = 4; " + store + " } " + store + " }";
  const auto conditional = start + ") { p[i ? Width : 2] = (short)n; }";
  const auto unselected = start + ") { p[0 ? Missing : Width] = (short)n; }";
  const auto later = root + "\nenum { Width = 8 };";
  const auto control = start + ") { p[i & (Width - 1)] = static_cast<short>(n); }";
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& layout,
                           const std::string& text) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto narrow = ast::builtin(in, ast::Builtin::short_);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 1 || !tree.is<ast::ExprStmt>(stmts[0].id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts[0].id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto assignment = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (assignment.info.type != narrow || !tree.is<ast::Unary>(assignment.lhs.id)) return false;
    const auto slot = tree.get<ast::Unary>(assignment.lhs.id);
    if (slot.op != ast::UnaryOp::deref || slot.info.type != narrow || !tree.is<ast::Binary>(slot.operand.id))
      return false;
    const auto add = tree.get<ast::Binary>(slot.operand.id);
    if (add.op != ast::BinaryOp::add || !tree.is<ast::Binary>(add.rhs.id)) return false;
    const auto mask = tree.get<ast::Binary>(add.rhs.id);
    if (mask.op != ast::BinaryOp::bit_and || mask.info.type != integer || !tree.is<ast::Paren>(mask.rhs.id))
      return false;
    if (text == increment && (!tree.is<ast::Unary>(mask.lhs.id) ||
                              tree.get<ast::Unary>(mask.lhs.id).op != ast::UnaryOp::post_inc)) return false;
    const auto group = tree.get<ast::Paren>(mask.rhs.id);
    if (!tree.is<ast::Binary>(group.operand.id)) return false;
    const auto diff = tree.get<ast::Binary>(group.operand.id);
    if (diff.op != ast::BinaryOp::sub || diff.info.type != integer) return false;
    const auto at = fn.body_offset + stmts[0].at + expr.at + discard.operand.at + assignment.lhs.at +
        slot.operand.at + add.rhs.at + mask.rhs.at + group.operand.at + diff.lhs.at;
    const auto use = static_cast<ast::u32>(text.rfind("Width"));
    if (s.byte_offset(tu, {fn.item, at}) != use) return false;
    const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), use});
    if (text == shadow) {
      if ((site && site->path == header) || !tree.is<ast::ImplicitConversion>(diff.lhs.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(diff.lhs.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(read.operand.id) ||
          tree.get<ast::LocalRef>(read.operand.id).local != 3) return false;
    } else {
      if (!site || site->path != header || site->offset != layout.find("Width") ||
          !tree.is<ast::Literal>(diff.lhs.id)) return false;
      const auto width = tree.get<ast::Literal>(diff.lhs.id);
      if (width.info.type != integer || width.value != ast::int_value(in, target, integer, layout == initial ? 8 : 32))
        return false;
    }
    const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto count = [&](ir::Op op) { return std::ranges::count(graph.nodes, op, &ir::Node::op); };
    if (count(ir::Op::ptr_add) != 1 || count(ir::Op::add) != (text == increment ? 1 : 0)) return false;
    const auto groups = count(ir::Op::useq__begin);
    if ((groups != 0) != (text == increment) || count(ir::Op::useq__next) != groups ||
        count(ir::Op::useq__end) != groups) return false;
    unsigned writes = 0;
    for (auto node : graph.nodes_of(ir::BlockId{0})) {
      if (graph.node(node).op != ir::Op::store) continue;
      const auto inputs = graph.operands_of(node);
      const auto address = graph.value(inputs[1]);
      if (address.param || graph.node(ir::NodeId(address.def)).op != ir::Op::ptr_add) continue;
      if (graph.value(inputs.back()).type != ir::Ty::of(narrow)) return false;
      ++writes;
    }
    return writes == 1;
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      pl::Session warm;
      const auto verify = [&](const std::string& text, const std::string& layout, std::string_view error = {}) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), layout);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (!error.empty())
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.find(error), text);
          else if (text == root || text == shadow || text == increment)
            check(object(*s) && inspect(*s, *target, layout, text), text);
          else
            check(object(*s).has_value(), text);
        }
        check(object(warm) == object(fresh), "subscript lookup agrees in fresh and resident sessions");
      };
      verify(root, initial);
      const auto before = object(warm);
      verify(root, edited);
      check(before && object(warm) != before, "rebinding Width changes the mask");
      verify(increment, edited);
      verify(shadow, edited);
      verify(shadow, missing);
      verify(nested, initial);
      verify(conditional, initial);
      verify(unselected, initial, "Missing");
      verify(root, missing, "Width");
      verify(later, missing, "Width");
      verify(root, initial);
      check(before && object(warm) == before, "repair restores the original short store and mask");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.db().set<pp::FileContent>(pp::path_id(header), initial);
      cpp.set_source(tu, "/subscript/use.cpp", control,
                     "use.o", {}, config);
      check(object(cpp).has_value(), "C++ masks a short subscript with the same visible enumerator");
    }
  }
}

// #4016. N3096 §§6.5, 6.5.2.2, 6.5.12 and 6.7.10. Adapt the
// independent 12d4b7242 typed call and repair checks to current C support.
void unsigned_int_initializer_calls() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-uint-init/calls.c";
  const std::string types = "typedef unsigned int Word;\nenum { Flag = 64 };\n";
  const std::string prototype = "unsigned int word_provider(int, int, int);\n";
  const std::string original = types + prototype +
      "int inspect(int first, int second, int mode) {\n"
      "    Word flags = Flag | word_provider(second, first, mode);\n"
      "    if (flags >> 31) return 23;\n"
      "    return 3;\n}\n";
  auto edited = "\n" + original;
  edited.replace(edited.find("second, first, mode"), std::string_view("second, first, mode").size(),
                 "first, second, mode");

  const auto inspect = [&](pl::Session& session, std::string_view text, bool swapped) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entry = std::ranges::find(unit.entities, std::string_view("inspect"), &pl::Entity::name);
    const auto provider = std::ranges::find(unit.entities, std::string_view("word_provider"), &pl::Entity::name);
    if (entry == unit.entities.end() || provider == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entry->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    if (fn == unit.functions.end() || !in.ast.is<ast::Compound>(fn->body.tree)) return false;
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(fn->body.tree).stmts);
    if (statements.size() != 3 || !in.ast.is<ast::DeclStmt>(statements[0].id)) return false;
    const auto decls = in.ast.children(in.ast.get<ast::DeclStmt>(statements[0].id).decls);
    const auto locals = in.seqs.elements(fn->body.locals);
    if (locals.size() != 4 || decls.size() != 1 || !in.ast.is<ast::LocalVar>(decls[0].id)) return false;
    const auto uint_type = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    const auto var = in.ast.get<ast::LocalVar>(decls[0].id);
    if (var.local != 3 || locals[3].decl != decls[0].id || in.canonical(locals[3].type) != uint_type ||
        !in.ast.is<ast::Binary>(var.init.id)) return false;
    const auto combined = in.ast.get<ast::Binary>(var.init.id);
    if (combined.op != ast::BinaryOp::bit_or || in.canonical(combined.info.type) != uint_type ||
        !in.ast.is<ast::ImplicitConversion>(combined.lhs.id) || !in.ast.is<ast::Call>(combined.rhs.id)) return false;
    const auto mask = in.ast.get<ast::ImplicitConversion>(combined.lhs.id);
    if (mask.conversion != ast::ConversionKind::integral || in.canonical(mask.info.type) != uint_type ||
        !in.ast.is<ast::Literal>(mask.operand.id)) return false;
    const auto flag = in.ast.get<ast::Literal>(mask.operand.id);
    if (in.canonical(flag.info.type) != int_type || flag.value != ast::int_value(in, ast::x86_64_linux, int_type, 64))
      return false;
    const auto call = in.ast.get<ast::Call>(combined.rhs.id);
    const auto args = in.ast.children(call.args);
    if (call.function != provider->id || in.canonical(call.info.type) != uint_type ||
        call.info.category != ast::ValueCategory::prvalue || args.size() != 3) return false;
    const auto at = [&](ast::u32 child) { return session.byte_offset(tu, {fn->item, fn->body_offset + child}); };
    const auto init_at = statements[0].at + decls[0].at + var.init.at;
    const auto call_at = init_at + combined.rhs.at;
    const auto written_callee = text.rfind("word_provider(");
    if (at(init_at) != text.find("Flag |") || at(call_at) != written_callee ||
        at(call_at + in.ast.width(combined.rhs.id) - 1) != text.find(')', written_callee)) return false;
    const auto order = swapped ? std::array{0u, 1u, 2u} : std::array{1u, 0u, 2u};
    constexpr std::array<std::string_view, 3> names{"first", "second", "mode"};
    for (std::size_t i = 0; i < args.size(); ++i) {
      if (!in.ast.is<ast::ImplicitConversion>(args[i].id) ||
          at(call_at + args[i].at) != text.find(names[order[i]], written_callee)) return false;
      const auto read = in.ast.get<ast::ImplicitConversion>(args[i].id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != int_type ||
          !in.ast.is<ast::LocalRef>(read.operand.id) || in.ast.get<ast::LocalRef>(read.operand.id).local != order[i])
        return false;
    }
    const auto definition = session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(written_callee)});
    if (!definition || definition->path != file || definition->offset != text.find("word_provider(")) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, entry->id});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto invoke = std::ranges::find(body.nodes, ir::Op::call, &ir::Node::op);
    if (invoke == body.nodes.end() || std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
    const auto node = ir::NodeId(static_cast<std::uint32_t>(invoke - body.nodes.begin()));
    const auto operands = body.operands_of(node);
    const auto results = body.results_of(node);
    const auto imms = body.imms_of(node);
    if (imms.empty() || imms.front() != std::to_underlying(provider->id) || operands.size() != 4 || results.size() != 2 ||
        body.value(operands.front()).type != ir::Ty::state() || body.value(results.front()).type != ir::Ty::state() ||
        body.value(results.back()).type != ir::Ty::of(uint_type)) return false;
    for (const auto value : {operands[1], operands[2], operands[3]}) {
      if (body.value(value).type != ir::Ty::of(int_type)) return false;
    }
    for (std::uint32_t i = 0; i < body.nodes.size(); ++i) {
      const auto consumer = ir::NodeId(i);
      const auto inputs = body.operands_of(consumer);
      const auto outputs = body.results_of(consumer);
      if (inputs.size() == 2 && outputs.size() == 1 && std::ranges::find(inputs, results.back()) != inputs.end() &&
          body.value(inputs[0]).type == ir::Ty::of(uint_type) && body.value(inputs[1]).type == ir::Ty::of(uint_type) &&
          body.value(outputs[0]).type == ir::Ty::of(uint_type)) return true;
    }
    return false;
  };

  pl::Session warm;
  source(warm, file, original);
  const auto first = object_bytes(warm);
  check(first && inspect(warm, original, false),
        "retain the unsigned call and mask, signed argument slots, definition location and verified typed L1");
  source(warm, file, edited);
  pl::Session cold;
  source(cold, file, edited);
  const auto after = object_bytes(warm);
  check(after && after != first && after == object_bytes(cold) && inspect(warm, edited, true) && inspect(cold, edited, true),
        "the reordered call and shifted source sites agree between the resident and cold objects");

  // The implicit int enumerators occur both in the mask and as a
  // fixed argument. The return conversion alone widens the stored word.
  const auto wide = std::string("typedef unsigned int Word;\nenum { Flag = 64, ForcedHigh = 9 };\n") + prototype +
      "unsigned long widen_word(void) {\n"
      "  Word flags = Flag | (word_provider(5, 11, ForcedHigh) ^ 2U);\n"
      "  return flags;\n}\n";
  const auto inspect_wide = [&](std::string_view text, unsigned mode) {
    const auto& unit = warm.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = warm.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    if (slots.size() != 1 || in.canonical(slots[0].type) != word || !tree.is<ast::LocalVar>(slots[0].decl) ||
        !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto init = tree.get<ast::LocalVar>(slots[0].decl).init;
    if (!tree.is<ast::Binary>(init.id)) return false;
    const auto combine = tree.get<ast::Binary>(init.id);
    if (combine.op != ast::BinaryOp::bit_or || in.canonical(combine.info.type) != word ||
        !tree.is<ast::ImplicitConversion>(combine.lhs.id) || !tree.is<ast::Paren>(combine.rhs.id)) return false;
    const auto mask = tree.get<ast::ImplicitConversion>(combine.lhs.id);
    const auto literal = [&](ast::NodeId id, unsigned value) {
      return tree.is<ast::Literal>(id) && tree.get<ast::Literal>(id).info.type == integer &&
             tree.get<ast::Literal>(id).value == ast::int_value(in, ast::x86_64_linux, integer, value);
    };
    const auto group = tree.get<ast::Paren>(combine.rhs.id);
    if (mask.conversion != ast::ConversionKind::integral || mask.info.type != word ||
        !literal(mask.operand.id, 64) || !tree.is<ast::Binary>(group.operand.id)) return false;
    const auto toggle = tree.get<ast::Binary>(group.operand.id);
    if (toggle.op != ast::BinaryOp::bit_xor || toggle.info.type != word || !tree.is<ast::Call>(toggle.lhs.id))
      return false;
    const auto call = tree.get<ast::Call>(toggle.lhs.id);
    const auto args = tree.children(call.args);
    if (call.info.type != word || args.size() != 3 || !literal(args[0].id, 5) ||
        !literal(args[1].id, 11) || !literal(args[2].id, mode)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::Return>(stmts.back().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.back().id).value;
    if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
    const auto widen = tree.get<ast::ImplicitConversion>(result.id);
    if (widen.conversion != ast::ConversionKind::integral ||
        widen.info.type != ast::builtin(in, ast::Builtin::unsigned_long)) return false;
    for (const auto spelling : {"Flag", "ForcedHigh", "word_provider"}) {
      const auto def = warm.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(text.rfind(spelling))});
      if (!def || def->path != file || def->offset != text.find(spelling)) return false;
    }
    const auto& ir_fn = warm.get<pl::FunctionIr>({tu, fn.entity});
    return ir_fn.body && ir::verify(*ir_fn.body) &&
           std::ranges::count(ir_fn.body->nodes, ir::Op::call, &ir::Node::op) == 1;
  };
  source(warm, file, wide);
  const auto before_mode = object_bytes(warm);
  check(before_mode && inspect_wide(wide, 9), "resolve both initializer enumerators in an unsigned long result body");
  auto shifted = "\n" + wide;
  shifted.replace(shifted.find("9 }"), 1, "7");
  source(warm, file, shifted);
  source(cold, file, shifted);
  const auto next_mode = object_bytes(warm);
  check(next_mode && next_mode != before_mode && next_mode == object_bytes(cold) && inspect_wide(shifted, 7),
        "a changed enumerator updates the actual call argument and both source references");

  // Current support also includes wider returns, unsigned formals and
  // nested calls. A nontrivial sibling must retain C argument sequencing.
  for (const auto program : {
           "unsigned int make(unsigned int); int test(int x) { Word flags = make(1U); return 0; }",
           "unsigned long make(int); int test(int x) { Word flags = make(x); return 0; }",
           "unsigned int make(int); int test(int x) { Word a = Flag | make(x), b = a; if (b) return 1; return 0; }"}) {
    source(warm, file, types + program);
    check(object_bytes(warm).has_value(), program);
  }
  source(warm, file, types + "unsigned int make(int,int); int inner(int); "
         "int test(int x) { Word a = make(x, inner(x)); return 0; }");
  const auto nested = [&] {
    const auto& unit = warm.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = warm.interners();
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 2 || !in.ast.is<ast::LocalVar>(slots.back().decl)) return false;
    const auto init = in.ast.get<ast::LocalVar>(slots.back().decl).init;
    if (!in.ast.is<ast::UnsequencedCall>(init.id)) return false;
    const auto outer = in.ast.get<ast::UnsequencedCall>(init.id);
    const auto args = in.ast.children(outer.args);
    return outer.info.type == ast::builtin(in, ast::Builtin::unsigned_int) && args.size() == 2 &&
           in.ast.is<ast::Call>(args[1].id);
  };
  check(object_bytes(warm) && nested(), "retain the nested initializer call without ordering its sibling argument");

  const auto reject = [&](std::string_view program, std::string_view anchor, std::string_view message,
                          bool previous = false) {
    const auto text = types + std::string(program);
    source(warm, file, text);
    const auto& front = warm.get<pl::TuFront>(tu);
    const auto matching = front.has_errors() && front.messages.size() == 1 &&
        front.messages.front().text == message && front.messages.front().offset == text.rfind(anchor) && !object_bytes(warm);
    check(matching, program);
    if (previous && matching) {
      const auto& notes = front.messages.front().notes;
      check(notes.size() == 1 && notes.front().source && notes.front().source->file == file &&
            notes.front().source->first.line == 3 && notes.front().source->first.column == 21,
            "a used internal function reports its earlier prototype as well as its initializer call");
    }
  };
  constexpr auto unsupported_call = "invalid or unsupported C function call";
  reject("unsigned int make(int, int); int test(int x) { Word flags = Flag | make(x); return 0; }",
         ");", "incorrect number of C function arguments");
  reject("unsigned int make(int); int test(int x) { Word flags = Flag | make(x, 2); return 0; }",
         "2)", "incorrect number of C function arguments");
  reject("unsigned int make(int); int test(int make) { Word flags = Flag | make(1); return 0; }",
         "make(1)", unsupported_call);
  reject("unsigned int make(int, ...); int test(int x) { Word flags = make(x); return 0; }",
         "make(x)", unsupported_call);
  reject("int test(int x) { Word flags = missing(x); return 0; }", "missing", "call to an undeclared C function");
  reject("unsigned int make(int); int test(int x) { Word flags = make(x; return 0; }", "; return", unsupported_call);
  reject("unsigned int make(int,int); int test(int x) { Word flags = make(x,,x); return 0; }", ",x)", unsupported_call);
  reject("static unsigned int make(int); int test(int x) { Word a = make(x), b = make(x, 2); return 0; }",
         "2)", "incorrect number of C function arguments");
  reject("static unsigned int make(int); int test(int x) { Word flags = Flag | make(x); return 0; }",
         "make(x)", "used internal C function needs a definition in this translation unit", true);
  reject("static unsigned int make(int); int test(int x) { Word flags = make(x, 2); return 0; }",
         "2)", "incorrect number of C function arguments");

  source(warm, file, original);
  check(first && object_bytes(warm) == first && inspect(warm, original, false),
        "repair restores the original body, typed call and object after rejected initializers");
}

// #4013. N3096 §§6.2.1, 6.3.1.3 and 6.7.10. Retain the independent
// 5359889de declaration-list checks and distinguish the two Bias uses.
void unsigned_int_declarations_in_int_bodies() {
  namespace ast = ycxx::ast;
  constexpr std::string_view text =
      "typedef unsigned int Word;\n"
      "enum { Bias = 5 };\n"
      "int probe(int input) {\n"
      "  int prior = input;\n"
      "  Word raw = prior, before = raw + Bias, Bias = 17U, after = Bias ^ before;\n"
      "  return prior;\n"
      "}\n";
  pl::Session session;
  constexpr auto file = "/c23-uint-init/int-body.c";
  source(session, file, std::string(text));
  const auto& unit = session.get<pl::TuUnit>(tu);
  const auto entity = std::ranges::find(unit.entities, std::string_view("probe"), &pl::Entity::name);
  if (entity == unit.entities.end()) {
    check(false, "define an int function with an unsigned-int declaration list");
    return;
  }
  auto& in = session.interners();
  const auto& tree = in.ast;
  const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
  if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree)) {
    check(false, "retain the int body in shared semantic form");
    return;
  }
  const auto stmts = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
  if (stmts.size() != 3 || !tree.is<ast::DeclStmt>(stmts[1].id) || !tree.is<ast::Return>(stmts[2].id)) {
    check(false, "retain the unsigned-int declaration statement before the ordinary int return");
    return;
  }
  const auto decls = tree.children(tree.get<ast::DeclStmt>(stmts[1].id).decls);
  const auto locals = in.seqs.elements(fn->body.locals);
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto uint_type = ast::builtin(in, ast::Builtin::unsigned_int);
  constexpr std::array<std::string_view, 4> names{"raw", "before", "Bias", "after"};
  constexpr std::array<std::string_view, 4> operands{"prior,", "raw +", "17U", "Bias ^"};
  if (decls.size() != names.size() || locals.size() != names.size() + 2 ||
      !std::ranges::all_of(decls, [&](auto declaration) { return tree.is<ast::LocalVar>(declaration.id); })) {
    check(false, "create a distinct slot for each written declarator");
    return;
  }
  std::array<ast::NodeId, 4> initializers;
  for (std::size_t i = 0; i < decls.size(); ++i) {
    const auto var = tree.get<ast::LocalVar>(decls[i].id);
    initializers[i] = var.init.id;
    const auto at = session.byte_offset(tu, {fn->item, fn->body_offset + stmts[1].at + decls[i].at + var.init.at});
    check(var.local == i + 2 && locals[i + 2].decl == decls[i].id &&
          !(locals[i + 2].flags & ast::local_flag::indeterminate) && in.canonical(locals[i + 2].type) == uint_type &&
          in.names.spelling(locals[i + 2].name) == names[i] && at == text.find(operands[i]),
          "keep declaration order, canonical unsigned type and each written initializer location");
  }
  const auto reads = [&](ast::NodeId node, ast::QualType type, std::uint32_t slot) {
    if (!tree.is<ast::ImplicitConversion>(node)) return false;
    const auto converted = tree.get<ast::ImplicitConversion>(node);
    return converted.conversion == ast::ConversionKind::lvalue_to_rvalue && in.canonical(converted.info.type) == type &&
        tree.is<ast::LocalRef>(converted.operand.id) && tree.get<ast::LocalRef>(converted.operand.id).local == slot;
  };
  if (tree.is<ast::ImplicitConversion>(initializers[0])) {
    const auto cast = tree.get<ast::ImplicitConversion>(initializers[0]);
    check(cast.conversion == ast::ConversionKind::integral && in.canonical(cast.info.type) == uint_type &&
          reads(cast.operand.id, int_type, 1), "read the signed local before converting its value to unsigned int");
  } else {
    check(false, "record the signed-to-unsigned initializer conversion");
  }
  if (tree.is<ast::Binary>(initializers[1]) && tree.is<ast::Binary>(initializers[3])) {
    const auto before = tree.get<ast::Binary>(initializers[1]);
    const auto after = tree.get<ast::Binary>(initializers[3]);
    const auto enum_operand = [&] {
      if (!tree.is<ast::ImplicitConversion>(before.rhs.id)) return false;
      const auto cast = tree.get<ast::ImplicitConversion>(before.rhs.id);
      if (cast.conversion != ast::ConversionKind::integral || in.canonical(cast.info.type) != uint_type ||
          !tree.is<ast::Literal>(cast.operand.id)) return false;
      const auto value = tree.get<ast::Literal>(cast.operand.id);
      return in.canonical(value.info.type) == int_type &&
          value.value == ast::int_value(in, ast::x86_64_linux, int_type, 5);
    };
    check(before.op == ast::BinaryOp::add && in.canonical(before.info.type) == uint_type &&
          reads(before.lhs.id, uint_type, 2) && enum_operand(),
          "convert the file enumerator to unsigned before adding it to the earlier local");
    check(after.op == ast::BinaryOp::bit_xor && in.canonical(after.info.type) == uint_type &&
          reads(after.lhs.id, uint_type, 4) && reads(after.rhs.id, uint_type, 3),
          "the later initializer reads the local that hides the enumerator and the earlier declarator");
  } else {
    check(false, "retain both unsigned computations in the typed declaration list");
  }
  const auto resolves = [&](std::size_t offset) {
    return session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(offset)});
  };
  const auto enumerator = resolves(text.find("Bias,"));
  const auto shadowed = resolves(text.find("Bias ^"));
  check(enumerator && enumerator->path == file && enumerator->offset == text.find("Bias = 5") &&
        (!shadowed || shadowed->offset != enumerator->offset),
        "only the use before the local declarator names the file-scope enumerator");
  check(object_bytes(session).has_value(), "emit the int body with unsigned-int initializers");
}

// N3096 §§6.2.5, 6.3.1.1–2 and [basic.fundamental], [conv.prom],
// [conv.bool]. Check full-width truth conversion and plain char promotion
// through actual object storage in the two source languages.
void narrow_locals() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const bool cpp : {false, true}) {
      pl::Session session;
      pp::Config config;
      config.target = target;
      config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      const auto text = std::format("{}int narrow(unsigned long n) {{ bool b=n; char c=n; return c+b; }}",
                                    cpp ? "extern \"C\" " : "");
      session.set_source(tu, cpp ? "narrow.cpp" : "narrow.c", text, "narrow.o", {}, config);
      const auto& unit = session.get<pl::TuUnit>(tu);
      check(unit.functions.size() == 1, text);
      if (unit.functions.size() != 1) continue;
      const pl::FnKey key{tu, unit.functions.front().entity};
      const auto& generated = session.get<pl::FunctionIr>(key);
      const auto& lowered = session.get<pl::Lower>(key);
      check(generated.body && ir::verify(*generated.body) && lowered.body, text);
      if (!generated.body || !lowered.body) continue;
      const auto& graph = *generated.body;
      const auto wide = ast::builtin(session.interners(), ast::Builtin::unsigned_long);
      const auto truth = std::ranges::find(graph.nodes, ir::Op::tobool, &ir::Node::op);
      check(truth != graph.nodes.end() &&
            graph.value(graph.operands_of(ir::NodeId(truth - graph.nodes.begin())).front()).type == ir::Ty::of(wide),
            "bool initialization tests every input bit before storing");
      const auto& f = lowered.body->f;
      const auto extension = target->char_signed ? l2::Op::sext : l2::Op::zext;
      bool promoted = false;
      for (std::uint32_t i = 0; i < f.nodes.size(); ++i) {
        const auto id = ir::NodeId(i);
        if (f.node(id).op != extension || f.type(f.result(id)) != l2::Type::i32) continue;
        const auto value = f.operands_of(id).front();
        if (f.type(value) == l2::Type::i8 && !f.value(value).param &&
            f.nodes[f.value(value).def].op == l2::Op::load) promoted = true;
      }
      check(promoted, std::format("plain char promotion follows {} in {}", target->triple, text));
    }
  }
}

// N3096 §6.5.6/9 and [expr.add]. Pointer differences count elements.
// On x86-64 Linux the shared lowering divides the signed byte distance
// by four for int, while char requires no scaling.
void pointer_distances() {
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  using Op = l2::Op;
  const auto matches = [](const l2::Function& f, bool bytes) {
    if (std::ranges::count(f.nodes, Op::ptr2int, &l2::Node::op) != 2 ||
        std::ranges::count(f.nodes, Op::sdiv, &l2::Node::op) != (bytes ? 0 : 1)) return false;
    for (std::uint32_t i = 0; i < f.nodes.size(); ++i) {
      const auto ret = ir::NodeId(i);
      if (f.node(ret).op != Op::ret || f.operands_of(ret).size() != 2) continue;
      auto value = f.operands_of(ret).back();
      if (f.type(value) != l2::Type::i64 || f.value(value).param) return false;
      if (!bytes) {
        const auto scale = ir::NodeId(f.value(value).def);
        if (f.node(scale).op != Op::sdiv || !(f.node(scale).flags & ir::bit(ir::Flag::exact))) return false;
        const auto divisor = f.operands_of(scale).back();
        if (f.value(divisor).param) return false;
        const auto constant = ir::NodeId(f.value(divisor).def);
        if (f.node(constant).op != Op::const_ || f.imms_of(constant).front() != 4) return false;
        value = f.operands_of(scale).front();
      }
      if (f.value(value).param) return false;
      const auto sub = ir::NodeId(f.value(value).def);
      return f.node(sub).op == Op::sub && std::ranges::all_of(f.operands_of(sub), [&](auto input) {
        return !f.value(input).param && f.nodes[f.value(input).def].op == Op::ptr2int;
      });
    }
    return false;
  };
  for (const bool bytes : {false, true}) {
    for (const bool cpp : {false, true}) {
      pl::Session session;
      pp::Config config;
      config.target = &ycxx::ast::x86_64_linux;
      config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      const auto text = std::format("{0}long distance(const {1} *end, {1} *start) {{ return end - start; }}",
                                    cpp ? "extern \"C\" " : "", bytes ? "char" : "int");
      session.set_source(tu, cpp ? "distance.cpp" : "distance.c", text, "distance.o", {}, config);
      const auto& unit = session.get<pl::TuUnit>(tu);
      check(unit.functions.size() == 1, text);
      if (unit.functions.size() != 1) continue;
      const pl::FnKey key{tu, unit.functions.front().entity};
      const auto& generated = session.get<pl::FunctionIr>(key);
      const auto& lowered = session.get<pl::Lower>(key);
      check(generated.body && ir::verify(*generated.body) &&
            std::ranges::count(generated.body->nodes, ir::Op::ptr_diff, &ir::Node::op) == 1 &&
            lowered.body && matches(lowered.body->f, bytes), text);
    }
  }
}

// N3096 §§6.5/3, 6.5.2.4, 6.5.8 and [expr.rel]. Compare the two old
// values. Each operand updates its own slot, unsequenced with its sibling.
void pointer_order() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  using ir::Pred;
  const auto inspect = [](pl::Session& session, Pred relation, Pred lowered) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const pl::FnKey key{tu, unit.functions.front().entity};
    const auto& result = session.get<pl::FunctionIr>(key);
    if (!result.body || result.error || !ir::verify(*result.body)) return false;
    const auto& graph = *result.body;
    const auto& nodes = graph.nodes;
    const auto find = [&](ir::Op op) { return std::ranges::find(nodes, op, &ir::Node::op); };
    const auto first = find(ir::Op::useq__begin);
    const auto next = find(ir::Op::useq__next);
    const auto end = find(ir::Op::useq__end);
    const auto cmp = find(ir::Op::ptr_cmp);
    if (!(first < next && next < end && end < cmp && cmp != nodes.end()) ||
        std::ranges::count(nodes, ir::Op::ptr_cmp, &ir::Node::op) != 1) return false;
    const auto id = ir::NodeId(cmp - nodes.begin());
    const auto args = graph.operands_of(id);
    auto& in = session.interners();
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_));
    const auto old_value = [&](auto begin, auto limit, ir::ValueId value) {
      const auto read = std::ranges::find(begin, limit, ir::Op::load, &ir::Node::op);
      if (read == limit || std::ranges::count(begin, limit, ir::Op::load, &ir::Node::op) != 1 ||
          std::ranges::count(begin, limit, ir::Op::ptr_add, &ir::Node::op) != 1 ||
          std::ranges::count(begin, limit, ir::Op::store, &ir::Node::op) != 1) return false;
      return graph.results_of(ir::NodeId(read - nodes.begin())).back() == value &&
             graph.value(value).type == ir::Ty::of(pointer);
    };
    if (graph.imms_of(id).front() != std::to_underlying(relation) || args.size() != 2 ||
        !old_value(first, next, args.front()) || !old_value(next, end, args.back())) return false;

    const auto& native = session.get<pl::Lower>(key);
    if (!native.body) return false;
    const auto& f = native.body->f;
    const auto comparison = std::ranges::find(f.nodes, l2::Op::icmp, &l2::Node::op);
    if (comparison == f.nodes.end()) return false;
    const auto lowered_id = ir::NodeId(comparison - f.nodes.begin());
    return f.imms_of(lowered_id).front() == std::to_underlying(lowered) &&
           std::ranges::all_of(f.operands_of(lowered_id), [&](auto value) { return f.type(value) == l2::Type::ptr; });
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session warm;
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.compatibility = mode;
      config.standard = ycxx::lex::SourceStandard::c23;
      for (const auto& [op, relation, lowered] : std::array{
               std::tuple{"<", Pred::lt, Pred::ult}, std::tuple{"<=", Pred::le, Pred::ule},
               std::tuple{">", Pred::gt, Pred::ugt}, std::tuple{">=", Pred::ge, Pred::uge}}) {
        const auto text = std::format("int order(int *p, int *q) {{ return p++ {} q++; }}", op);
        warm.set_source(tu, "order.c", text, "order.o", {}, config);
        const auto before = warm.get<pl::Tu>({tu}).object;
        check(before && inspect(warm, relation, lowered), text);
        if (mode == ast::Compatibility::spec) {
          auto cpp = config;
          cpp.standard = ycxx::lex::SourceStandard::cxx26;
          warm.set_source(tu, "order.cpp", "extern \"C\" " + text, "order.o", {}, cpp);
          check(warm.get<pl::Tu>({tu}).object && inspect(warm, relation, lowered), "C++ " + text);
        }
        if (relation != Pred::le) continue;
        const std::string invalid = "\nint order(int *p, int *q) { return p++ <= 0; }";
        warm.set_source(tu, "order.c", invalid, "order.o", {}, config);
        const auto& error = warm.get<pl::TuFront>(tu);
        check(error.has_errors() && error.messages.size() == 1 && error.messages.front().offset == invalid.find("<=") &&
              error.messages.front().text == "C relational comparison requires pointers to compatible object types" &&
              !warm.get<pl::Tu>({tu}).object, invalid);
        pl::Session cold;
        for (auto* session : {&warm, &cold}) {
          session->set_source(tu, "order.c", text, "order.o", {}, config);
          check(before && session->get<pl::Tu>({tu}).object == before && inspect(*session, relation, lowered),
                "repair restores the pointer comparison and cold object");
        }
      }
    }
  }
}

// N3096 §§6.5.13–14 and [expr.log.and], [expr.log.or]. Both languages
// short-circuit, even though their logical expressions have different types.
void pointer_short_circuit() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session session;
    for (const bool cpp : {false, true}) {
      for (const bool both : {true, false}) {
        pp::Config config;
        config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
        config.target = target;
        const auto text = std::format("const char *probe(void); int selected(const char *p) {{ return p {} probe(); }}",
                                      both ? "&&" : "||");
        const auto file = cpp ? "selected.cpp" : "selected.c";
        const auto description = std::format("{} on {}: {}", file, target->triple, text);
        session.set_source(tu, file, cpp ? "extern \"C\" { " + text + " }" : text, "selected.o", {}, config);
        const auto& unit = session.get<pl::TuUnit>(tu);
        check(!unit.front_failed && unit.functions.size() == 1 && session.get<pl::Tu>({tu}).object, description);
        if (unit.functions.size() != 1) continue;
        const pl::FnKey key{tu, unit.functions.front().entity};
        const auto& result = session.get<pl::FunctionIr>(key);
        check(result.body && ir::verify(*result.body), description);
        if (!result.body) continue;
        const auto& graph = *result.body;
        auto& in = session.interners();
        const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_));
        const auto truth = [&](ir::ValueId value, ir::Op source) {
          if (graph.value(value).param) return false;
          const auto id = ir::NodeId(graph.value(value).def);
          const auto args = graph.operands_of(id);
          return graph.node(id).op == ir::Op::tobool && args.size() == 1 &&
                 graph.value(args.front()).type == ir::Ty::of(pointer) && !graph.value(args.front()).param &&
                 graph.nodes[graph.value(args.front()).def].op == source;
        };
        const auto branch = graph.terminator(ir::BlockId{0});
        const auto edges = graph.succs_of(branch);
        const auto test = graph.operands_of(branch);
        check(graph.node(branch).op == ir::Op::cond_br && edges.size() == 2 && test.size() == 1 &&
              truth(test.front(), ir::Op::load) && std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) == 1,
              description);
        if (edges.size() != 2) continue;
        bool called = false, tested = false;
        for (auto node : graph.nodes_of(edges[both ? 0 : 1].target)) {
          if (graph.node(node).op == ir::Op::call) called = true;
          if (graph.node(node).op == ir::Op::tobool && truth(graph.results_of(node).front(), ir::Op::call)) tested = true;
        }
        check(called && tested, description);

        const auto& lowered = session.get<pl::Lower>(key);
        check(lowered.body.has_value(), description);
        if (!lowered.body) continue;
        const auto& f = lowered.body->f;
        int comparisons = 0;
        for (std::uint32_t i = 0; i < f.nodes.size(); ++i) {
          const auto id = ir::NodeId(i);
          if (f.node(id).op != l2::Op::icmp || f.imms_of(id).front() != std::to_underlying(ir::Pred::ne)) continue;
          const auto args = f.operands_of(id);
          if (f.type(args.front()) != l2::Type::ptr || f.type(args.back()) != l2::Type::ptr ||
              f.value(args.back()).param) continue;
          const auto zero = ir::NodeId(f.value(args.back()).def);
          if (f.node(zero).op == l2::Op::const_ && f.imms_of(zero).front() == 0) ++comparisons;
        }
        check(comparisons == 2, "compare both full pointer values to null before any conversion to C int");
      }
    }
  }
}

// N3096 §§6.5.2.2 and 6.8.6.4, [expr.call] and [stmt.return].
// Neither frontend needs to reinterpret the pointer as an integer.
void pointer_return_abi() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  namespace l2 = ycxx::l2;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session session;
    for (const bool cpp : {false, true}) {
      pp::Config config;
      config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      config.target = target;
      const std::string text = "typedef const char Unit; typedef Unit *Label; "
                               "Unit *lookup(int); Label relay(int code) { return lookup(code); }";
      const auto file = cpp ? "labels.cpp" : "labels.c";
      session.set_source(tu, file, cpp ? "extern \"C\" { " + text + " }" : text, "labels.o", {}, config);
      const auto& unit = session.get<pl::TuUnit>(tu);
      const auto description = std::format("{} on {}", file, target->triple);
      check(!unit.front_failed && unit.functions.size() == 1 && session.get<pl::Tu>({tu}).object, description);
      if (unit.functions.size() != 1) continue;
      const pl::FnKey key{tu, unit.functions.front().entity};
      const auto& result = session.get<pl::FunctionIr>(key);
      check(result.body && ir::verify(*result.body), description);
      if (!result.body) continue;
      auto& in = session.interners();
      const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_));
      const auto& graph = *result.body;
      const auto ret = graph.terminator(ir::BlockId{0});
      check(graph.node(ret).op == ir::Op::ret && graph.operands_of(ret).size() == 2, description);
      if (graph.node(ret).op != ir::Op::ret || graph.operands_of(ret).size() != 2) continue;
      const auto value = graph.operands_of(ret).back();
      check(graph.value(value).type == ir::Ty::of(pointer) &&
            !graph.value(value).param && graph.nodes[graph.value(value).def].op == ir::Op::call &&
            std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) == 1, description);
      const auto& lowered = session.get<pl::Lower>(key);
      check(lowered.body.has_value(), description);
      if (!lowered.body) continue;
      const auto& f = lowered.body->f;
      const auto end = std::ranges::find(f.nodes, l2::Op::ret, &l2::Node::op);
      check(end != f.nodes.end() && end->nopnd == 2 &&
            f.type(f.operands_of(ir::NodeId(end - f.nodes.begin())).back()) == l2::Type::ptr, description);
    }
  }
}

// #4662. N3096 §§6.7.6.3 and 6.9.1. Only the definition needs a layout.
void resident_incomplete_record_results() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/summary/use.c";
  constexpr auto header = "/summary/layout.h";
  const std::string declarations =
      "struct Block;\n"
      "struct Block summary(struct Block block, int delta);\n"
      "struct Block *first(void), second(void);\n";
  const auto root = declarations + "#include \"layout.h\"\n"
      "struct Block summary(struct Block block, int delta) { return block; }\n";
  const std::string small = "struct Block { int code; };\n";
  const std::string wide = "struct Block { int values[6]; };\n";
  const std::string absent = "\n";
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      warm.set_source(tu, file, declarations, "use.o", {}, config);
      const auto& empty = warm.get<pl::Tu>({tu}).object;
      check(empty && empty->symbols.empty() && warm.get<pl::TuUnit>(tu).functions.empty(),
            "incomplete result prototypes produce no functions or symbols");
      warm.set_source(tu, file, root, "use.o", {}, config);
      for (auto layout : {&small, &wide, &absent, &wide, &small}) {
        pl::Session cold;
        cold.set_source(tu, file, root, "use.o", {}, config);
        for (auto s : {&warm, &cold}) {
          s->db().set<pp::FileContent>(pp::path_id(header), *layout);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (layout == &absent) {
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == root.rfind("Block block") &&
                  front.messages.front().text == "incomplete by-value record parameter in C function definition" &&
                  front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
                  front.messages.front().notes.front().source->file == file &&
                  front.messages.front().notes.front().source->first.line == 1 &&
                  front.messages.front().notes.front().source->first.column == root.find("Block;") + 1,
                  "the incomplete definition points back to the forward tag, not the prototype");
          } else {
            const auto& unit = s->get<pl::TuUnit>(tu);
            check(!front.has_errors() && native.object && unit.functions.size() == 1 &&
                  std::ranges::none_of(native.object->symbols, [](const auto& symbol) {
                    const auto name = symbol.name_view();
                    return name == "first" || name == "_first" || name == "second" || name == "_second";
                  }), "only the completed definition contributes a function");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "changing, removing and restoring the result layout matches a cold compile");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "/summary/use.cpp", root, "use.o", {}, config);
      cpp.db().set<pp::FileContent>(pp::path_id(header), small);
      check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ permits a prototype before completion");
    }
  }
}

// #4709. N3096 §§6.4.2.2, 6.3.2.1 and 6.5.3.4. The GNU spelling
// is profile-specific for this int(int) definition.
void predefined_function_names() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/function-name/use.c";
  constexpr auto header = "/function-name/report.h";
  const std::string declaration = "void report(int, unsigned long, const char *, const char *);\n";
  const std::string writable = "void report(int, unsigned long, const char *, char *);\n";
  const std::string include = "#include \"report.h\"\n";
  const auto body = [](std::string_view name, bool pretty) {
    const auto token = pretty ? "__PRETTY_FUNCTION__" : "__func__";
    return std::format("int {}(int i) {{ report(i, sizeof({}), {}, {}{}); return i; }}\n",
                       name, token, token, pretty ? "__extension__ " : "", token);
  };
  const auto plain = include + body("verify", false);
  const auto pretty = include + body("verify", true);
  const auto renamed = include + body("inspect", false);
  const auto paired = plain + body("inspect", false);
  const auto object = [](pl::Session& s) { return s.get<pl::Tu>({tu}).object; };
  const auto inspect = [&](pl::Session& s, const ast::Target& target, const std::string& text, bool clang) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto functions = text == paired ? 2u : 1u;
    if (unit.front_failed || unit.functions.size() != functions || unit.variables.size() != functions) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto character = ast::builtin(in, ast::Builtin::char_, ast::Cv::const_);
    const auto pointer = ast::pointer_to(in, character);
    const auto size_type = ast::builtin(in, target.size_type);
    auto previous = ast::EntityId::none;
    for (unsigned i = 0; i < functions; ++i) {
      const auto& fn = unit.functions[i];
      const std::string_view expected = text == pretty && clang ? "int verify(int)" :
                                        i || text == renamed ? "inspect" : "verify";
      const auto size = ast::int_value(in, target, size_type, static_cast<int>(expected.size() + 1));
      const auto array = ast::array_of(in, target, character, size);
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || slots[1].type != array || slots[1].entity == ast::EntityId::none ||
          slots[1].entity == previous || !tree.is<ast::StaticVar>(slots[1].decl)) return false;
      previous = slots[1].entity;
      const auto decl = tree.get<ast::StaticVar>(slots[1].decl);
      if (decl.local != 1 || decl.value == ast::ConstId::none || !in.values.is<ast::VAggregate>(decl.value))
        return false;
      const auto value = in.values.get<ast::VAggregate>(decl.value);
      const auto bytes = in.seqs.elements(value.elems);
      if (value.type != array || bytes.size() != expected.size() + 1) return false;
      for (unsigned j = 0; j < bytes.size(); ++j)
        if (bytes[j] != ast::int_value(in, target, ast::Builtin::char_, j < expected.size() ? expected[j] : 0))
          return false;
      const auto entity = std::ranges::find(unit.entities, slots[1].entity, &pl::Entity::id);
      if (entity == unit.entities.end() || entity->local_function != fn.entity || entity->guard ||
          !std::ranges::any_of(unit.variables, [&](const auto& v) {
            return v.entity == slots[1].entity && !v.dynamic && !v.guarded && v.init == decl.value;
          })) return false;

      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() < 2 || !tree.is<ast::ExprStmt>(stmts[stmts.size() - 2].id)) return false;
      const auto stmt = stmts[stmts.size() - 2];
      const auto expr = tree.get<ast::ExprStmt>(stmt.id).expr;
      if (!tree.is<ast::Call>(expr.id)) return false;
      const auto args = tree.children(tree.get<ast::Call>(expr.id).args);
      if (args.size() != 4 || !tree.is<ast::Literal>(args[1].id)) return false;
      const auto length = tree.get<ast::Literal>(args[1].id);
      if (length.info.type != size_type || length.value != size) return false;
      const auto base = fn.body_offset + stmt.at + expr.at;
      const auto start = text.find("report(", text.find(i || text == renamed ? "int inspect(" : "int verify("));
      if (s.byte_offset(tu, {fn.item, base + args[1].at}) != text.find("sizeof", start)) return false;
      for (unsigned j : {2u, 3u}) {
        const auto written = j == 2 ? text.find("), ", start) + 3 : text.find(", ", text.find("), ", start) + 3) + 2;
        if (s.byte_offset(tu, {fn.item, base + args[j].at}) != written ||
            !tree.is<ast::ImplicitConversion>(args[j].id)) return false;
        const auto decay = tree.get<ast::ImplicitConversion>(args[j].id);
        if (decay.conversion != ast::ConversionKind::array_to_pointer || decay.info.type != pointer) return false;
        auto id = decay.operand.id;
        if (text == pretty && j == 3) {
          if (!tree.is<ast::Paren>(id)) return false;
          const auto group = tree.get<ast::Paren>(id);
          if (group.info.type != array || group.info.category != ast::ValueCategory::lvalue ||
              s.byte_offset(tu, {fn.item, base + args[j].at + decay.operand.at + group.operand.at}) !=
                  text.find("__PRETTY_FUNCTION__", written)) return false;
          id = group.operand.id;
        }
        if (!tree.is<ast::LocalRef>(id)) return false;
        const auto ref = tree.get<ast::LocalRef>(id);
        if (ref.local != 1 || ref.info.type != array || ref.info.category != ast::ValueCategory::lvalue) return false;
      }

      const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!generated.body || !ir::verify(*generated.body)) return false;
      const auto& graph = *generated.body;
      if (std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1) return false;
      const auto node = ir::NodeId(std::ranges::find(graph.nodes, ir::Op::call, &ir::Node::op) - graph.nodes.begin());
      const auto inputs = graph.operands_of(node);
      if (inputs.size() != 5 || graph.value(inputs[2]).type != ir::Ty::of(size_type)) return false;
      for (unsigned j : {3u, 4u}) {
        if (graph.value(inputs[j]).param || graph.value(inputs[j]).type != ir::Ty::of(pointer)) return false;
        const auto projection = ir::NodeId(graph.value(inputs[j]).def);
        const auto path = graph.imms_of(projection);
        if (graph.node(projection).op != ir::Op::ptr_member || path.size() != 3 ||
            path.back() != ir::encode({ir::Step::elem, 0})) return false;
        const auto addr = graph.operands_of(projection).front();
        if (graph.value(addr).param) return false;
        const auto global = ir::NodeId(graph.value(addr).def);
        if (graph.node(global).op != ir::Op::global || graph.imms_of(global).size() != 1 ||
            graph.imms_of(global).front() != std::to_underlying(slots[1].entity)) return false;
      }
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session warm;
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      const auto verify = [&](const std::string& text, const std::string& prototype) {
        pl::Session fresh;
        for (auto* s : {&warm, &fresh}) {
          s->db().set<pp::FileContent>(pp::path_id(header), prototype);
          s->set_source(tu, file, text, "use.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          if (prototype == writable)
            check(front.has_errors() && !object(*s) && !front.messages.empty() &&
                  front.messages.front().offset == text.rfind("__func__"), text);
          else
            check(object(*s) && inspect(*s, *target, text, mode == ast::Compatibility::clang), text);
        }
        check(object(warm) == object(fresh), "function name and header edits agree cold and resident");
      };
      verify(plain, declaration);
      const auto before = object(warm);
      verify(pretty, declaration);
      verify(paired, declaration);
      verify(renamed, declaration);
      verify(plain, writable);
      verify(plain, declaration);
      check(before && before == object(warm), "repair restores the original function-local character array");
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "pretty.cpp", "const char *label(int i) { return __PRETTY_FUNCTION__; }",
                     "pretty.o", {}, config);
      check(object(cpp).has_value(), "C++ retains its own pretty-function array");
    }
  }
}

void resident_pointer_results() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/c23-address/label.c";
  constexpr auto header = "/c23-address/label.h";
  const std::string decl = "typedef const char *Label; Label lookup(int);\n";
  const std::string wrapper = "#include \"label.h\"\nconst char *relay(int code) { return lookup(code); }\n";
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &ast::x86_64_linux;
    const auto edit = [&](pl::Session& session, std::string text) {
      session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
    };
    const auto set = [&](pl::Session& session, std::string text) {
      session.set_source(tu, file, std::move(text), "label.o", {}, config);
    };
    pl::Session warm;
    set(warm, decl + "const char *lookup(int); const volatile void *opaque(void); double *measure(void);\n");
    const auto& empty = warm.get<pl::Tu>({tu}).object;
    check(empty && empty->symbols.empty(), "compatible pointer prototypes emit no symbols");
    edit(warm, decl);
    set(warm, wrapper);
    const auto first = warm.get<pl::Tu>({tu}).object;
    check(first && std::ranges::any_of(first->symbols, [](const auto& s) {
      return !s.defined() && s.name_view() == "lookup";
    }), "a forwarding wrapper references its provider");
    const auto reject = [&](pl::Session& session) {
      edit(session, "const int *lookup(int);\n");
      const auto& front = session.get<pl::TuFront>(tu);
      check(front.has_errors() && front.messages.size() == 1 &&
            front.messages.front().offset == wrapper.find("lookup") &&
            front.messages.front().text == "C pointer assignment requires a compatible pointer or null pointer constant" &&
            !session.get<pl::Tu>({tu}).object, "a header-only result change rejects the returned call");
    };
    reject(warm);
    pl::Session invalid;
    set(invalid, wrapper);
    reject(invalid);
    edit(warm, decl);
    pl::Session cold;
    edit(cold, decl);
    set(cold, wrapper);
    check(first && warm.get<pl::Tu>({tu}).object == first && cold.get<pl::Tu>({tu}).object == first,
          "repair restores the same cold and resident pointer wrapper");

    const std::string address = "static int slot = 41; int *locate(void) { return &slot; } "
                                "int main(void) { int *p = locate(); *p += 1; return *locate(); }";
    set(warm, address);
    const auto& unit = warm.get<pl::TuUnit>(tu);
    check(unit.variables.size() == 1 && unit.functions.size() == 2, address);
    if (unit.variables.size() == 1 && unit.functions.size() == 2) {
      auto& in = warm.interners();
      const auto body = in.ast.get<ast::Compound>(unit.functions.front().body.tree);
      const auto value = in.ast.get<ast::Return>(in.ast.children(body.stmts).front().id).value;
      const auto location = in.ast.get<ast::Unary>(value.id);
      check(location.op == ast::UnaryOp::address_of &&
            location.info.type == ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_)) &&
            in.ast.get<ast::DeclRef>(location.operand.id).entity == unit.variables.front().entity,
            "the returned pointer designates the static object");
    }
    const auto original = image(warm);
    check(original.has_value(), "link a returned static address used for a write and a read");
    auto changed = address;
    changed.replace(changed.find("41"), 2, "16");
    set(warm, changed);
    const auto edited = image(warm);
    pl::Session fresh;
    set(fresh, changed);
    check(edited && edited != original && image(fresh) == edited,
          "editing the addressed object changes the native image and agrees with a cold link");
  }
}

// #3784. N3096 §§6.2.2, 6.4.5 and 6.7.6.3 plus GNU asm labels.
// The declaration remains a single C function even when its ELF spelling changes.
void resident_asm_labels() {
  namespace ast = ycxx::ast;
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    const auto inspect = [&](pl::Session& session, std::string_view label)
        -> std::optional<std::pair<ast::EntityId, ast::QualType>> {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = &ast::x86_64_linux;
      config.compatibility = mode;
      const auto text = std::format("extern int exposed(int);\n"
                                    "extern int exposed(int) __asm__(\"\" \"{}\");\n"
                                    "extern int exposed(int);\n"
                                    "int invoke(int n) {{ return exposed(n); }}\n", label);
      session.set_source(tu, "redirect.c", text, "redirect.o", {}, config);
      const auto& unit = session.get<pl::TuUnit>(tu);
      const auto& native = session.get<pl::Tu>({tu});
      const auto fn = std::ranges::find(unit.entities, std::string_view("exposed"), &pl::Entity::name);
      if (unit.front_failed || !native.errors.empty() || !native.object || fn == unit.entities.end() ||
          std::ranges::count(unit.entities, std::string_view("exposed"), &pl::Entity::name) != 1 ||
          fn->asm_label != label || fn->linkage != ast::Linkage::external) return std::nullopt;
      const auto& object = *native.object;
      unsigned references = 0;
      for (const auto& symbol : object.symbols)
        if (symbol.name_view() == "exposed" || (symbol.name_view().starts_with("wire_") &&
            (symbol.defined() || symbol.name_view() != label))) return std::nullopt;
      for (const auto& section : object.sections)
        for (const auto& relocation : section.relocs) {
          if (relocation.symbol >= object.symbols.size()) return std::nullopt;
          if (object.symbols[relocation.symbol].name_view() == label) ++references;
        }
      if (references != 1) return std::nullopt;
      return std::pair{fn->id, session.interners().canonical(fn->type)};
    };
    pl::Session warm;
    const auto original = inspect(warm, "wire_step");
    const auto bytes = object_bytes(warm);
    check(original && bytes, "the later prototype supplies the sole external call relocation");
    for (const std::string_view label : {"wire_edit", "wire_step"}) {
      pl::Session cold;
      const auto current = inspect(warm, label);
      const auto fresh = inspect(cold, label);
      const auto edited = object_bytes(warm);
      check(current && current == original && fresh && edited && edited == object_bytes(cold) &&
            (edited == bytes) == (label == "wire_step"),
            "editing and restoring only the label keeps C identity and type, with cold-equivalent ELF bytes");
    }
  }
}

// #4680. N3096 §§6.2.1, 6.2.3, 6.2.4, 6.8.1 and 6.8.6.1.
// The second function reuses a label and has a parameter of the same name.
void function_scope_labels() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/jumps/walk.c";
  const auto program = [](std::string_view use, std::string_view label, unsigned limit) {
    return std::format(
        "int walk(int n) {{\n"
        "  if (n < {}) goto {};\n"
        "again: n = n - 1;\n"
        "  if (n) goto again;\n"
        "{}: return n;\n"
        "}}\n", limit, use, label) +
        "int escape(int finish) {\n"
        "  if (finish) { int saved = finish; finish = saved + 1; goto finish; }\n"
        "  return 0;\n"
        "finish: return finish;\n"
        "}\n";
  };
  const auto initial = program("finish", "finish", 1);
  const auto edited = program("leave", "leave", 2);
  const auto missing = program("finish", "leave", 2);
  const auto duplicate = program("leave", "leave: n = 0;\nleave", 2);
  const auto inspect = [](pl::Session& s, const std::string& text, bool cpp) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      if (!cpp) {
        if (!tree.is<ast::Compound>(fn.body.tree)) return false;
        const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
        if (stmts.size() != (i ? 3u : 4u) || !tree.is<ast::If>(stmts.front().id) ||
            !tree.is<ast::Label>(stmts.back().id)) return false;
        const auto exit = tree.get<ast::Label>(stmts.back().id);
        const auto then_branch = tree.get<ast::If>(stmts.front().id).then_;
        if (!tree.is<ast::Return>(exit.stmt.id)) return false;
        const auto at = [&](ast::u32 offset) { return s.byte_offset(tu, {fn.item, fn.body_offset + offset}); };
        if (!i) {
          if (!tree.is<ast::Goto>(then_branch.id) || !tree.is<ast::Label>(stmts[1].id) ||
              !tree.is<ast::If>(stmts[2].id)) return false;
          const auto again = tree.get<ast::Label>(stmts[1].id);
          const auto back = tree.get<ast::If>(stmts[2].id).then_;
          if (!tree.is<ast::ExprStmt>(again.stmt.id) || !tree.is<ast::Goto>(back.id) ||
              in.names.spelling(again.name) != "again" || again.name == exit.name ||
              tree.get<ast::Goto>(then_branch.id).label != exit.name || tree.get<ast::Goto>(back.id).label != again.name ||
              at(stmts[0].at + then_branch.at) != text.find("goto ") ||
              at(stmts[1].at) != text.find("again:") || at(stmts[2].at + back.at) != text.find("goto again") ||
              at(stmts.back().at) != text.find(in.names.spelling(exit.name), text.find("goto again")) ||
              at(stmts.back().at + exit.stmt.at) != text.find("return n;")) return false;
        } else {
          const auto locals = in.seqs.elements(fn.body.locals);
          if (locals.size() != 2 || locals[0].name != exit.name || !tree.is<ast::Compound>(then_branch.id)) return false;
          const auto nested = tree.children(tree.get<ast::Compound>(then_branch.id).stmts);
          if (nested.size() != 3 || !tree.is<ast::Goto>(nested.back().id) ||
              tree.get<ast::Goto>(nested.back().id).label != exit.name) return false;
          const auto result = tree.get<ast::Return>(exit.stmt.id).value;
          if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
          const auto read = tree.get<ast::ImplicitConversion>(result.id);
          if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(read.operand.id) ||
              tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;
        }
      }
      const pl::FnKey key{tu, fn.entity};
      const auto& generated = s.get<pl::FunctionIr>(key);
      if (!generated.body || !ir::verify(*generated.body) || !s.get<pl::Lower>(key).body) return false;
      const auto& graph = *generated.body;
      unsigned exits = 0, repeats = 0;
      for (const auto& node : graph.nodes) {
        if (node.op != ir::Op::br || !(node.flags & ir::bit(ir::Flag::not_constexpr))) continue;
        const auto block = ir::BlockId(node.block);
        const auto edges = graph.succs_of(graph.terminator(block));
        if (edges.size() != 1) return false;
        const auto target = edges.front().target;
        const auto tail = graph.terminator(target);
        if (graph.node(tail).op == ir::Op::cond_br) {
          const auto body = graph.nodes_of(target);
          if (i || std::ranges::count(body, ir::Op::sub, [&](auto n) { return graph.node(n).op; }) != 1)
            return false;
          ++repeats;
          continue;
        }
        // A forward jump may need an intermediate block before the label.
        // Only the outward transfer leaves the scope of saved.
        if (graph.node(tail).op == ir::Op::br) {
          const auto continuation = graph.succs_of(tail);
          if (graph.node(tail).flags || continuation.size() != 1 ||
              graph.node(graph.terminator(continuation.front().target)).op != ir::Op::ret) return false;
          const auto nodes = graph.nodes_of(target);
          if (i) {
            if (nodes.size() != 3 || graph.node(nodes[0]).op != ir::Op::obj__end ||
                graph.node(nodes[1]).op != ir::Op::dealloc) return false;
            const auto slot = graph.operands_of(nodes[0])[1];
            const auto storage = graph.value(slot);
            if (graph.operands_of(nodes[1])[1] != slot || storage.param ||
                graph.node(ir::NodeId(storage.def)).op != ir::Op::alloc ||
                graph.node(ir::NodeId(storage.def)).block != node.block) return false;
          } else if (nodes.size() != 1) return false;
        } else if (i || graph.node(tail).op != ir::Op::ret) return false;
        ++exits;
      }
      if (exits != 1 || repeats != (i ? 0u : 1u)) return false;
    }
    return true;
  };
  for (auto target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = target;
      config.compatibility = mode;
      pl::Session warm;
      for (auto text : {&initial, &edited, &missing, &duplicate, &edited, &initial}) {
        pl::Session cold;
        for (auto s : {&warm, &cold}) {
          s->set_source(tu, file, *text, "walk.o", {}, config);
          const auto& front = s->get<pl::TuFront>(tu);
          const auto& native = s->get<pl::Tu>({tu});
          if (text == &missing || text == &duplicate) {
            const auto site = text == &missing ? text->find("finish;") : text->find("leave: return");
            check(front.has_errors() && !native.object && !front.messages.empty() &&
                  front.messages.front().offset == site, "undefined and duplicate labels identify the offending name");
            if (text == &duplicate && !front.messages.empty()) {
              const auto& notes = front.messages.front().notes;
              check(notes.size() == 1 && notes.front().source && notes.front().source->file == file &&
                    notes.front().source->first.line == 5 && notes.front().source->first.column == 1,
                    "the first definition is the prior label");
            }
          } else {
            check(!front.has_errors() && native.object && inspect(*s, *text, false),
                  "forward, backward and outward jumps retain their targets and scope cleanup");
          }
        }
        check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
              "label edits, failures and repair agree with cold compilation");
      }
      config.standard = ycxx::lex::SourceStandard::cxx26;
      pl::Session cpp;
      cpp.set_source(tu, "walk.cpp", initial, "walk.o", {}, config);
      check(cpp.get<pl::Tu>({tu}).object && inspect(cpp, initial, true), "C++ shares native goto and scope cleanup");
    }
  }
  // Both are valid C with a non-VLA object, outside this first subset.
  pl::Session s;
  for (const std::string_view text : {"int f(void) { goto end; int x = 1; end: return 0; }",
                                      "int f(int n) { top: n = n - 1; int x = n; if (x) goto top; return 0; }"}) {
    source(s, file, std::string(text));
    const auto& front = s.get<pl::TuFront>(tu);
    check(front.has_errors() && !s.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.find("goto ") + 5, text);
  }
}

// #4680. N3096 §§6.2.1 and 6.8.6.1. A typedef can introduce a
// variably modified identifier even though no array object is allocated.
void jumps_across_array_typedefs() {
  constexpr auto file = "/jumps/row.c";
  constexpr std::string_view fixture =
      "void jump_into_row(int width) {\n"
      "    goto inside; //! error\n"
      "    typedef int Row[width];\n"
      "inside:\n"
      "    ;\n"
      "}\n";
  constexpr std::string_view fixed =
      "int f(int n) { goto inside; typedef int Row[4]; inside: return n; }";
  constexpr std::string_view direct =
      "int f(int n) { goto inside; typedef int Row[n]; inside: return n; }";
  constexpr std::string_view nested =
      "int f(int n) { goto inside; { typedef int Row[n]; inside: return n; } }";
  // These jumps are valid C. The unsupported bound must still be diagnosed
  // when the jump does not enter the typedef's scope.
  constexpr std::string_view outward =
      "int f(int n) { { typedef int Row[n]; goto outside; } outside: return n; }";
  constexpr std::string_view within =
      "int f(int n) { typedef int Row[n]; goto inside; inside: return n; }";
  constexpr std::string_view before =
      "int f(int n) { goto before; before: n = n + 1; typedef int Row[n]; return n; }";
  for (auto mode : {ycxx::ast::Compatibility::spec, ycxx::ast::Compatibility::gcc, ycxx::ast::Compatibility::clang}) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &ycxx::ast::x86_64_linux;
    config.compatibility = mode;
    pl::Session baseline;
    constexpr std::string_view bound = "int f(int n) { typedef int Row[n]; return n; }";
    baseline.set_source(tu, file, std::string(bound), "row.o", {}, config);
    const auto& unsupported = baseline.get<pl::TuFront>(tu);
    check(unsupported.has_errors() && !unsupported.messages.empty() &&
          unsupported.messages.front().offset == bound.find("n]"), "unsupported bound without a jump");
    pl::Session warm;
    for (auto text : {fixed, direct, within, nested, outward, before, fixture, direct, fixed}) {
      pl::Session cold;
      for (auto s : {&warm, &cold}) {
        s->set_source(tu, file, std::string(text), "row.o", {}, config);
        const auto& front = s->get<pl::TuFront>(tu);
        const auto& native = s->get<pl::Tu>({tu});
        if (text == fixed) {
          check(!front.has_errors() && native.object, "a jump may bypass a fixed array typedef");
        } else if (text == direct || text == nested || text == fixture) {
          check(front.has_errors() && !native.object && !front.messages.empty() &&
                front.messages.front().offset == text.find("inside;") &&
                front.messages.front().text.contains("variably modified"),
                "entry into a variably modified typedef scope is diagnosed at the goto target");
        } else {
          check(front.has_errors() && !native.object && !front.messages.empty() &&
                front.messages.front().offset == text.find("n]") && !unsupported.messages.empty() &&
                front.messages.front().text == unsupported.messages.front().text, text);
        }
      }
      check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
            "jump scope edits and restoration of a fixed typedef match cold compilation");
    }
  }
}

void write_fixture_object(const char* input, const char* output) {
  std::ifstream file(input);
  std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  check(!text.empty(), "read the independent C caller fixture");
  pl::Session session;
  source(session, input, std::move(text));
  const auto& generated = session.get<pl::Tu>({tu});
  check(generated.errors.empty() && generated.object, "compile the independent C caller fixture");
  if (!generated.object) return;
  const auto bytes = obj::elf::write_object(*generated.object);
  check(bytes.has_value(), "serialize the caller as ELF");
  if (bytes) check(!pl::write_file(output, *bytes, false), "write the independent caller object");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3) write_fixture_object(argv[1], argv[2]);
  else {
    resident(argc == 2 ? std::optional{std::filesystem::path(argv[1])} : std::nullopt);
    function_scope_labels();
    jumps_across_array_typedefs();
    automatic_record_storage();
    automatic_record_aliases();
    scalar_result_record_locals();
    automatic_record_addresses();
    record_link_arguments();
    record_link_value_arguments();
    automatic_record_stores();
    automatic_record_initializers();
    nested_record_initializers();
    parameter_member_initializers();
    empty_array_members();
    automatic_record_arrays();
    positional_record_arrays();
    automatic_record_limits();
    record_pointer_locals();
    named_record_pointer_formals();
    record_pointer_negation();
    record_null_guards();
    record_link_equality();
    indexed_address_equality();
    record_cursor_edits();
    record_link_truth();
    integer_member_reads();
    nested_union_reads();
    nested_payload_stores();
    nested_link_arguments();
    automatic_enum_objects();
    automatic_enum_stores();
    uninitialized_enum_declarations();
    enum_call_stores();
    explicit_enum_arguments();
    enum_call_initializers();
    enum_field_promotions();
    short_member_reads();
    short_member_stores();
    short_member_additions();
    record_subscript_initializers();
    indexed_record_copy(false);
    indexed_record_copy(true);
    record_slot_copies();
    int_array_member_stores();
    integer_array_member_stores();
    indexed_record_member_reads();
    indexed_record_link_equality();
    indexed_pointer_field_stores();
    indexed_member_addresses();
    integer_array_member_reads();
    integer_matrix_stores();
    integer_matrix_row_assignment();
    matrix_row_size_arguments();
    matrix_row_call_arguments();
    record_copy_initializers();
    named_record_assignments();
    integer_record_parameters();
    integer_record_arguments();
    indexed_record_stores();
    integer_member_updates();
    indexed_integer_member_updates();
    unsigned_member_compounds();
    addressed_record_stores();
    integer_member_compound_assignments();
    fixed_array_member_lvalues();
    incoming_record_link();
    incoming_record_store();
    record_link_initializers();
    nested_record_links();
    object_pointer_member_negation();
    callback_member_null_comparisons();
    tagless_pointer_results();
    record_result_locals();
    null_pointer_member_stores();
    integer_member_store_sequences();
    chained_member_stores();
    guarded_member_stores();
    callback_member_stores();
    wide_record_callbacks();
    callback_parameter_calls();
    callback_element_addresses();
    automatic_callback_dispatch();
    callback_member_calls();
    pointer_member_arguments();
    integer_pointer_member_steps();
    integer_pointer_field_arguments();
    record_size_call_arguments();
    callback_pointer_results();
    first_record_pointer_call_stores();
    record_array_dispatch();
    assigned_record_void_calls();
    assigned_record_subscripts();
    record_pointer_slot_guards();
    opaque_record_member_stores();
    opaque_record_call_arguments();
    opaque_enum_conditions();
    direct_call_local_reads();
    resident_null();
    grouped_null_call_arguments();
    resident_null_header();
    address_cancellation();
    grouped_call_edits();
    resident_address();
    resident_indirect_store();
    discarded_call_results();
    calls_in_returning_guards();
    assignment_arguments();
    value_updates();
    record_link_edits();
    void_record_forwarding();
    void_definitions();
    conditional_void_calls();
    conditional_byte_load();
    integer_casts();
    enumerator_array_bounds();
    enumerator_conditions();
    integer_enumerator_arguments();
    enumerator_assignment_operands();
    enumerator_subscripts();
    unsigned_int_initializer_calls();
    unsigned_int_declarations_in_int_bodies();
    narrow_locals();
    resident_wide_forwarding();
    narrow_abi();
    pointer_distances();
    pointer_order();
    pointer_short_circuit();
    pointer_return_abi();
    resident_incomplete_record_results();
    predefined_function_names();
    resident_pointer_results();
    resident_asm_labels();
  }
  return ycxx::unit::result("pipeline.c23_address_call");
}
