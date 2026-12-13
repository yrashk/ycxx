module ycxx.parse;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.ir;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;

namespace ycxx::parse {
namespace {

constexpr u32 max_openmp_unroll_copies = 1024;

struct OpenMpSimdScope {
  bool& active;
  bool saved = active;
  ~OpenMpSimdScope() { active = saved; }
};

struct OpenMpIntegralReduction {
  std::string_view spelling;
  std::string_view completion;
  std::int32_t identity;
  sema::Builtin type = sema::Builtin::int_;
  bool logical = false;
};

constexpr OpenMpIntegralReduction openmp_integral_reductions[] = {
    {"+", "__ycxx_omp_for_reduce_add_int_v1", 0},
    {"*", "__ycxx_omp_for_reduce_multiply_int_v1", 1},
    {"min", "__ycxx_omp_for_reduce_minimum_int_v1", std::numeric_limits<std::int32_t>::max()},
    {"max", "__ycxx_omp_for_reduce_maximum_int_v1", std::numeric_limits<std::int32_t>::min()},
    {"&", "__ycxx_omp_for_reduce_bit_and_uint_v1", -1, sema::Builtin::unsigned_int},
    {"|", "__ycxx_omp_for_reduce_bit_or_uint_v1", 0, sema::Builtin::unsigned_int},
    {"^", "__ycxx_omp_for_reduce_bit_xor_uint_v1", 0, sema::Builtin::unsigned_int},
    {"&&", "__ycxx_omp_for_reduce_logical_and_char_v1", 1, sema::Builtin::char_, true},
    {"||", "__ycxx_omp_for_reduce_logical_or_char_v1", 0, sema::Builtin::char_, true},
};

std::optional<u32> positive_decimal(std::string_view text) {
  if (text.empty() || text.front() < '1' || text.front() > '9') return std::nullopt;
  int value;
  const auto end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, value);
  if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
  return static_cast<u32>(value);
}

auto openmp_aligned_close(std::span<const pp::OpenMpToken> operands) {
  unsigned nested = 0;
  for (auto token = operands.begin(); token != operands.end(); ++token) {
    if (token->kind == Tk::l_paren) ++nested;
    if (token->kind == Tk::r_paren) {
      if (!nested) return token;
      --nested;
    }
  }
  return operands.end();
}

std::optional<bool> openmp_boolean_literal(std::string_view text) {
  if (text == "true" || positive_decimal(text)) return true;
  if (text == "false" || text == "0") return false;
  return std::nullopt;
}

struct OpenMpSchedule {
  u32 chunk;
  bool dynamic;
};

std::optional<OpenMpSchedule> openmp_schedule(std::span<const pp::OpenMpToken>& clauses, bool allow_dynamic) {
  const auto take = [&](std::string_view value) {
    if (clauses.empty() || clauses.front().spelling != value) return false;
    clauses = clauses.subspan(1);
    return true;
  };
  if (!take("(")) return std::nullopt;
  const bool dynamic = allow_dynamic && take("dynamic");
  if (!dynamic && !take("static")) return std::nullopt;
  std::optional<u32> chunk = dynamic ? 1 : 0;
  if (take(",")) {
    if (clauses.empty()) return std::nullopt;
    chunk = positive_decimal(clauses.front().spelling);
    clauses = clauses.subspan(1);
  }
  if (!take(")") || !chunk) return std::nullopt;
  return OpenMpSchedule{*chunk, dynamic};
}

std::optional<ir::MemOrder> openmp_memory_order(pp::OpenMpMemoryOrder order) {
  using enum pp::OpenMpMemoryOrder;
  using ir::MemOrder;
  switch (order) {
  case none: return std::nullopt;
  case relaxed: return MemOrder::relaxed;
  case acquire: return MemOrder::acquire;
  case release: return MemOrder::release;
  case acq_rel: return MemOrder::acq_rel;
  case seq_cst: return MemOrder::seq_cst;
  }
  return std::nullopt;
}

std::optional<ir::MemOrder> openmp_memory_order(std::string_view spelling) {
  return openmp_memory_order(pp::openmp_memory_order(spelling));
}

std::optional<int> masked_filter(std::span<const pp::OpenMpToken> clauses) {
  if (clauses.empty()) return 0;
  if ((clauses.size() != 4 && clauses.size() != 5) || clauses.front().spelling != "filter" ||
      clauses[1].kind != Tk::l_paren || clauses.back().kind != Tk::r_paren) return std::nullopt;
  const bool negative = clauses.size() == 5 && clauses[2].kind == Tk::minus;
  if (clauses.size() == 5 && !negative && clauses[2].kind != Tk::plus) return std::nullopt;
  const std::string_view digits = clauses[clauses.size() - 2].spelling;
  if (digits.empty() || digits.front() < '0' || digits.front() > '9' ||
      (digits.size() > 1 && digits.front() == '0')) return std::nullopt;
  std::int64_t magnitude;
  const auto end = digits.data() + digits.size();
  const auto parsed = std::from_chars(digits.data(), end, magnitude);
  if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
  const auto rank = negative ? -magnitude : magnitude;
  if (rank < std::numeric_limits<int>::min() || rank > std::numeric_limits<int>::max()) return std::nullopt;
  return static_cast<int>(rank);
}

}  // namespace

void Parser::diagnose_openmp_attributes(u32 begin, u32 end) {
  const auto named = [&](u32 index) {
    return r_->tokens[index].kind == Tk::identifier && r_->name(r_->tokens[index]) == "omp";
  };
  if (begin + 4 < end && r_->tokens[begin + 2].kind == Tk::kw_using && named(begin + 3)) {
    s_->diag(begin - begin_, Diag::openmp_directive);
    return;
  }
  unsigned depth = 0;
  for (u32 i = begin + 2; i + 1 < end; ++i) {
    const Tk token = r_->tokens[i].kind;
    if (depth == 0 && named(i) && r_->tokens[i + 1].kind == Tk::coloncolon) {
      s_->diag(begin - begin_, Diag::openmp_directive);
      return;
    }
    if (token == Tk::l_paren) ++depth;
    if (token == Tk::r_paren && depth != 0) --depth;
  }
}

NodeId Parser::openmp_value_operand(NodeId id) {
  return openmp_value_child({id, 0}).id;
}

ast::Child Parser::openmp_value_child(ast::Child expression) {
  const auto& tree = s_->ins().ast;
  while (expression.id != NodeId::none) {
    ast::Child operand;
    if (tree.is<ast::Paren>(expression.id)) operand = tree.get<ast::Paren>(expression.id).operand;
    else if (tree.is<ast::ImplicitConversion>(expression.id)) {
      const auto conversion = tree.get<ast::ImplicitConversion>(expression.id);
      if (conversion.conversion != ast::ConversionKind::lvalue_to_rvalue &&
          conversion.conversion != ast::ConversionKind::to_void) break;
      operand = conversion.operand;
    } else break;
    expression = {operand.id, expression.at + operand.at};
  }
  return expression;
}

std::optional<u32> Parser::openmp_local_ref(NodeId id) {
  const auto& tree = s_->ins().ast;
  id = openmp_value_operand(id);
  if (id != NodeId::none && tree.is<ast::LocalRef>(id)) return tree.get<ast::LocalRef>(id).local;
  return std::nullopt;
}

bool Parser::openmp_control_inputs(NodeId id, std::vector<u32>& inputs) {
  const auto& tree = s_->ins().ast;
  id = openmp_value_operand(id);
  if (id == NodeId::none) return false;
  if (tree.is<ast::LocalRef>(id)) {
    inputs.push_back(tree.get<ast::LocalRef>(id).local);
    return true;
  }
  if (tree.is<ast::Literal>(id)) return true;
  if (tree.is<ast::Unary>(id)) {
    const auto unary = tree.get<ast::Unary>(id);
    return (unary.op == ast::UnaryOp::plus || unary.op == ast::UnaryOp::minus) &&
           openmp_control_inputs(unary.operand.id, inputs);
  }
  if (!tree.is<ast::Binary>(id)) return false;
  const auto binary = tree.get<ast::Binary>(id);
  using enum ast::BinaryOp;
  return (binary.op == add || binary.op == sub || binary.op == mul || binary.op == div || binary.op == rem) &&
         openmp_control_inputs(binary.lhs.id, inputs) && openmp_control_inputs(binary.rhs.id, inputs);
}

std::optional<std::int64_t> Parser::openmp_constant_loop_difference(Ex lower, Ex upper) {
  auto& in = s_->ins();
  const auto integer = [&](std::optional<ConstId> constant) -> std::optional<std::int64_t> {
    if (!constant || !in.values.is<ast::VInt>(*constant)) return std::nullopt;
    return static_cast<std::int32_t>(ast::int_bits(in, *constant).lo);
  };
  const auto lower_constant = integer(s_->constant_probe_value(lower));
  const auto upper_constant = integer(s_->constant_probe_value(upper));
  if (lower_constant && upper_constant) return *upper_constant - *lower_constant;
  if (s_->compatibility() == ast::Compatibility::clang) return std::nullopt;

  const auto literal = [&](NodeId id) -> std::optional<std::int64_t> {
    id = openmp_value_operand(id);
    if (id == NodeId::none || !in.ast.is<ast::Literal>(id)) return std::nullopt;
    return integer(in.ast.get<ast::Literal>(id).value);
  };
  // A common invariant base cancels when each endpoint has a constant displacement.
  const auto endpoint = [&](Ex expression) -> std::pair<NodeId, std::int64_t> {
    const auto id = openmp_value_operand(s_->builder().commit(expression.id));
    if (id != NodeId::none && in.ast.is<ast::Binary>(id)) {
      const auto operation = in.ast.get<ast::Binary>(id);
      if (operation.op == ast::BinaryOp::add || operation.op == ast::BinaryOp::sub) {
        if (const auto offset = literal(operation.rhs.id)) {
          const auto displacement = operation.op == ast::BinaryOp::add ? *offset : -*offset;
          return {openmp_value_operand(operation.lhs.id), displacement};
        }
        if (operation.op == ast::BinaryOp::add)
          if (const auto offset = literal(operation.lhs.id)) return {openmp_value_operand(operation.rhs.id), *offset};
      }
    }
    return {id, 0};
  };
  const auto [lower_base, lower_offset] = endpoint(lower);
  const auto [upper_base, upper_offset] = endpoint(upper);
  if (lower_base != NodeId::none && lower_base == upper_base) return upper_offset - lower_offset;
  return std::nullopt;
}

std::vector<u32> Parser::openmp_captures(NodeId root, u32 offset, std::optional<u32> first_local,
                                       std::optional<OpenMpLoopLocals> loop, std::span<const u32> private_locals,
                                       OpenMpRegion region, std::optional<NameId> critical) {
  std::set<u32> captures;
  const bool standalone_simd = region == OpenMpRegion::simd || region == OpenMpRegion::concurrent_simd;
  const bool worksharing = (loop && !standalone_simd && region != OpenMpRegion::unroll &&
                            region != OpenMpRegion::task) ||
                            region == OpenMpRegion::sections || region == OpenMpRegion::scope;
  const bool restrict_team = worksharing || region == OpenMpRegion::single || region == OpenMpRegion::ordered || critical;
  const bool restrict_masked = (worksharing || region == OpenMpRegion::single) &&
                               s_->compatibility() != ast::Compatibility::spec;
  const bool check_concurrent_api = region == OpenMpRegion::concurrent_simd ||
                                   (region == OpenMpRegion::concurrent_loop &&
                                    (openmp_simd_region_ || s_->compatibility() != ast::Compatibility::clang));
  const auto writes_loop_input = [&](NodeId operand) {
    if (!loop) return false;
    const auto index = openmp_local_ref(operand);
    return index && (*index == loop->induction || index == loop->inner_induction ||
                     std::ranges::contains(loop->control_inputs, *index));
  };
  const auto capture = [&](u32 index) {
    if (first_local && index < *first_local &&
        (!loop || (index != loop->induction && index != loop->inner_induction && index != loop->reduction)) &&
        !std::ranges::binary_search(private_locals, index) &&
        s_->local(index).entity == EntityId::none) captures.insert(index);
  };
  auto check = [&](this auto&& walk, const ast::Red& node) -> void {
    if ((region == OpenMpRegion::parallel || region == OpenMpRegion::teams) && node.is<ast::OpenMpParallel>()) {
      const auto parallel = node.get<ast::OpenMpParallel>();
      for (const auto locals : {parallel.shared, parallel.firstprivate_locals})
        for (const auto local : s_->ins().seqs.elements(locals)) capture(local);
      const auto& tree = s_->ins().ast;
      if (tree.is<ast::OpenMpParallelConditionBody>(parallel.body.id)) {
        const auto condition = tree.get<ast::OpenMpParallelConditionBody>(parallel.body.id).condition;
        walk(ast::Red(tree, condition.id, node.offset() + parallel.body.at + condition.at));
      }
      return;
    }
    const bool nested_worksharing = node.is<ast::OpenMpWorkshare>() || node.is<ast::OpenMpSingle>() ||
                                    node.is<ast::OpenMpSections>() || node.is<ast::OpenMpScope>();
    if (region == OpenMpRegion::concurrent_loop &&
        (node.is<ast::OpenMpTask>() || node.is<ast::OpenMpTaskwait>() || node.is<ast::OpenMpTaskgroup>() ||
         node.is<ast::OpenMpTaskyield>() || node.is<ast::OpenMpCritical>() || node.is<ast::OpenMpMasked>())) {
      s_->diag(node.offset(), Diag::openmp_concurrent_nesting);
      return;
    }
    if ((region == OpenMpRegion::task && (node.is<ast::OpenMpBarrier>() || nested_worksharing ||
                                        node.is<ast::OpenMpMasked>())) ||
        ((region == OpenMpRegion::combined_loop || region == OpenMpRegion::ordered_loop) && node.is<ast::OpenMpTask>())) {
      s_->diag(node.offset(), Diag::openmp_task_nesting);
      return;
    }
    if (node.is<ast::OpenMpOrdered>() && (region == OpenMpRegion::ordered ||
        (loop && region != OpenMpRegion::ordered_loop))) {
      s_->diag(node.offset(), Diag::openmp_ordered_binding);
      return;
    }
    if (region == OpenMpRegion::masked && (node.is<ast::OpenMpBarrier>() || nested_worksharing)) {
      s_->diag(node.offset(), Diag::openmp_masked_team_nesting);
      return;
    }
    if (restrict_team && node.is<ast::OpenMpBarrier>()) {
      s_->diag(node.offset(), Diag::openmp_barrier_nesting);
      return;
    }
    if (restrict_team && nested_worksharing) {
      s_->diag(node.offset(), Diag::openmp_workshare_nesting);
      return;
    }
    if (restrict_masked && node.is<ast::OpenMpMasked>()) {
      s_->diag(node.offset(), Diag::openmp_masked_nesting);
      return;
    }
    if (critical && node.is<ast::OpenMpCritical>() && node.get<ast::OpenMpCritical>().name == *critical) {
      s_->diag(node.offset(), Diag::openmp_critical_nesting);
      return;
    }
    bool unsupported = node.is<ast::Return>() || node.is<ast::Goto>() || node.is<ast::Label>() ||
                       node.is<ast::Throw>() || node.is<ast::TryBlock>() || node.is<ast::CoReturn>() ||
                       node.is<ast::CoAwait>() || node.is<ast::Lambda>() || node.is<ast::OpenMpFor>() ||
                       node.is<ast::OpenMpParallel>() || node.is<ast::OpenMpTeams>() ||
                       node.is<ast::NewObject>() || node.is<ast::DeleteObject>() || node.is<ast::VirtualDelete>() ||
                       node.is<ast::NewArray>() || node.is<ast::DeleteArray>() || node.is<ast::CtorCall>() ||
                       node.is<ast::MemberCall>() || node.is<ast::VirtualMemberCall>() || node.is<ast::StaticInit>();
    if (node.is<ast::LocalVar>()) unsupported |= node.get<ast::LocalVar>().destructor != ast::EntityId::none;
    if (node.is<ast::Call>()) {
      const auto function = node.get<ast::Call>().function;
      unsupported |= function == ast::EntityId::none;
      if ((openmp_simd_region_ || check_concurrent_api) && function != ast::EntityId::none) {
        const auto& declaration = s_->world().entities.rec(function);
        const auto spelling = s_->ins().names.spelling(declaration.name);
        if (check_concurrent_api && declaration.lang == ast::LangLinkage::c && spelling.starts_with("omp_")) {
          s_->diag(node.offset(), Diag::openmp_concurrent_api);
          return;
        }
        unsupported |= openmp_simd_region_ && declaration.lang == ast::LangLinkage::c &&
                       (spelling == "setjmp" || spelling == "longjmp");
      }
    }
    if (node.is<ast::Assign>()) unsupported |= writes_loop_input(node.get<ast::Assign>().lhs.id);
    if (loop && node.is<ast::AtomicCall>()) {
      const auto atomic = node.get<ast::AtomicCall>();
      if (atomic.op != ast::AtomicOp::load && atomic.op != ast::AtomicOp::fence) {
        const auto& tree = s_->ins().ast;
        const auto address = tree.children(atomic.args).front().id;
        if (tree.is<ast::Unary>(address)) {
          const auto unary = tree.get<ast::Unary>(address);
          unsupported |= unary.op == ast::UnaryOp::address_of && writes_loop_input(unary.operand.id);
        }
      }
    }
    if (node.is<ast::Unary>()) {
      const auto unary = node.get<ast::Unary>();
      using enum ast::UnaryOp;
      if (unary.op == pre_inc || unary.op == pre_dec || unary.op == post_inc || unary.op == post_dec)
        unsupported |= writes_loop_input(unary.operand.id);
    }
    const bool brk = node.is<ast::Break>();
    const bool cont = node.is<ast::Continue>();
    const bool case_label = node.is<ast::Case>() || node.is<ast::Default>();
    if (brk || (cont && !loop) || case_label) {
      const ast::Red* parent = node.parent();
      while (parent) {
        if (!case_label && (parent->is<ast::While>() || parent->is<ast::Do>() || parent->is<ast::For>())) break;
        if (cont && (parent->is<ast::OpenMpWorkshare>() || parent->is<ast::OpenMpUnroll>() ||
                     parent->is<ast::OpenMpTile>() || parent->is<ast::OpenMpStripe>() ||
                     parent->is<ast::OpenMpFuseLoop>() || parent->is<ast::OpenMpFlatten>())) break;
        if (!cont && parent->is<ast::Switch>()) break;
        parent = parent->parent();
      }
      unsupported |= parent == nullptr;
    }
    if (node.is<ast::LocalRef>()) capture(node.get<ast::LocalRef>().local);
    if (node.is<ast::OpenMpTask>()) {
      const auto task = node.get<ast::OpenMpTask>();
      for (const auto locals : {task.shared, task.firstprivate_locals})
        for (const auto local : s_->ins().seqs.elements(locals)) capture(local);
      for (const auto& dependence : s_->ins().seqs.elements(task.dependences)) capture(dependence.local);
      const auto& tree = s_->ins().ast;
      auto task_body = task.body;
      if (tree.is<ast::OpenMpTaskReductionBody>(task_body.id)) {
        const auto reduction = tree.get<ast::OpenMpTaskReductionBody>(task_body.id);
        if (reduction.item.local != ast::OpenMpLoop::no_reduction) capture(reduction.item.local);
        task_body = {reduction.body.id, task_body.at + reduction.body.at};
      }
      if (tree.is<ast::OpenMpTaskFinalBody>(task_body.id)) {
        const auto condition = tree.get<ast::OpenMpTaskFinalBody>(task_body.id).condition;
        walk(ast::Red(tree, condition.id, node.offset() + task_body.at + condition.at));
      }
      if (tree.is<ast::OpenMpTaskloopBody>(task_body.id)) {
        const auto taskloop = tree.get<ast::OpenMpTaskloopBody>(task_body.id);
        for (const auto local : s_->ins().seqs.elements(taskloop.lastprivate_locals)) capture(local);
        const auto controls = tree.get<ast::OpenMpTaskloopControl>(taskloop.control.id);
        for (const auto expression : {controls.loop, controls.immediate, controls.final})
          if (expression.id != NodeId::none)
            walk(ast::Red(tree, expression.id, node.offset() + task_body.at + taskloop.control.at + expression.at));
      }
      return;
    }
    if (node.is<ast::OpenMpTaskgroup>()) {
      const auto group = node.get<ast::OpenMpTaskgroup>();
      if (group.reduction.local != ast::OpenMpLoop::no_reduction) capture(group.reduction.local);
    }
    if (node.is<ast::OpenMpTaskwait>()) {
      for (const auto& dependence : s_->ins().seqs.elements(node.get<ast::OpenMpTaskwait>().dependences))
        capture(dependence.local);
    }
    if (node.is<ast::OpenMpSimd>()) {
      const auto simd = node.get<ast::OpenMpSimd>();
      if (simd.data.id != NodeId::none) {
        const auto data = s_->ins().ast.get<ast::OpenMpSimdData>(simd.data.id);
        for (const auto local : s_->ins().seqs.elements(data.lastprivate_locals)) capture(local);
        if (data.reduction != ast::OpenMpLoop::no_reduction) capture(data.reduction);
      }
    }
    if (node.is<ast::OpenMpScope>()) {
      for (const auto& reduction : s_->ins().seqs.elements(node.get<ast::OpenMpScope>().reductions))
        if (reduction.item.global == EntityId::none) capture(reduction.item.local);
    }
    if (node.is<ast::OpenMpFuseLoop>()) {
      const auto fused = node.get<ast::OpenMpFuseLoop>();
      if (fused.predeclared) capture(s_->ins().ast.get<ast::OpenMpLoop>(fused.control.id).induction);
    }
    if (node.is<ast::OpenMpWorkshare>()) {
      const auto workshare = node.get<ast::OpenMpWorkshare>();
      const auto& tree = s_->ins().ast;
      const auto capture_loop = [&](NodeId id) {
        const auto control = tree.get<ast::OpenMpLoop>(id);
        if (control.has_reduction()) capture(control.reduction);
        if (control.lastprivate_index != ast::OpenMpLastprivateIndex::none) capture(control.induction);
      };
      if (tree.is<ast::OpenMpCollapsedLoop>(workshare.loop.id)) {
        const auto loops = tree.get<ast::OpenMpCollapsedLoop>(workshare.loop.id);
        capture_loop(loops.outer.id);
        capture_loop(loops.inner.id);
      } else if (tree.is<ast::OpenMpLoop>(workshare.loop.id)) capture_loop(workshare.loop.id);
    }
    if (unsupported) s_->diag(node.offset(), Diag::openmp_region);
    else node.for_each_child(walk);
  };
  check(ast::Red(s_->ins().ast, root, offset));
  return {captures.begin(), captures.end()};
}

EntityId Parser::openmp_worker_entity() {
  const auto rank_type = s_->builtin(sema::Builtin::unsigned_int);
  const auto env_type = s_->types().pointer(s_->builtin(sema::Builtin::void_));
  const QualType parameters[] = {env_type, rank_type, rank_type};
  constexpr auto c = ast::LangLinkage::c;
  const auto type = s_->types().function(s_->builtin(sema::Builtin::int_), parameters, false, c,
                                         ast::Cv::none, ast::RefQual::none, true);
  const auto owner = s_->ins().entities.fp(s_->current_function);
  const auto name = s_->ins().names.intern(std::format("__ycxx_omp_worker_{:016x}{:016x}_{}",
                                                       owner.hi, owner.lo, openmp_ordinal_++));
  return s_->world().entities.entity({sema::EntityKind::function, name, type, c,
                                      ast::Linkage::internal, {}, s_->current_function});
}

bool Parser::openmp_task_dependence(u32 begin, std::span<const pp::OpenMpToken>& clauses,
                                    std::vector<ast::OpenMpDependence>& dependences, bool allow_mutex) {
  const auto take = [&](std::string_view token) {
    if (clauses.empty() || clauses.front().spelling != token) return false;
    clauses = clauses.subspan(1);
    return true;
  };
  const auto invalid = [&] {
    s_->diag(begin, allow_mutex ? Diag::openmp_task_mutex_depend : Diag::openmp_task_depend);
    return false;
  };
  if (!take("(")) return invalid();
  using enum ast::OpenMpDependenceKind;
  auto kind = read;
  if (take("out") || take("inout")) kind = write;
  else if (allow_mutex && take("mutexinoutset")) kind = mutex;
  else if (!take("in")) return invalid();
  if (!take(":")) return invalid();
  do {
    if (clauses.empty() || clauses.front().kind != Tk::identifier) return invalid();
    const auto name = s_->ins().names.intern(clauses.front().spelling);
    clauses = clauses.subspan(1);
    const auto expression = s_->name_expr(name, begin, begin + 1);
    if (!expression.ok()) return false;
    const auto ref = s_->as<ast::LocalRef>(expression);
    if (!ref || s_->local(ref->local).entity != EntityId::none) return invalid();
    auto type = s_->types().canonical(s_->local(ref->local).type);
    if (s_->types().is_reference(type)) type = s_->types().canonical(s_->types().referee(type));
    if (!s_->types().is_scalar(type)) return invalid();
    dependences.push_back({ref->local, kind});
  } while (take(","));
  return take(")") || invalid();
}

bool Parser::openmp_task_affinity(u32 begin, std::span<const pp::OpenMpToken>& clauses) {
  const auto take = [&](Tk token) {
    if (clauses.empty() || clauses.front().kind != token) return false;
    clauses = clauses.subspan(1);
    return true;
  };
  const auto before = s_->diag_count();
  const auto invalid = [&] {
    if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_task_affinity);
    return false;
  };
  const auto name = [&]() -> Ex {
    if (clauses.empty() || clauses.front().kind != Tk::identifier) return {};
    const auto spelling = clauses.front().spelling;
    clauses = clauses.subspan(1);
    return s_->name_expr(s_->ins().names.intern(spelling), begin, begin + 1);
  };
  const auto bound = [&] {
    if (clauses.empty()) return false;
    const auto spelling = clauses.front().spelling;
    if (spelling == "0" || positive_decimal(spelling)) {
      clauses = clauses.subspan(1);
      return true;
    }
    const auto value = name();
    return value.ok() && s_->types().is_integral(value.type());
  };
  if (!take(Tk::l_paren)) return invalid();
  do {
    const auto item = name();
    if (!item.ok() || !item.glvalue() || !s_->types().is_object(item.type())) return invalid();
    if (take(Tk::l_square)) {
      const auto type = s_->types().canonical(item.type());
      if (!s_->types().is_array(type) &&
          (!s_->types().is_pointer(type) || !s_->types().is_object(s_->types().pointee(type)))) return invalid();
      if (!bound() || (take(Tk::colon) && !bound()) || !take(Tk::r_square)) return invalid();
    }
  } while (take(Tk::comma));
  return take(Tk::r_paren) || invalid();
}

Ex Parser::openmp_scalar_condition(u32 begin, std::span<const pp::OpenMpToken> tokens) {
  const auto operand = [&](const pp::OpenMpToken& token) -> Ex {
    if (token.spelling == "true" || token.spelling == "false")
      return s_->bool_literal(token.spelling == "true", begin, begin + 1);
    if (token.kind == Tk::identifier) {
      const auto expression = s_->name_expr(s_->ins().names.intern(token.spelling), begin, begin + 1);
      if (!expression.ok()) return {};
      const auto ref = s_->as<ast::LocalRef>(expression);
      if (!ref || s_->local(ref->local).entity != EntityId::none || !s_->types().is_integral(expression.type())) return {};
      return expression;
    }
    const auto value = token.spelling == "0" ? std::optional(u32{0}) : positive_decimal(token.spelling);
    if (!value) return {};
    const auto type = s_->builtin(sema::Builtin::int_);
    return s_->literal(type, s_->world().values.integer(type, *value), ast::ValueCategory::prvalue, begin, begin + 1);
  };
  if (tokens.size() == 1) {
    const auto expression = operand(tokens.front());
    return expression.ok() ? s_->to_bool(expression, begin) : Ex{};
  }
  if (tokens.size() != 3 || (tokens[1].spelling != "==" && tokens[1].spelling != "!=")) return {};
  const auto left = operand(tokens.front());
  const auto right = operand(tokens.back());
  if (!left.ok() || !right.ok()) return {};
  using sema::Sema;
  return s_->binary(tokens[1].spelling == "==" ? Sema::BinOp::eq : Sema::BinOp::ne, left, right, begin);
}

std::optional<ast::OpenMpReductionItem> Parser::openmp_reduction_storage(Ex expression) {
  if (const auto ref = s_->as<ast::LocalRef>(expression)) {
    const auto local = s_->local(ref->local);
    if (local.entity == EntityId::none) return ast::OpenMpReductionItem{.local = ref->local};
    if (!s_->types().is_reference(local.type)) return ast::OpenMpReductionItem{.global = local.entity};
  }
  if (const auto ref = s_->as<ast::DeclRef>(expression); ref && !ref->reference &&
      s_->world().entities.rec(ref->entity).kind == sema::EntityKind::variable)
    return ast::OpenMpReductionItem{.global = ref->entity};
  return std::nullopt;
}

std::optional<ast::OpenMpReductionItem> Parser::openmp_task_reduction_item(
    u32 begin, std::span<const pp::OpenMpToken>& tokens) {
  const auto malformed = [&] {
    s_->diag(begin, Diag::openmp_task_reduction_item);
    return std::nullopt;
  };
  if (tokens.size() < 5 || tokens[0].spelling != "(" || tokens[1].spelling != "+" || tokens[2].spelling != ":" ||
      tokens[3].kind != Tk::identifier || tokens[4].spelling != ")") return malformed();
  const auto expression = s_->name_expr(s_->ins().names.intern(tokens[3].spelling), begin, begin + 1);
  if (!expression.ok()) return std::nullopt;
  if (s_->types().canonical(expression.type()) != s_->builtin(sema::Builtin::int_)) return malformed();
  tokens = tokens.subspan(5);
  if (const auto item = openmp_reduction_storage(expression)) return item;
  return malformed();
}

std::optional<Parser::OpenMpDataClauses> Parser::openmp_data_clauses(
    u32 begin, std::span<const pp::OpenMpToken> clauses, OpenMpDataConstruct construct) {
  const bool sections = construct == OpenMpDataConstruct::sections;
  const bool workshare = sections || construct == OpenMpDataConstruct::worksharing_loop;
  const bool taskloop = construct == OpenMpDataConstruct::taskloop;
  const bool simd = construct == OpenMpDataConstruct::simd;
  const bool distribute = construct == OpenMpDataConstruct::teams_distribute;
  const bool teams = construct == OpenMpDataConstruct::teams || distribute;
  const bool explicit_task = construct == OpenMpDataConstruct::task;
  const bool task = explicit_task || taskloop;
  const bool combined_sections = construct == OpenMpDataConstruct::combined_sections;
  const auto take = [&](std::string_view token) {
    if (clauses.empty() || clauses.front().spelling != token) return false;
    clauses = clauses.subspan(1);
    return true;
  };
  const auto malformed = [&] {
    const auto diagnostic = taskloop ? Diag::openmp_taskloop_clause
                          : task ? Diag::openmp_task_clause
                          : sections ? Diag::openmp_sections_clause
                          : workshare ? Diag::openmp_workshare_clause
                          : combined_sections ? Diag::openmp_parallel_sections_clause
                          : simd ? Diag::openmp_simd_clause
                          : teams ? Diag::openmp_teams_clause : Diag::openmp_parallel_clause;
    s_->diag(begin, diagnostic);
    return std::nullopt;
  };
  OpenMpDataClauses result;
  bool default_seen = false;
  constexpr u8 shared_attribute = 1;
  constexpr u8 private_attribute = 2;
  constexpr u8 firstprivate_attribute = 4;
  constexpr u8 lastprivate_attribute = 8;
  const bool split_attributes = construct == OpenMpDataConstruct::combined_loop &&
                                s_->compatibility() == ast::Compatibility::spec;
  std::map<u32, u8> listed;
  const auto integer = s_->builtin(sema::Builtin::int_);
  const auto single_precision = s_->builtin(sema::Builtin::float_);
  const auto double_precision = s_->builtin(sema::Builtin::double_);
  while (!clauses.empty()) {
    take(",");
    if (result.taskloop_nogroup && s_->compatibility() == ast::Compatibility::clang &&
        !clauses.empty() && clauses.front().kind == Tk::l_paren) {
      s_->diag(begin, Diag::openmp_taskloop_extra_tokens);
      break;
    }
    if (sections && take("nowait")) {
      if (result.nowait) return malformed();
      result.nowait = true;
      continue;
    }
    if ((construct == OpenMpDataConstruct::parallel || combined_sections) && take("if")) {
      const auto invalid = [&] {
        s_->diag(begin, Diag::openmp_parallel_condition);
        return std::nullopt;
      };
      if (result.parallel_condition || !take("(") || (take("parallel") && !take(":"))) return invalid();
      const auto close = std::ranges::find(clauses, Tk::r_paren, &pp::OpenMpToken::kind);
      if (close == clauses.end()) return invalid();
      const auto end = static_cast<std::size_t>(close - clauses.begin());
      const auto before = s_->diag_count();
      const auto expression = openmp_scalar_condition(begin, clauses.first(end));
      if (!expression.ok()) {
        if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_parallel_condition);
        return std::nullopt;
      }
      result.parallel_condition = expression;
      clauses = clauses.subspan(end + 1);
      continue;
    }
    if (construct == OpenMpDataConstruct::parallel && s_->compatibility() != ast::Compatibility::gcc) {
      if (take("message")) {
        if (result.parallel_message || !take("(") || clauses.empty() || clauses.front().kind != Tk::string_lit)
          return malformed();
        const auto& spelling = clauses.front().spelling;
        if (spelling.size() < 2 || spelling.front() != '"' || spelling.back() != '"') return malformed();
        lex::Literal literal{};
        literal.spelling = spelling;
        std::array run{&literal};
        bool invalid = false;
        lex::concatenate_strings(run, [&](std::size_t, u32, lex::LexDiag, u64, u64) { invalid = true; });
        clauses = clauses.subspan(1);
        if (invalid || literal.bad || !take(")")) return malformed();
        result.parallel_message = s_->rvalue(s_->string_literal(literal, begin, begin + 1));
        continue;
      }
      if (take("severity")) {
        if (result.parallel_warning || !take("(")) return malformed();
        const bool warning = take("warning");
        if ((!warning && !take("fatal")) || !take(")")) return malformed();
        result.parallel_warning = warning;
        continue;
      }
    }
    if (taskloop && take("nogroup")) {
      if (result.taskloop_nogroup) return malformed();
      result.taskloop_nogroup = true;
      continue;
    }
    const bool grainsize = taskloop && take("grainsize");
    if (grainsize || (taskloop && take("num_tasks"))) {
      if (result.task_count || result.taskloop_grainsize || !take("(")) return malformed();
      if (take("strict")) {
        if (!take(":")) return malformed();
      } else if (take("relaxed")) {
        if (s_->compatibility() != ast::Compatibility::spec || !take(":")) return malformed();
      }
      const bool negative = take("-");
      if (clauses.empty()) return malformed();
      const auto spelling = clauses.front().spelling;
      auto count = positive_decimal(spelling);
      clauses = clauses.subspan(1);
      if ((!count && spelling != "0") || !take(")")) return malformed();
      if (negative || !count) {
        if (s_->compatibility() != ast::Compatibility::gcc) return malformed();
        s_->diag(begin, Diag::openmp_taskloop_granularity_nonpositive);
        count = 1;
      }
      (grainsize ? result.taskloop_grainsize : result.task_count) = *count;
      continue;
    }
    const bool implicit_reduction = taskloop && take("reduction");
    if (implicit_reduction || (task && take("in_reduction"))) {
      if (result.taskloop_reduction || result.task_in_reduction) return malformed();
      const auto item = openmp_task_reduction_item(begin, clauses);
      if (!item) return std::nullopt;
      (implicit_reduction ? result.taskloop_reduction : result.task_in_reduction) = item;
      continue;
    }
    if (explicit_task && take("depend")) {
      if (!openmp_task_dependence(begin, clauses, result.dependences, true)) return std::nullopt;
      continue;
    }
    if (explicit_task && take("affinity")) {
      if (!openmp_task_affinity(begin, clauses)) return std::nullopt;
      continue;
    }
    const bool taskloop_if = taskloop && take("if");
    if (taskloop_if || (taskloop && take("final"))) {
      auto& condition = taskloop_if ? result.taskloop_immediate : result.task_final;
      if (condition) return malformed();
      if (!take("(")) {
        if (taskloop_if || s_->compatibility() != ast::Compatibility::spec) return malformed();
        condition = s_->bool_literal(true, begin, begin + 1);
        continue;
      }
      if (taskloop_if && take("taskloop") && !take(":")) return malformed();
      const auto close = std::ranges::find(clauses, Tk::r_paren, &pp::OpenMpToken::kind);
      if (close == clauses.end()) return malformed();
      const auto count = static_cast<std::size_t>(close - clauses.begin());
      const auto before = s_->diag_count();
      const auto expression = openmp_scalar_condition(begin, clauses.first(count));
      if (!expression.ok()) {
        if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_taskloop_condition);
        return std::nullopt;
      }
      condition = taskloop_if ? s_->unary(ast::UnaryOp::not_, expression, begin, begin + 1, begin) : expression;
      clauses = clauses.subspan(count + 1);
      continue;
    }
    if (explicit_task && take("if")) {
      if (result.task_condition || !take("(") || (take("task") && !take(":")) || clauses.empty())
        return malformed();
      result.task_condition = openmp_boolean_literal(clauses.front().spelling);
      clauses = clauses.subspan(1);
      if (!result.task_condition || !take(")")) return malformed();
      continue;
    }
    if (explicit_task && take("final")) {
      if (result.task_final) return malformed();
      if (!take("(")) {
        if (s_->compatibility() != ast::Compatibility::spec) return malformed();
        result.task_final = s_->bool_literal(true, begin, begin + 1);
        continue;
      }
      if (clauses.empty()) return malformed();
      const auto operand = clauses.front();
      clauses = clauses.subspan(1);
      if (!take(")")) return malformed();
      if (const auto literal = openmp_boolean_literal(operand.spelling)) {
        result.task_final = s_->bool_literal(*literal, begin, begin + 1);
      } else {
        if (operand.kind != Tk::identifier) return malformed();
        const auto expression = s_->name_expr(s_->ins().names.intern(operand.spelling), begin, begin + 1);
        if (!expression.ok()) return std::nullopt;
        const auto ref = s_->as<ast::LocalRef>(expression);
        if (!ref || s_->local(ref->local).entity != ast::EntityId::none ||
            !s_->types().is_integral(expression.type())) return malformed();
        const auto condition = s_->to_bool(expression, begin);
        if (!condition.ok()) return std::nullopt;
        result.task_final = condition;
      }
      continue;
    }
    if (distribute && take("dist_schedule")) {
      if (result.distribute_chunk) return malformed();
      const auto schedule = openmp_schedule(clauses, false);
      if (!schedule) return malformed();
      result.distribute_chunk = schedule->chunk;
      continue;
    }
    if (teams) {
      const bool num_teams = take("num_teams");
      if (num_teams || take("thread_limit")) {
        auto& destination = num_teams ? result.teams : result.team_thread_limit;
        if (destination || !take("(") || clauses.empty()) return malformed();
        const auto count = positive_decimal(clauses.front().spelling);
        clauses = clauses.subspan(1);
        if (!count || !take(")")) return malformed();
        destination = *count;
        continue;
      }
    }
    if (!workshare && !task && !simd && !teams && !result.threads && take("num_threads")) {
      if (!take("(") || clauses.empty()) return malformed();
      if (construct == OpenMpDataConstruct::parallel && s_->compatibility() != ast::Compatibility::gcc) {
        if (take("strict")) {
          if (!take(":")) return malformed();
          result.strict_threads = true;
        } else if (s_->compatibility() == ast::Compatibility::spec && take("relaxed")) {
          if (!take(":")) return malformed();
        }
      }
      if (clauses.empty()) return malformed();
      const auto count = positive_decimal(clauses.front().spelling);
      clauses = clauses.subspan(1);
      if (!count || !take(")")) return malformed();
      result.threads = *count;
      continue;
    }
    if (!workshare && !task && !simd && take("default")) {
      if (default_seen || !take("(")) return malformed();
      if (!take("shared")) {
        if (!teams || !take("none")) return malformed();
        result.teams_default_none = true;
      }
      if (!take(")")) return malformed();
      default_seen = true;
      continue;
    }
    const bool privatize = take("private");
    if (combined_sections && privatize) return malformed();
    const bool firstprivate = !privatize && (task || sections || construct == OpenMpDataConstruct::parallel) &&
                              take("firstprivate");
    const bool lastprivate = !privatize && !firstprivate && (taskloop || simd) && take("lastprivate");
    if ((!privatize && !firstprivate && !lastprivate && (workshare || simd || !take("shared"))) || !take("("))
      return malformed();
    do {
      if (clauses.empty() || clauses.front().kind != Tk::identifier) return malformed();
      const auto name = s_->ins().names.intern(clauses.front().spelling);
      clauses = clauses.subspan(1);
      const auto expression = s_->name_expr(name, begin, begin + 1);
      if (!expression.ok()) return std::nullopt;
      const auto ref = s_->as<ast::LocalRef>(expression);
      if (!ref || s_->local(ref->local).entity != EntityId::none) {
        s_->diag(begin, Diag::openmp_data_item);
        return std::nullopt;
      }
      const auto attribute = firstprivate ? firstprivate_attribute : lastprivate ? lastprivate_attribute
          : privatize ? private_attribute : shared_attribute;
      auto& attributes = listed[ref->local];
      const auto combined = attributes | attribute;
      const bool repeated = attributes & attribute;
      const bool first_and_last = combined == (firstprivate_attribute | lastprivate_attribute);
      const bool clang_repetition = repeated && (firstprivate || lastprivate) &&
                                    s_->compatibility() == ast::Compatibility::clang;
      if (lastprivate && repeated && !clang_repetition) {
        s_->diag(begin, Diag::openmp_lastprivate_duplicate);
        return std::nullopt;
      }
      if ((combined & lastprivate_attribute) && (combined & (shared_attribute | private_attribute))) {
        s_->diag(begin, simd ? Diag::openmp_simd_lastprivate_conflict : Diag::openmp_taskloop_lastprivate_conflict);
        return std::nullopt;
      }
      const bool mixed_copy = first_and_last && !repeated;
      if (attributes != 0 && (combined & firstprivate_attribute) && !clang_repetition && !mixed_copy) {
        s_->diag(begin, Diag::openmp_firstprivate_conflict);
        return std::nullopt;
      }
      if (attributes != 0 && !repeated && !mixed_copy && !split_attributes) {
        s_->diag(begin, Diag::openmp_data_conflict);
        return std::nullopt;
      }
      attributes |= attribute;
      const auto type = s_->types().canonical(s_->local(ref->local).type);
      if (lastprivate && (ast::cv_of(type) != ast::Cv::none || !openmp_task_value_type(type))) {
        s_->diag(begin, simd ? Diag::openmp_simd_lastprivate_type : Diag::openmp_taskloop_lastprivate_type);
        return std::nullopt;
      }
      if ((privatize || firstprivate) && type != integer && type != single_precision && type != double_precision &&
          !(task && openmp_task_value_type(type))) {
        s_->diag(begin, task ? Diag::openmp_task_capture
                             : firstprivate ? Diag::openmp_firstprivate_type : Diag::openmp_private_type);
        return std::nullopt;
      }
    } while (take(","));
    if (!take(")")) return malformed();
  }
  if (result.taskloop_reduction && result.taskloop_nogroup) {
    s_->diag(begin, Diag::openmp_taskloop_nogroup_reduction);
    return std::nullopt;
  }
  const auto reduction = result.taskloop_reduction ? result.taskloop_reduction : result.task_in_reduction;
  if (reduction && listed.contains(reduction->local)) {
    s_->diag(begin, Diag::openmp_taskloop_reduction_conflict);
    return std::nullopt;
  }
  for (const auto& [local, attributes] : listed) {
    if (attributes & shared_attribute) result.shared_locals.push_back(local);
    if ((attributes & private_attribute) || ((attributes & lastprivate_attribute) && !(attributes & firstprivate_attribute)))
      result.private_locals.push_back(local);
    if (attributes & firstprivate_attribute) result.firstprivate_locals.push_back(local);
    if (attributes & lastprivate_attribute) result.lastprivate_locals.push_back(local);
  }
  return result;
}

bool Parser::openmp_has_structured_body(NodeId root) {
  const auto& tree = s_->ins().ast;
  return tree.is<ast::Compound>(root) || tree.is<ast::ExprStmt>(root) || tree.is<ast::If>(root) ||
         tree.is<ast::IfConsteval>(root) || tree.is<ast::Switch>(root) || tree.is<ast::For>(root) ||
         tree.is<ast::While>(root) || tree.is<ast::Do>(root) || tree.is<ast::OpenMpCritical>(root) ||
         tree.is<ast::OpenMpTask>(root) || tree.is<ast::OpenMpUnroll>(root) || tree.is<ast::OpenMpSimd>(root) ||
         tree.is<ast::OpenMpTile>(root) || tree.is<ast::OpenMpStripe>(root) ||
         tree.is<ast::OpenMpFuse>(root) || tree.is<ast::OpenMpFlatten>(root) ||
         tree.is<ast::OpenMpSingle>(root) || tree.is<ast::OpenMpScope>(root) || tree.is<ast::OpenMpOrdered>(root) ||
         tree.is<ast::OpenMpMasked>(root) || tree.is<ast::OpenMpWorkshare>(root) || tree.is<ast::OpenMpSections>(root) ||
         tree.is<ast::OpenMpTaskgroup>(root);
}

bool Parser::openmp_task_shared(u32 local) const {
  const auto* parallel = openmp_parallel_context_;
  if (!parallel || local >= parallel->first_local || std::ranges::binary_search(parallel->private_locals, local))
    return false;
  for (const auto* task = openmp_task_context_; task; task = task->parent)
    if (local >= task->first_local || local == task->reduction || std::ranges::binary_search(task->private_locals, local) ||
        std::ranges::binary_search(task->firstprivate_locals, local))
      return false;
  for (const auto* workshare = openmp_workshare_context_; workshare; workshare = workshare->parent)
    if (workshare->induction == local || std::ranges::binary_search(workshare->private_locals, local))
      return false;
  return true;
}

bool Parser::openmp_task_value_type(QualType type) const {
  if (s_->types().is_pointer(type)) return true;
  const auto builtin = s_->types().builtin_of(type);
  if (!builtin || type != s_->builtin(*builtin)) return false;
  const auto& target = s_->world().target;
  return *builtin == sema::Builtin::float_ || *builtin == sema::Builtin::double_ ||
         (ast::is_integral(*builtin) && ast::width_of(target, *builtin) <= u32{target.pointer_size} * 8u);
}

Ex Parser::openmp_workshare_body(Ex init, std::span<const u32> private_locals, bool concurrent) {
  std::optional<u32> induction;
  if (init.ok()) {
    const auto root = s_->builder().commit(init.id);
    const auto& tree = s_->ins().ast;
    if (tree.is<ast::DeclStmt>(root)) {
      const auto decls = tree.children(tree.get<ast::DeclStmt>(root).decls);
      if (decls.size() == 1 && tree.is<ast::LocalVar>(decls.front().id))
        induction = tree.get<ast::LocalVar>(decls.front().id).local;
    } else if (tree.is<ast::ExprStmt>(root)) {
      const auto assignment = openmp_value_operand(tree.get<ast::ExprStmt>(root).expr.id);
      if (assignment != NodeId::none && tree.is<ast::Assign>(assignment))
        induction = openmp_local_ref(tree.get<ast::Assign>(assignment).lhs.id);
    }
  }
  const OpenMpWorkshareContext context{openmp_workshare_context_, private_locals, induction, concurrent};
  struct RestoreContext {
    const OpenMpWorkshareContext*& current;
    const OpenMpWorkshareContext* saved;
    ~RestoreContext() { current = saved; }
  } restore{openmp_workshare_context_, std::exchange(openmp_workshare_context_, &context)};
  return substatement();
}

Ex Parser::openmp_parallel_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, bool sections,
                                     std::function_ref<Ex()> parse_body) {
  const auto construct = sections ? OpenMpDataConstruct::combined_sections : OpenMpDataConstruct::parallel;
  const auto parsed = openmp_data_clauses(begin, clauses, construct);
  if (is(Tk::r_brace) || is(Tk::eof) || (!parsed && !is(Tk::l_brace))) {
    if (parsed) s_->diag(begin, Diag::openmp_parallel_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!parsed) return sections ? openmp_sections_body(pos(), {}) : substatement();
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return substatement();
  }
  const u32 first_local = static_cast<u32>(s_->locals().size());
  std::vector<u32> privatized;
  privatized.reserve(parsed->private_locals.size() + parsed->firstprivate_locals.size());
  std::ranges::merge(parsed->private_locals, parsed->firstprivate_locals, std::back_inserter(privatized));
  const Ex body = [&] {
    const OpenMpParallelContext context{first_local, privatized};
    struct RestoreContext {
      const OpenMpParallelContext*& current;
      const OpenMpParallelContext* saved;
      ~RestoreContext() { current = saved; }
    } restore{openmp_parallel_context_, std::exchange(openmp_parallel_context_, &context)};
    return parse_body();
  }();
  if (!body.ok()) return body;
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  if (!openmp_has_structured_body(root) && !s_->ins().ast.is<ast::OpenMpParallel>(root)) {
    s_->diag(begin, Diag::openmp_parallel_body);
    return body;
  }
  auto shared_locals = openmp_captures(root, body.begin, first_local, std::nullopt,
                                       parsed->private_locals, OpenMpRegion::parallel);
  // Only references in the region require a firstprivate copy (OpenMP 6.1 §7.3.3).
  std::vector<u32> copied_locals;
  std::erase_if(shared_locals, [&](u32 local) {
    if (!std::ranges::binary_search(parsed->firstprivate_locals, local)) return false;
    copied_locals.push_back(local);
    return true;
  });
  const auto shared = builder.seq(std::span<const u32>(shared_locals));
  const auto private_locals = builder.seq(std::span<const u32>(parsed->private_locals));
  const auto firstprivate_locals = builder.seq(std::span<const u32>(copied_locals));
  const auto worker = openmp_worker_entity();
  ast::Child worker_body{builder.adopt(root), body.begin - begin};
  if (parsed->parallel_condition || parsed->strict_threads) {
    auto runtime = EntityId::none;
    Ex message;
    const bool clang = s_->compatibility() == ast::Compatibility::clang;
    const bool warning = parsed->parallel_warning.value_or(false);
    const bool custom = parsed->strict_threads && (warning || parsed->parallel_message);
    if (clang || parsed->strict_threads) {
      const auto void_type = s_->builtin(sema::Builtin::void_);
      const auto bool_type = s_->builtin(sema::Builtin::bool_);
      const auto char_type = s_->types().add_cv(s_->builtin(sema::Builtin::char_), ast::Cv::const_);
      const auto message_type = s_->types().pointer(char_type);
      const QualType params[] = {s_->types().pointer(void_type), s_->types().pointer(s_->world().entities.rec(worker).type),
                                 s_->builtin(sema::Builtin::unsigned_int), bool_type, message_type, bool_type};
      auto entry = "__ycxx_omp_parallel_if_clang_v1";
      if (custom) {
        entry = clang ? "__ycxx_omp_parallel_diagnostic_clang_v1" : "__ycxx_omp_parallel_diagnostic_v1";
        message = parsed->parallel_message ? *parsed->parallel_message :
                  s_->convert(s_->nullptr_literal(begin, begin + 1), message_type, begin);
      } else if (parsed->strict_threads) {
        entry = clang ? "__ycxx_omp_parallel_strict_clang_v1" : "__ycxx_omp_parallel_strict_v1";
      }
      runtime = openmp_runtime_entity(entry, void_type, std::span(params).first(custom ? 6 : 4));
    }
    const auto condition = parsed->parallel_condition ? *parsed->parallel_condition
        : s_->bool_literal(true, begin, begin + 1);
    const auto configured = s_->node(ast::OpenMpParallelConditionBody{
        worker_body, sema::Sema::at(condition, begin), runtime, sema::Sema::at(message, begin), warning}, begin, pos());
    worker_body = sema::Sema::at(configured, begin);
  }
  return s_->node(ast::OpenMpParallel{worker_body, shared, private_locals,
                                      firstprivate_locals, worker, parsed->threads}, begin, pos());
}

EntityId Parser::openmp_runtime_entity(std::string_view name, sema::Builtin result) {
  return openmp_runtime_entity(name, s_->builtin(result), {});
}

EntityId Parser::openmp_runtime_entity(std::string_view name, QualType result, std::span<const QualType> params) {
  constexpr auto linkage = ast::LangLinkage::c;
  const auto type = s_->types().function(result, params, false, linkage,
                                         ast::Cv::none, ast::RefQual::none, true);
  return s_->world().entities.entity({sema::EntityKind::function, s_->ins().names.intern(name), type, linkage,
                                      ast::Linkage::external, {}, EntityId::none});
}

Ex Parser::openmp_barrier_statement(u32 begin, bool has_operands) {
  if (has_operands || !s_->openmp_function()) {
    s_->diag(begin, has_operands ? Diag::openmp_barrier_operands : Diag::openmp_context);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto runtime = openmp_runtime_entity("__ycxx_omp_barrier_v1", sema::Builtin::void_);
  return s_->node(ast::OpenMpBarrier{runtime}, begin, pos());
}

Ex Parser::openmp_teams_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, bool distribute) {
  const auto data = openmp_data_clauses(begin, clauses, distribute ? OpenMpDataConstruct::teams_distribute
                                                                  : OpenMpDataConstruct::teams);
  if (is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, Diag::openmp_teams_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!data) return substatement();
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return substatement();
  }
  if (openmp_teams_region_ || openmp_parallel_context_ || openmp_task_context_ || openmp_workshare_context_) {
    s_->diag(begin, Diag::openmp_teams_nesting);
    return substatement();
  }
  const auto first_local = static_cast<u32>(s_->locals().size());
  openmp_teams_region_ = true;
  if (!distribute) openmp_loop_default_binding_ = OpenMpLoopBinding::teams;
  const auto body = distribute ? openmp_distribute_loop(begin, data->distribute_chunk.value_or(0)) : substatement();
  openmp_teams_region_ = false;
  if (!body.ok()) return body;
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  if (!openmp_has_structured_body(root) && !s_->ins().ast.is<ast::OpenMpParallel>(root)) {
    s_->diag(begin, Diag::openmp_teams_body);
    return body;
  }
  const auto captures = openmp_captures(root, body.begin, first_local, std::nullopt,
                                        data->private_locals, OpenMpRegion::teams);
  if (data->teams_default_none && std::ranges::any_of(captures, [&](u32 local) {
        return !std::ranges::binary_search(data->shared_locals, local);
      })) {
    s_->diag(begin, Diag::openmp_teams_default_none);
    return body;
  }
  const auto worker = openmp_worker_entity();
  const auto void_type = s_->builtin(sema::Builtin::void_);
  const auto unsigned_type = s_->builtin(sema::Builtin::unsigned_int);
  const auto params = std::array{s_->types().pointer(void_type),
                                s_->types().pointer(s_->world().entities.rec(worker).type), unsigned_type, unsigned_type};
  const auto symbol = s_->compatibility() == ast::Compatibility::clang ? "__ycxx_omp_teams_clang_v1"
                                                                       : "__ycxx_omp_teams_v1";
  const auto runtime = openmp_runtime_entity(symbol, void_type, params);
  const auto shared = builder.seq(std::span<const u32>(captures));
  const auto private_locals = builder.seq(std::span<const u32>(data->private_locals));
  return s_->node(ast::OpenMpTeams{{builder.adopt(root), body.begin - begin}, shared, private_locals,
                                  worker, runtime, data->teams, data->team_thread_limit}, begin, pos());
}

Ex Parser::openmp_distribute_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  if (!openmp_teams_region_ || openmp_parallel_context_ || openmp_task_context_) {
    s_->diag(begin, Diag::openmp_distribute_binding);
    return is(Tk::kw_for) ? for_statement() : s_->node(ast::ExprStmt{}, begin, pos());
  }
  std::optional<u32> chunk = 0;
  if (!clauses.empty()) {
    if (clauses.front().spelling == "dist_schedule") {
      clauses = clauses.subspan(1);
      const auto schedule = openmp_schedule(clauses, false);
      chunk = schedule ? std::optional(schedule->chunk) : std::nullopt;
    }
  }
  if (!chunk || !clauses.empty()) {
    s_->diag(begin, Diag::openmp_distribute_clause);
    return is(Tk::kw_for) ? for_statement() : s_->node(ast::ExprStmt{}, begin, pos());
  }
  return openmp_distribute_loop(begin, *chunk);
}

Ex Parser::openmp_distribute_loop(u32 begin, u32 chunk) {
  if (!is(Tk::kw_for)) {
    s_->diag(begin, Diag::openmp_distribute_loop);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto statement = for_statement();
  if (!statement.ok()) return statement;
  auto& builder = s_->builder();
  const auto root = builder.commit(statement.id);
  const auto control = openmp_canonical_control(root, statement.begin, statement.end, OpenMpCanonicalForm::league);
  if (!control) {
    s_->diag(begin, Diag::openmp_distribute_loop);
    return statement;
  }
  const auto body_begin = statement.begin + control->body.at;
  openmp_captures(s_->ins().ast.get<ast::For>(root).body.id, body_begin, std::nullopt,
                  OpenMpLoopLocals{control->induction, std::nullopt, control->inputs});
  auto loop = builder.get<ast::OpenMpLoop>(control->loop.id);
  loop.chunk = chunk;
  const auto canonical = s_->node(loop, statement.begin, statement.end);
  const auto team = openmp_runtime_entity("omp_get_team_num", sema::Builtin::int_);
  const auto teams = openmp_runtime_entity("omp_get_num_teams", sema::Builtin::int_);
  const auto no_private = builder.seq(std::span<const u32>{});
  return s_->node(ast::OpenMpWorkshare{sema::Sema::at(canonical, begin), {control->body.id, body_begin - begin},
                                       no_private, team, teams}, begin, pos());
}

bool Parser::openmp_flush_list(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  const auto invalid = [&] {
    s_->diag(begin, Diag::openmp_flush_list);
    return false;
  };
  if (clauses.size() < 3 || clauses.back().kind != Tk::r_paren) return invalid();
  auto items = clauses.subspan(1, clauses.size() - 2);
  while (!items.empty()) {
    if (items.front().kind != Tk::identifier) return invalid();
    const auto item = s_->name_expr(s_->ins().names.intern(items.front().spelling), begin, begin + 1);
    if (!item.ok()) return false;
    if (s_->types().is_function(item.type()) ? s_->compatibility() == ast::Compatibility::spec : !item.glvalue())
      return invalid();
    items = items.subspan(1);
    if (items.empty()) break;
    if (items.front().kind != Tk::comma || items.size() == 1) return invalid();
    items = items.subspan(1);
  }
  return true;
}

void Parser::openmp_ignored_suffix(u32 begin, Diag warning, std::size_t count) {
  const auto& directive = r_->openmp_directives[r_->tokens[begin_ + begin].payload];
  const auto at = s_->diagnostic_location(begin);
  const auto suffix = engine::DiagnosticTokenSlice{u32(directive.tokens.size() - count), u32(count)};
  engine::Diagnostic report{at, sema::diag_id(warning), {}, engine::DiagnosticRange{at, 1, suffix}};
  report.notes.push_back({{}, sema::diag_id(Diag::openmp_ignored_suffix_help), {}, true});
  s_->emit_diagnostic(std::move(report));
}

Ex Parser::openmp_flush_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  using ir::MemOrder;
  const auto empty = [&] { return s_->node(ast::ExprStmt{}, begin, pos()); };
  if (!clauses.empty() && clauses.front().kind == Tk::l_paren) {
    if (!s_->openmp_function()) {
      s_->diag(begin, Diag::openmp_context);
      return empty();
    }
    if (!openmp_flush_list(begin, clauses)) return empty();
    // The specification permits a list flush to use the list-free seq_cst operation.
    return s_->openmp_flush(MemOrder::seq_cst, begin, pos());
  }
  auto order = std::optional(MemOrder::seq_cst);
  if (!clauses.empty()) {
    if (clauses.front().spelling == ",") clauses = clauses.subspan(1);
    order = clauses.empty() ? std::nullopt : openmp_memory_order(clauses.front().spelling);
    if (order && clauses.size() > 1) {
      if (*order != MemOrder::relaxed && s_->compatibility() == ast::Compatibility::clang &&
          clauses[1].kind == Tk::l_paren) {
        openmp_ignored_suffix(begin, Diag::openmp_flush_extra_tokens, clauses.size() - 1);
      } else {
        order.reset();
      }
    }
  }
  if (!order || *order == MemOrder::relaxed || !s_->openmp_function()) {
    s_->diag(begin, !order || *order == MemOrder::relaxed ? Diag::openmp_flush_clause : Diag::openmp_context);
    return empty();
  }
  return s_->openmp_flush(*order, begin, pos());
}

bool Parser::openmp_league_size_query(NodeId id) {
  const auto& tree = s_->ins().ast;
  const auto query = openmp_value_operand(id);
  if (!tree.is<ast::Call>(query)) return false;
  const auto call = tree.get<ast::Call>(query);
  if (call.function == EntityId::none || !tree.children(call.args).empty()) return false;
  const auto& function = s_->world().entities.rec(call.function);
  return function.lang == ast::LangLinkage::c && s_->ins().names.spelling(function.name) == "omp_get_num_teams";
}

std::optional<u32> Parser::openmp_positive_step(NodeId increment_id, u32 induction) {
  const auto& tree = s_->ins().ast;
  const auto step = openmp_value_operand(increment_id);
  if (tree.is<ast::Unary>(step)) {
    const auto increment = tree.get<ast::Unary>(step);
    if ((increment.op == ast::UnaryOp::pre_inc || increment.op == ast::UnaryOp::post_inc) &&
        openmp_local_ref(increment.operand.id) == induction) return 1;
    return std::nullopt;
  }
  if (!tree.is<ast::Assign>(step)) return std::nullopt;
  const auto increment = tree.get<ast::Assign>(step);
  const auto stride = openmp_value_operand(increment.rhs.id);
  if (increment.op != ast::AssignOp::add || openmp_local_ref(increment.lhs.id) != induction ||
      !tree.is<ast::Literal>(stride) ||
      s_->types().canonical(s_->expression_info(stride).type) != s_->builtin(sema::Builtin::int_))
    return std::nullopt;
  const auto value = tree.get<ast::Literal>(stride).value;
  if (!s_->ins().values.is<ast::VInt>(value)) return std::nullopt;
  const auto distance = static_cast<std::int32_t>(ast::int_bits(s_->ins(), value).lo);
  return distance > 0 ? std::optional(static_cast<u32>(distance)) : std::nullopt;
}

std::optional<Parser::OpenMpCanonicalLoopParts> Parser::openmp_canonical_loop_parts(
    NodeId root, bool allow_positive_stride, bool allow_league_query) {
  const auto& tree = s_->ins().ast;
  if (!tree.is<ast::For>(root)) return std::nullopt;
  const auto loop = tree.get<ast::For>(root);
  std::optional<u32> induction;
  ast::Child initial;
  if (tree.is<ast::DeclStmt>(loop.init.id)) {
    const auto declarations = tree.children(tree.get<ast::DeclStmt>(loop.init.id).decls);
    if (declarations.size() != 1 || !tree.is<ast::LocalVar>(declarations.front().id)) return std::nullopt;
    const auto object = tree.get<ast::LocalVar>(declarations.front().id);
    induction = object.local;
    initial = {object.init.id, loop.init.at + declarations.front().at + object.init.at};
  } else if (tree.is<ast::ExprStmt>(loop.init.id)) {
    const auto expression = tree.get<ast::ExprStmt>(loop.init.id).expr;
    const auto initialization = openmp_value_child({expression.id, loop.init.at + expression.at});
    if (!tree.is<ast::Assign>(initialization.id)) return std::nullopt;
    const auto assignment = tree.get<ast::Assign>(initialization.id);
    if (assignment.op != ast::AssignOp::assign) return std::nullopt;
    induction = openmp_local_ref(assignment.lhs.id);
    initial = {assignment.rhs.id, initialization.at + assignment.rhs.at};
  }
  const auto integer = s_->builtin(sema::Builtin::int_);
  const auto comparison = openmp_value_child(loop.condition);
  if (!induction || s_->local(*induction).entity != EntityId::none ||
      s_->types().canonical(s_->local(*induction).type) != integer || initial.id == NodeId::none ||
      !tree.is<ast::Binary>(comparison.id) || loop.body.id == NodeId::none)
    return std::nullopt;
  const auto condition = tree.get<ast::Binary>(comparison.id);
  const bool inclusive = condition.op == ast::BinaryOp::le;
  if ((!inclusive && condition.op != ast::BinaryOp::lt) || openmp_local_ref(condition.lhs.id) != induction ||
      s_->types().canonical(s_->expression_info(condition.rhs.id).type) != integer) return std::nullopt;
  const auto step = openmp_positive_step(loop.increment.id, *induction);
  if (!step || (!allow_positive_stride && *step != 1)) return std::nullopt;
  std::vector<u32> inputs;
  if (!openmp_control_inputs(initial.id, inputs) ||
      (!openmp_control_inputs(condition.rhs.id, inputs) &&
       !(allow_league_query && openmp_league_size_query(condition.rhs.id))) ||
      std::ranges::contains(inputs, *induction)) return std::nullopt;
  return OpenMpCanonicalLoopParts{*induction, std::move(inputs), initial,
                                  {condition.rhs.id, comparison.at + condition.rhs.at}, loop.body, inclusive, *step};
}

std::optional<Parser::OpenMpCanonicalControl> Parser::openmp_canonical_control(
    NodeId root, u32 begin, u32 end, OpenMpCanonicalForm form) {
  auto parts = openmp_canonical_loop_parts(root, form == OpenMpCanonicalForm::strided,
                                          form == OpenMpCanonicalForm::league);
  if (!parts) return std::nullopt;
  auto& builder = s_->builder();
  parts->initial.id = builder.adopt(parts->initial.id);
  parts->bound.id = builder.adopt(parts->bound.id);
  parts->body.id = builder.adopt(parts->body.id);
  const auto bounds = s_->node(ast::OpenMpLoopBounds{parts->initial, parts->bound, parts->step}, begin, end);
  const auto canonical = s_->node(ast::OpenMpLoop{sema::Sema::at(bounds, begin), parts->induction,
                                                ast::OpenMpLoop::no_reduction, 0, 0, parts->inclusive}, begin, end);
  return OpenMpCanonicalControl{parts->induction, std::move(parts->inputs), sema::Sema::at(canonical, begin), parts->body};
}

bool Parser::openmp_aligned_items(u32 begin, u32 offset, std::span<const pp::OpenMpToken> operands,
                                  std::map<NameId, u32>& aligned) {
  const auto at = s_->diagnostic_location(begin);
  const auto range = [at](u32 token, u32 width = 1) {
    return engine::DiagnosticRange{at, 1, engine::DiagnosticTokenSlice{token, width}};
  };
  const auto separator = std::ranges::find(operands, Tk::colon, &pp::OpenMpToken::kind);
  if (separator != operands.end()) {
    if (operands.end() - separator != 2 || !positive_decimal(separator[1].spelling)) {
      const auto value = separator + 1 == operands.end() ? separator : separator + 1;
      engine::Diagnostic report{at, sema::diag_id(Diag::openmp_aligned_value), {},
          range(offset + u32(value - operands.begin()), u32(operands.end() - value))};
      report.notes.push_back({{}, sema::diag_id(Diag::openmp_aligned_value_help), {}, true});
      s_->emit_diagnostic(std::move(report));
      return false;
    }
    operands = operands.first(static_cast<std::size_t>(separator - operands.begin()));
  }
  if (operands.empty() || operands.size() % 2 == 0) return false;
  for (std::size_t i = 0; i < operands.size(); i += 2) {
    if (operands[i].kind != Tk::identifier || (i && operands[i - 1].kind != Tk::comma)) return false;
    const auto name = s_->ins().names.intern(operands[i].spelling);
    const auto [previous, fresh] = aligned.try_emplace(name, offset + u32(i));
    if (!fresh) {
      engine::Diagnostic report{at, sema::diag_id(Diag::openmp_aligned_repeat), {s_->arg(name)}, range(offset + u32(i))};
      report.notes.push_back({range(previous->second), sema::diag_id(Diag::openmp_aligned_first), {s_->arg(name)}});
      report.notes.push_back({{}, sema::diag_id(Diag::openmp_aligned_repeat_help), {}, true});
      s_->emit_diagnostic(std::move(report));
      return false;
    }
    const auto object = s_->name_expr(name, begin, begin + 1);
    if (!object.ok() || !object.glvalue()) return false;
    auto type = s_->types().canonical(object.type());
    if (s_->types().is_reference(type)) type = s_->types().canonical(s_->types().referee(type));
    if (!s_->types().is_pointer(type) && !s_->types().is_array(type)) {
      engine::Diagnostic report{at, sema::diag_id(Diag::openmp_aligned_item_type),
          {s_->arg(name), s_->arg(type)}, range(offset + u32(i))};
      report.notes.push_back({{}, sema::diag_id(Diag::openmp_aligned_item_help), {}, true});
      s_->emit_diagnostic(std::move(report));
      return false;
    }
  }
  return true;
}

Ex Parser::openmp_simd_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  Ex condition;
  std::optional<u32> simdlen, safelen;
  std::optional<u32> reduction;
  std::vector<pp::OpenMpToken> data_clauses;
  std::map<NameId, u32> aligned;
  const auto& written_tokens = r_->openmp_directives[r_->tokens[begin_ + begin].payload].tokens;
  bool concurrent = false, nontemporal = false;
  const auto before = s_->diag_count();
  const bool valid = [&] {
    bool first = true;
    while (!clauses.empty()) {
      if (!first && clauses.front().kind == Tk::comma) clauses = clauses.subspan(1);
      first = false;
      if (clauses.size() < 4 || clauses[1].kind != Tk::l_paren) return false;
      const auto name = clauses.front().spelling;
      const auto tail = clauses.subspan(2);
      const auto close = name == "aligned" ? openmp_aligned_close(tail)
                                         : std::ranges::find(tail, Tk::r_paren, &pp::OpenMpToken::kind);
      if (close == clauses.end()) return false;
      const auto count = static_cast<std::size_t>(close - clauses.begin()) + 1;
      const auto offset = u32(written_tokens.size() - clauses.size() + 2);
      const auto clause = clauses.first(count);
      auto operands = clause.subspan(2, count - 3);
      clauses = clauses.subspan(count);
      if (name == "if" && !condition.ok()) {
        if (operands.size() >= 2 && operands[0].spelling == "simd" && operands[1].kind == Tk::colon)
          operands = operands.subspan(2);
        condition = openmp_scalar_condition(begin, operands);
        if (!condition.ok()) return false;
      } else if (name == "private" || name == "lastprivate") {
        data_clauses.insert(data_clauses.end(), clause.begin(), clause.end());
      } else if (name == "reduction") {
        const auto bad_reduction = [&] {
          s_->diag(begin, Diag::openmp_simd_reduction);
          return false;
        };
        if (reduction || operands.size() != 3 || operands[0].kind != Tk::plus || operands[1].kind != Tk::colon ||
            operands[2].kind != Tk::identifier) return bad_reduction();
        const auto expression = s_->name_expr(s_->ins().names.intern(operands[2].spelling), begin, begin + 1);
        if (!expression.ok()) return false;
        const auto local = s_->as<ast::LocalRef>(expression);
        const auto type = s_->types().canonical(expression.type());
        if (!local || s_->local(local->local).entity != EntityId::none ||
            (type != s_->builtin(sema::Builtin::int_) && type != s_->builtin(sema::Builtin::float_) &&
             type != s_->builtin(sema::Builtin::double_))) return bad_reduction();
        reduction = local->local;
      } else if (name == "aligned") {
        if (!openmp_aligned_items(begin, offset, operands, aligned)) {
          if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_simd_alignment);
          return false;
        }
      } else if (name == "simdlen" && !simdlen && operands.size() == 1) {
        simdlen = positive_decimal(operands.front().spelling);
        if (!simdlen) return false;
      } else if (name == "safelen" && !safelen && operands.size() == 1) {
        safelen = positive_decimal(operands.front().spelling);
        if (!safelen) return false;
      } else if (name == "order" && !concurrent && operands.size() == 1 && operands.front().spelling == "concurrent") {
        concurrent = true;
      } else if (name == "nontemporal" && !nontemporal && !operands.empty() && operands.size() % 2 == 1) {
        nontemporal = true;
        for (std::size_t i = 0; i < operands.size(); i += 2) {
          if (operands[i].kind != Tk::identifier || (i && operands[i - 1].kind != Tk::comma)) return false;
          const auto object = s_->name_expr(s_->ins().names.intern(operands[i].spelling), begin, begin + 1);
          if (!object.ok() || !object.glvalue() || s_->types().is_function(object.type())) return false;
        }
      } else return false;
    }
    return true;
  }();
  if (!valid && !s_->has_error_since(before)) s_->diag(begin, Diag::openmp_simd_clause);
  auto data = openmp_data_clauses(begin, data_clauses, OpenMpDataConstruct::simd);
  if (simdlen && safelen && *simdlen > *safelen) s_->diag(begin, Diag::openmp_simd_length);
  if (concurrent && safelen && s_->compatibility() == ast::Compatibility::spec)
    s_->diag(begin, Diag::openmp_simd_concurrent_safelen);
  if (!is(Tk::kw_for)) {
    s_->diag(begin, Diag::openmp_simd_loop);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return for_statement();
  }
  const OpenMpSimdScope simd_scope{openmp_simd_region_};
  openmp_simd_region_ = true;
  const auto loop = for_statement();
  if (!loop.ok() || !data) return loop;
  auto& builder = s_->builder();
  const auto root = builder.commit(loop.id);
  const auto parts = openmp_canonical_loop_parts(root, true);
  if (!parts) {
    s_->diag(begin, Diag::openmp_simd_loop);
    return loop;
  }
  const auto private_local = [&](u32 local) { return std::ranges::binary_search(data->private_locals, local); };
  if (reduction && (*reduction == parts->induction || private_local(*reduction) ||
                    std::ranges::contains(parts->inputs, *reduction))) {
    s_->diag(begin, Diag::openmp_simd_reduction_conflict);
    return loop;
  }
  if (std::ranges::any_of(parts->inputs, private_local)) {
    s_->diag(begin, Diag::openmp_private_bound);
    return loop;
  }
  const OpenMpLoopLocals locals{parts->induction, reduction, parts->inputs};
  openmp_captures(parts->body.id, loop.begin + parts->body.at, std::nullopt, locals, {},
                  concurrent ? OpenMpRegion::concurrent_simd : OpenMpRegion::simd);
  const auto& tree = s_->ins().ast;
  auto index = ast::OpenMpLastprivateIndex::none;
  const bool predeclared = tree.is<ast::ExprStmt>(tree.get<ast::For>(root).init.id);
  if (predeclared && (s_->compatibility() == ast::Compatibility::clang || !private_local(parts->induction) ||
                      std::ranges::binary_search(data->lastprivate_locals, parts->induction)))
    index = s_->compatibility() == ast::Compatibility::clang ? ast::OpenMpLastprivateIndex::nonempty
                                                            : ast::OpenMpLastprivateIndex::including_empty;
  std::erase(data->private_locals, parts->induction);
  std::erase(data->lastprivate_locals, parts->induction);
  Ex bindings;
  if (!data->private_locals.empty() || reduction) {
    const auto private_locals = builder.seq(std::span<const u32>(data->private_locals));
    const auto lastprivate_locals = builder.seq(std::span<const u32>(data->lastprivate_locals));
    bindings = s_->node(ast::OpenMpSimdData{private_locals, lastprivate_locals,
                                           reduction.value_or(ast::OpenMpLoop::no_reduction)}, begin, pos());
  }
  return s_->node(ast::OpenMpSimd{sema::Sema::at(loop, begin), sema::Sema::at(condition, begin),
                                  sema::Sema::at(bindings, begin),
                                  predeclared ? parts->induction : ast::OpenMpSimd::no_induction, index}, begin, pos());
}

Ex Parser::openmp_task_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, bool taskloop, bool simd) {
  const auto construct = taskloop ? OpenMpDataConstruct::taskloop : OpenMpDataConstruct::task;
  auto data = openmp_data_clauses(begin, clauses, construct);
  if (is(Tk::r_brace) || is(Tk::eof)) {
    if (data) s_->diag(begin, taskloop ? Diag::openmp_taskloop_loop : Diag::openmp_task_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!data) return substatement();
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return substatement();
  }

  const auto reduction = data->taskloop_reduction ? data->taskloop_reduction : data->task_in_reduction;
  const auto reduction_local = reduction && reduction->local != ast::OpenMpLoop::no_reduction
                                   ? std::optional(reduction->local) : std::nullopt;
  const auto first_local = static_cast<u32>(s_->locals().size());
  const Ex body = [&] {
    const OpenMpSimdScope simd_scope{openmp_simd_region_};
    openmp_simd_region_ |= simd;
    const OpenMpTaskContext context{openmp_task_context_, first_local, data->private_locals, data->firstprivate_locals,
                                    reduction_local};
    struct RestoreContext {
      const OpenMpTaskContext*& current;
      const OpenMpTaskContext* saved;
      ~RestoreContext() { current = saved; }
    } restore{openmp_task_context_, std::exchange(openmp_task_context_, &context)};
    if (taskloop && is(Tk::kw_for)) return for_statement(std::span<const u32>(data->private_locals));
    return substatement();
  }();
  if (!body.ok()) return body;
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  auto control = taskloop ? openmp_canonical_control(root, body.begin, body.end) : std::nullopt;
  if (taskloop && !control) {
    s_->diag(begin, Diag::openmp_taskloop_loop);
    return body;
  }
  if (!taskloop && !openmp_has_structured_body(root)) {
    s_->diag(begin, Diag::openmp_task_body);
    return body;
  }
  const auto shared_capture = [&](u32 local) {
    const bool explicit_shared = std::ranges::binary_search(data->shared_locals, local);
    const bool explicit_copy = std::ranges::binary_search(data->firstprivate_locals, local);
    const bool explicit_private = std::ranges::binary_search(data->private_locals, local);
    return explicit_shared || (!explicit_copy && !explicit_private && openmp_task_shared(local));
  };
  auto lastprivate_index = ast::OpenMpLastprivateIndex::none;
  if (control) {
    const auto induction = control->induction;
    if (induction == reduction_local || std::ranges::binary_search(data->shared_locals, induction) ||
        std::ranges::binary_search(data->firstprivate_locals, induction)) {
      s_->diag(begin, Diag::openmp_taskloop_index_data);
      return body;
    }
    if (std::ranges::binary_search(data->lastprivate_locals, induction)) {
      lastprivate_index = s_->compatibility() == ast::Compatibility::spec ? ast::OpenMpLastprivateIndex::including_empty
                                                                         : ast::OpenMpLastprivateIndex::nonempty;
    }
    std::erase(data->private_locals, induction);
    // A worker's private copy is distinct from the bound object evaluated by the encounterer.
    std::erase_if(control->inputs, [&](u32 local) { return local == reduction_local || !shared_capture(local); });
  }
  const auto loop_locals = control ? std::optional(OpenMpLoopLocals{control->induction, reduction_local,
                                                                  control->inputs})
                                   : std::nullopt;
  const auto task_body = control ? s_->ins().ast.get<ast::For>(root).body : ast::Child{root, 0};
  const auto captures = openmp_captures(task_body.id, body.begin + task_body.at, first_local, loop_locals,
                                        {}, OpenMpRegion::task);
  std::vector<u32> shared, firstprivate, lastprivate;
  for (const auto local : captures) {
    if (local == reduction_local) continue;
    if (std::ranges::binary_search(data->lastprivate_locals, local) &&
        (s_->compatibility() != ast::Compatibility::clang ||
         !std::ranges::binary_search(data->firstprivate_locals, local))) lastprivate.push_back(local);
    if (std::ranges::binary_search(data->private_locals, local)) continue;
    if (shared_capture(local)) {
      shared.push_back(local);
      continue;
    }
    const auto type = s_->types().canonical(s_->local(local).type);
    // An implicit firstprivate snapshot may copy a read-only scalar.
    const auto snapshot = ast::cv_of(type) == ast::Cv::const_ ? ast::without_cv(type) : type;
    if (!openmp_task_value_type(snapshot)) {
      s_->diag(begin, Diag::openmp_task_capture);
      return body;
    }
    firstprivate.push_back(local);
  }
  const auto worker = openmp_worker_entity();
  const auto void_type = s_->builtin(sema::Builtin::void_);
  const auto opaque = s_->types().pointer(void_type);
  const auto size = s_->builtin(s_->world().target.size_type);
  const auto callback = s_->types().pointer(s_->world().entities.rec(worker).type);
  const auto locations = s_->types().pointer(opaque);
  const bool dependences = !data->dependences.empty();
  const bool mutex = std::ranges::contains(data->dependences, ast::OpenMpDependenceKind::mutex,
                                           &ast::OpenMpDependence::kind);
  const auto boolean = s_->builtin(sema::Builtin::bool_);
  const QualType args[] = {opaque, size, callback, locations, size, locations, size, boolean, boolean};
  const QualType mutex_args[] = {opaque, size, callback, locations, size, locations, size, locations, size, boolean, boolean};
  const bool immediate = !data->task_condition.value_or(true);
  auto symbol = dependences ? "__ycxx_omp_task_submit_depend_v1" : "__ycxx_omp_task_submit_v1";
  if (immediate)
    symbol = dependences ? "__ycxx_omp_task_execute_depend_v1" : "__ycxx_omp_task_execute_v1";
  std::size_t argument_count = dependences ? 7 : 3;
  ast::Child callback_body{builder.adopt(root), body.begin - begin};
  if (data->task_final || data->taskloop_immediate) {
    symbol = "__ycxx_omp_task_submit_final_v1";
    argument_count = std::size(args);
  }
  if ((data->task_final || mutex) && !control) {
    const auto final_condition = data->task_final ? *data->task_final : s_->bool_literal(false, begin, begin + 1);
    const auto final_body = s_->node(ast::OpenMpTaskFinalBody{callback_body, sema::Sema::at(final_condition, begin),
                                                              immediate}, begin, pos());
    callback_body = sema::Sema::at(final_body, begin);
  }
  if (control) {
    if (lastprivate_index != ast::OpenMpLastprivateIndex::none)
      lastprivate.insert(std::ranges::lower_bound(lastprivate, control->induction), control->induction);
    const auto threads = data->task_count || data->taskloop_grainsize ? EntityId::none
        : openmp_runtime_entity("omp_get_num_threads", sema::Builtin::int_);
    const auto copy_out = builder.seq(std::span<const u32>(lastprivate));
    const auto immediate_child = data->taskloop_immediate ? sema::Sema::at(*data->taskloop_immediate, begin) : ast::Child{};
    const auto final_child = data->task_final ? sema::Sema::at(*data->task_final, begin) : ast::Child{};
    const auto offset = body.begin - begin;
    const ast::Child taskloop_loop{control->loop.id, offset + control->loop.at};
    const ast::Child taskloop_statement{control->body.id, offset + control->body.at};
    const auto taskloop_control = s_->node(ast::OpenMpTaskloopControl{taskloop_loop, immediate_child, final_child,
                                                                      threads, data->task_count}, begin, body.end);
    const auto taskloop_body = s_->node(ast::OpenMpTaskloopBody{sema::Sema::at(taskloop_control, begin), taskloop_statement, copy_out,
                                                                data->taskloop_grainsize,
                                                                lastprivate_index}, begin, body.end);
    callback_body = sema::Sema::at(taskloop_body, begin);
  }
  if (mutex) symbol = "__ycxx_omp_task_submit_mutex_v1";
  const auto submit = openmp_runtime_entity(symbol, void_type, mutex ? std::span<const QualType>(mutex_args)
                                                                   : std::span(args).first(argument_count));
  if (reduction) {
    const auto integer_pointer = s_->types().pointer(s_->builtin(sema::Builtin::int_));
    const QualType bind_args[] = {integer_pointer, integer_pointer};
    const auto find = openmp_runtime_entity("__ycxx_omp_task_reduction_find_int_v1", integer_pointer,
                                             {&integer_pointer, 1});
    const auto bind = openmp_runtime_entity("__ycxx_omp_task_reduction_bind_int_v1", void_type, bind_args);
    const auto body_with_reduction = s_->node(ast::OpenMpTaskReductionBody{callback_body, *reduction, find, bind},
                                               begin, pos());
    callback_body = sema::Sema::at(body_with_reduction, begin);
  }
  const auto task = s_->node(ast::OpenMpTask{callback_body, builder.seq(std::span<const u32>(shared)),
                                  builder.seq(std::span<const u32>(data->private_locals)),
                                  builder.seq(std::span<const u32>(firstprivate)),
                                  builder.seq(std::span<const ast::OpenMpDependence>(data->dependences)), worker, submit},
                  begin, pos());
  return taskloop && !data->taskloop_nogroup ? openmp_taskgroup_body(begin, task, data->taskloop_reduction) : task;
}

Ex Parser::openmp_taskwait_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  const auto empty = [&] { return s_->node(ast::ExprStmt{}, begin, pos()); };
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return empty();
  }
  std::vector<ast::OpenMpDependence> dependences;
  while (!clauses.empty()) {
    if (clauses.front().spelling == ",") clauses = clauses.subspan(1);
    if (clauses.empty() || clauses.front().spelling != "depend") {
      s_->diag(begin, Diag::openmp_taskwait_operands);
      return empty();
    }
    clauses = clauses.subspan(1);
    if (!openmp_task_dependence(begin, clauses, dependences)) return empty();
  }
  const auto list = s_->builder().seq(std::span<const ast::OpenMpDependence>(dependences));
  if (dependences.empty()) {
    const auto runtime = openmp_runtime_entity("__ycxx_omp_taskwait_v1", sema::Builtin::void_);
    return s_->node(ast::OpenMpTaskwait{runtime, list}, begin, pos());
  }
  const auto void_type = s_->builtin(sema::Builtin::void_);
  const auto locations = s_->types().pointer(s_->types().pointer(void_type));
  const auto size = s_->builtin(s_->world().target.size_type);
  const QualType args[] = {locations, size, locations, size};
  const auto runtime = openmp_runtime_entity("__ycxx_omp_taskwait_depend_v1", void_type, args);
  return s_->node(ast::OpenMpTaskwait{runtime, list}, begin, pos());
}

Ex Parser::openmp_taskyield_statement(u32 begin, std::span<const pp::OpenMpToken> operands) {
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!operands.empty()) {
    if (s_->compatibility() != ast::Compatibility::clang || operands.front().kind != Tk::l_paren) {
      s_->diag(begin, Diag::openmp_taskyield_operands);
      return s_->node(ast::ExprStmt{}, begin, pos());
    }
    openmp_ignored_suffix(begin, Diag::openmp_taskyield_extra_tokens, operands.size());
  }
  const auto runtime = openmp_runtime_entity("__ycxx_omp_taskyield_v1", sema::Builtin::void_);
  return s_->node(ast::OpenMpTaskyield{runtime}, begin, pos());
}

Ex Parser::openmp_taskgroup_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  if (is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, Diag::openmp_taskgroup_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return substatement();
  }
  std::optional<ast::OpenMpReductionItem> reduction;
  if (!clauses.empty()) {
    if (clauses.front().spelling == ",") clauses = clauses.subspan(1);
    if (clauses.empty() || clauses.front().spelling != "task_reduction") {
      s_->diag(begin, Diag::openmp_taskgroup_operands);
      return substatement();
    }
    clauses = clauses.subspan(1);
    reduction = openmp_task_reduction_item(begin, clauses);
    if (!reduction) return substatement();
    if (!clauses.empty()) {
      s_->diag(begin, Diag::openmp_taskgroup_operands);
      return substatement();
    }
  }
  const auto body = substatement();
  if (!body.ok()) return body;
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  if (!openmp_has_structured_body(root)) {
    s_->diag(begin, Diag::openmp_taskgroup_body);
    return body;
  }
  openmp_captures(root, body.begin, std::nullopt);
  return openmp_taskgroup_body(begin, body, reduction);
}

Ex Parser::openmp_taskgroup_body(u32 begin, Ex body, std::optional<ast::OpenMpReductionItem> reduction) {
  const auto void_type = s_->builtin(sema::Builtin::void_);
  const auto handle = s_->types().pointer(void_type);
  const auto integer_pointer = s_->types().pointer(s_->builtin(sema::Builtin::int_));
  const auto enter = reduction ? openmp_runtime_entity("__ycxx_omp_taskgroup_begin_add_int_v1", handle,
                                                        {&integer_pointer, 1})
                               : openmp_runtime_entity("__ycxx_omp_taskgroup_begin_v1", handle, {});
  const auto leave = openmp_runtime_entity("__ycxx_omp_taskgroup_end_v1", void_type, {&handle, 1});
  return s_->node(ast::OpenMpTaskgroup{sema::Sema::at(body, begin), enter, leave,
                                     reduction.value_or(ast::OpenMpReductionItem{})}, begin, pos());
}

Ex Parser::openmp_single_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  if (is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, Diag::openmp_single_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return substatement();
  }
  bool nowait = false;
  std::vector<u32> copied;
  const auto take = [&](std::string_view word) {
    if (clauses.empty() || clauses.front().spelling != word) return false;
    clauses = clauses.subspan(1);
    return true;
  };
  const auto parse_clauses = [&] {
    while (!clauses.empty()) {
      if (!nowait && take("nowait")) {
        nowait = true;
      } else {
        if (!take("copyprivate") || !take("(")) return false;
        do {
          if (clauses.empty() || clauses.front().kind != Tk::identifier) return false;
          const auto name = s_->ins().names.intern(clauses.front().spelling);
          clauses = clauses.subspan(1);
          const auto expression = s_->name_expr(name, begin, begin + 1);
          const auto ref = s_->as<ast::LocalRef>(expression);
          if (!ref) return false;
          const auto local = s_->local(ref->local);
          const auto type = s_->types().canonical(local.type);
          if (local.entity != EntityId::none || openmp_task_shared(ref->local) ||
              ast::cv_of(type) != ast::Cv::none || !openmp_task_value_type(type) ||
              std::ranges::contains(copied, ref->local)) {
            s_->diag(begin, Diag::openmp_copyprivate_item);
            return false;
          }
          copied.push_back(ref->local);
        } while (take(","));
        if (!take(")")) return false;
      }
      if (take(",") && clauses.empty()) return false;
    }
    return true;
  };
  const auto before = s_->diag_count();
  if (!parse_clauses()) {
    if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_single_clause);
    return substatement();
  }
  if (nowait && !copied.empty()) {
    s_->diag(begin, Diag::openmp_copyprivate_nowait);
    return substatement();
  }
  const auto body = substatement();
  if (!body.ok()) return body;
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  if (!openmp_has_structured_body(root)) {
    s_->diag(begin, Diag::openmp_single_body);
    return body;
  }
  openmp_captures(root, body.begin, std::nullopt, std::nullopt, {}, OpenMpRegion::single);
  const auto rank = openmp_runtime_entity("omp_get_thread_num", sema::Builtin::int_);
  const auto barrier = nowait ? EntityId::none : openmp_runtime_entity("__ycxx_omp_barrier_v1", sema::Builtin::void_);
  const auto opaque = s_->types().pointer(s_->builtin(sema::Builtin::void_));
  const auto publish = copied.empty() ? EntityId::none
                                     : openmp_runtime_entity("__ycxx_omp_copyprivate_publish_v1", opaque, {&opaque, 1});
  const auto locals = builder.seq(std::span<const u32>(copied));
  return s_->node(ast::OpenMpSingle{{builder.adopt(root), body.begin - begin}, rank, barrier, locals, publish},
                  begin, pos());
}

Ex Parser::openmp_sections_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return is(Tk::l_brace) ? substatement() : s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto data = openmp_data_clauses(begin, clauses, OpenMpDataConstruct::sections);
  if (!data) return openmp_sections_body(begin, {});
  if (s_->compatibility() != ast::Compatibility::spec) {
    const auto* parallel = openmp_parallel_context_;
    const auto private_in_context = [&](u32 local) {
      return !parallel || local >= parallel->first_local || std::ranges::binary_search(parallel->private_locals, local);
    };
    if (std::ranges::any_of(data->firstprivate_locals, private_in_context))
      s_->diag(begin, Diag::openmp_sections_firstprivate_shared);
  }
  return openmp_sections_body(begin, *data);
}

Ex Parser::openmp_sections_body(u32 begin, const OpenMpDataClauses& data) {
  if (!is(Tk::l_brace)) {
    s_->diag(begin, Diag::openmp_sections_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  bump();
  const auto mode = s_->compatibility();
  std::vector<u32> privatized;
  privatized.reserve(data.private_locals.size() + data.firstprivate_locals.size());
  std::ranges::merge(data.private_locals, data.firstprivate_locals, std::back_inserter(privatized));
  const OpenMpWorkshareContext context{openmp_workshare_context_, privatized, std::nullopt, false};
  struct RestoreContext {
    const OpenMpWorkshareContext*& current;
    const OpenMpWorkshareContext* saved;
    ~RestoreContext() { current = saved; }
  } restore{openmp_workshare_context_, std::exchange(openmp_workshare_context_, &context)};
  const auto first_local = data.firstprivate_locals.empty()
      ? std::nullopt : std::optional(static_cast<u32>(s_->locals().size()));
  s_->push_scope();
  const auto is_section = [&] {
    if (!is(Tk::omp_directive)) return false;
    return r_->openmp_directives[tok().payload].name() == "section";
  };
  std::vector<ast::Child> sequences;
  std::set<u32> copied_locals;
  if (is(Tk::r_brace) && mode == ast::Compatibility::gcc) s_->diag(pos(), Diag::openmp_sections_empty);
  while (!is(Tk::r_brace) && !at_end()) {
    const auto marker = pos();
    const bool marked = is_section();
    if (marked) {
      if (r_->openmp_directives[tok().payload].tokens.size() != 1) s_->diag(marker, Diag::openmp_section_clause);
      bump();
    }
    const auto first = pos();
    // Clang keeps a leading unmarked type declaration in the enclosing compound's scope.
    const bool enclosing_type_scope = mode == ast::Compatibility::clang && !marked &&
                                      (is(Tk::kw_using) || is(Tk::kw_typedef));
    if (!enclosing_type_scope) s_->push_scope();
    std::vector<ast::Child> statements;
    bool parsed_statement = false;
    while (!is(Tk::r_brace) && !at_end() && !is_section()) {
      const auto before = pos();
      if (parsed_statement && mode == ast::Compatibility::clang)
        s_->diag(before, Diag::openmp_section_one_statement);
      const auto statement_node = statement();
      if (statement_node.ok()) statements.push_back(sema::Sema::at(statement_node, first));
      if (pos() == before) bump();
      parsed_statement = true;
    }
    if (!enclosing_type_scope) s_->pop_scope();
    if (!parsed_statement && mode != ast::Compatibility::spec) s_->diag(marker, Diag::openmp_section_empty);
    auto& builder = s_->builder();
    const auto sequence = s_->node(ast::Compound{builder.list(statements)}, first, pos());
    const auto root = builder.commit(sequence.id);
    const auto used = openmp_captures(root, first, first_local, std::nullopt, {}, OpenMpRegion::sections);
    std::ranges::set_intersection(used, data.firstprivate_locals, std::inserter(copied_locals, copied_locals.end()));
    sequences.push_back({builder.adopt(root), first - begin});
  }
  expect(Tk::r_brace);
  s_->pop_scope();
  const auto rank = openmp_runtime_entity("omp_get_thread_num", sema::Builtin::int_);
  const auto threads = openmp_runtime_entity("omp_get_num_threads", sema::Builtin::int_);
  const auto barrier = data.nowait ? EntityId::none : openmp_runtime_entity("__ycxx_omp_barrier_v1", sema::Builtin::void_);
  auto& builder = s_->builder();
  const auto private_locals = builder.seq(std::span<const u32>(data.private_locals));
  const std::vector<u32> copied(copied_locals.begin(), copied_locals.end());
  const auto firstprivate_locals = builder.seq(std::span<const u32>(copied));
  return s_->node(ast::OpenMpSections{builder.list(sequences), private_locals, firstprivate_locals, rank, threads, barrier},
                  begin, pos());
}

Ex Parser::openmp_masked_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  if (is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, Diag::openmp_masked_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto filter = masked_filter(clauses);
  if (!filter || !s_->openmp_function()) {
    s_->diag(begin, !filter ? Diag::openmp_masked_clause : Diag::openmp_context);
    return substatement();
  }
  return openmp_masked_body(begin, *filter, substatement());
}

Ex Parser::openmp_masked_body(u32 begin, int filter, Ex body) {
  if (!body.ok()) return body;
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  if (!openmp_has_structured_body(root)) {
    s_->diag(begin, Diag::openmp_masked_body);
    return body;
  }
  openmp_captures(root, body.begin, std::nullopt, std::nullopt, {}, OpenMpRegion::masked);
  const auto rank = openmp_runtime_entity("omp_get_thread_num", sema::Builtin::int_);
  return s_->node(ast::OpenMpMasked{{builder.adopt(root), body.begin - begin}, rank, filter}, begin, pos());
}

Ex Parser::openmp_masked_combination(u32 begin, std::span<const pp::OpenMpToken> clauses,
                                    bool parallel, bool taskloop, bool legacy, bool simd) {
  if (legacy && s_->compatibility() == ast::Compatibility::spec) {
    s_->diag(begin, Diag::openmp_master_removed);
    return substatement();
  }
  if (legacy && s_->compatibility() == ast::Compatibility::gcc) s_->diag(begin, Diag::openmp_master_deprecated);
  if (!parallel && !taskloop) {
    if (!clauses.empty()) {
      s_->diag(begin, Diag::openmp_master_clause);
      return substatement();
    }
    return openmp_masked_statement(begin, {});
  }
  if (is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, taskloop ? Diag::openmp_taskloop_loop : Diag::openmp_masked_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  std::optional<int> filter;
  std::vector<pp::OpenMpToken> parallel_clauses, taskloop_clauses;
  while (!clauses.empty()) {
    if (clauses.front().kind == Tk::comma) clauses = clauses.subspan(1);
    if (clauses.empty()) break;
    std::size_t end = 1;
    if (clauses.size() > 1 && clauses[1].kind == Tk::l_paren) {
      unsigned depth = 1;
      for (end = 2; end < clauses.size() && depth != 0; ++end) {
        if (clauses[end].kind == Tk::l_paren) ++depth;
        else if (clauses[end].kind == Tk::r_paren) --depth;
      }
    }
    const auto current = clauses.first(end);
    const auto name = current.front().spelling;
    clauses = clauses.subspan(end);
    if (name == "filter") {
      const auto value = masked_filter(current);
      if (legacy || filter || !value) {
        s_->diag(begin, legacy ? Diag::openmp_master_clause : Diag::openmp_masked_clause);
        return substatement();
      }
      filter = value;
    } else if (parallel && (!taskloop || name == "num_threads" || name == "default" || name == "shared")) {
      parallel_clauses.insert(parallel_clauses.end(), current.begin(), current.end());
      if (taskloop && name == "shared") taskloop_clauses.insert(taskloop_clauses.end(), current.begin(), current.end());
    } else {
      if (parallel && name == "if" && (current.size() < 4 || current[2].spelling != "taskloop")) {
        s_->diag(begin, Diag::openmp_parallel_masked_taskloop_if);
        return substatement();
      }
      taskloop_clauses.insert(taskloop_clauses.end(), current.begin(), current.end());
    }
  }
  const auto selected_rank = taskloop && s_->compatibility() == ast::Compatibility::clang ? 0 : filter.value_or(0);
  const auto parse_masked = [&] {
    const auto body = taskloop ? openmp_task_statement(begin, taskloop_clauses, true, simd) : substatement();
    return openmp_masked_body(begin, selected_rank, body);
  };
  return parallel ? openmp_parallel_statement(begin, parallel_clauses, false, parse_masked) : parse_masked();
}

std::optional<u64> Parser::openmp_sync_hint(u32 begin, std::span<const pp::OpenMpToken>& clauses) {
  using sema::Sema;
  const auto close = std::ranges::find(clauses, Tk::r_paren, &pp::OpenMpToken::kind);
  const auto end = static_cast<std::size_t>(close - clauses.begin());
  if (end < 2 || close == clauses.end() || clauses.front().kind != Tk::l_paren) return std::nullopt;
  auto tokens = clauses.subspan(1, end - 1);
  clauses = clauses.subspan(end + 1);
  const auto operand = [&]() -> Ex {
    if (tokens.empty()) return {};
    const auto& token = tokens.front();
    tokens = tokens.subspan(1);
    if (token.kind == Tk::identifier)
      return s_->promote(s_->name_expr(s_->ins().names.intern(token.spelling), begin, begin + 1));
    if (token.kind != Tk::pp_number) return {};
    lex::Literal literal;
    literal.spelling = token.spelling;
    lex::Tables names;
    const auto kind = lex::classify_number(literal, names, [](u32, lex::LexDiag, u64, u64) {});
    if (kind != Tk::int_lit || literal.bad || literal.ud_suffix != lex::no_name) return {};
    return s_->integer_literal(literal, begin, begin + 1);
  };
  const auto sum = [&]() {
    auto expression = operand();
    while (expression.ok() && !tokens.empty() && tokens.front().kind == Tk::plus) {
      tokens = tokens.subspan(1);
      expression = s_->binary(Sema::BinOp::add, expression, operand(), begin);
    }
    return expression;
  };
  auto expression = sum();
  while (expression.ok() && !tokens.empty() && tokens.front().kind == Tk::pipe) {
    tokens = tokens.subspan(1);
    expression = s_->binary(Sema::BinOp::bit_or, expression, sum(), begin);
  }
  if (!expression.ok() || !tokens.empty() || !s_->types().is_integral(expression.type())) return std::nullopt;
  const auto value = sema::Evaluator(*s_, questions()).evaluate(expression).value;
  if (!value || !s_->ins().values.is<ast::VInt>(*value)) return std::nullopt;
  const auto bits = ast::int_bits(s_->ins(), *value);
  if (bits.hi != 0) return std::nullopt;
  // The two pairs of mutually exclusive standard hints use bits 0–1 and 2–3.
  if (s_->compatibility() == ast::Compatibility::spec &&
      (bits.lo > 15 || (bits.lo & 3) == 3 || (bits.lo & 12) == 12)) return std::nullopt;
  return bits.lo;
}

Ex Parser::openmp_atomic_statement(u32 begin, std::span<const pp::OpenMpToken> clauses,
                                   pp::OpenMpMemoryOrder atomic_default) {
  using ir::MemOrder;
  enum class Form { read, write, update };
  std::optional<Form> form;
  std::optional<MemOrder> order, failure_order;
  bool compare = false;
  bool hint_seen = false;
  bool valid = true;
  while (!clauses.empty()) {
    const auto spelling = clauses.front().spelling;
    clauses = clauses.subspan(1);
    if (spelling == ",") continue;
    if (spelling == "hint") {
      const auto before = s_->diag_count();
      if (hint_seen || !openmp_sync_hint(begin, clauses)) {
        if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_atomic_hint);
        return is(Tk::r_brace) || is(Tk::eof) ? s_->node(ast::ExprStmt{}, begin, pos()) : statement();
      }
      hint_seen = true;
      continue;
    }
    if (!form && spelling == "read") {
      form = Form::read;
      continue;
    }
    if (!form && spelling == "write") {
      form = Form::write;
      continue;
    }
    if (!form && spelling == "update") {
      form = Form::update;
      continue;
    }
    if (!compare && spelling == "compare") {
      compare = true;
      continue;
    }
    if (!failure_order && spelling == "fail") {
      if (clauses.size() >= 3 && clauses[0].kind == Tk::l_paren && clauses[2].kind == Tk::r_paren)
        failure_order = openmp_memory_order(clauses[1].spelling);
      if (!failure_order || !ir::atomic_load_order(*failure_order)) {
        valid = false;
        break;
      }
      clauses = clauses.subspan(3);
      continue;
    }
    if (order) {
      valid = false;
      break;
    }
    order = openmp_memory_order(spelling);
    if (!order) {
      valid = false;
      break;
    }
  }
  if (compare && form && (*form != Form::update || s_->compatibility() == ast::Compatibility::clang)) valid = false;
  if (!compare && failure_order) valid = false;
  if (!valid) s_->diag(begin, Diag::openmp_atomic_clause);
  else if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    valid = false;
  } else if (openmp_workshare_context_ && openmp_workshare_context_->concurrent &&
             s_->compatibility() == ast::Compatibility::gcc) {
    s_->diag(begin, Diag::openmp_concurrent_nesting);
    valid = false;
  }
  if (is(Tk::r_brace) || is(Tk::eof)) {
    if (valid) {
      if (compare) s_->diag(begin, Diag::openmp_atomic_compare_form);
      else s_->diag(begin, form.value_or(Form::update) == Form::update ? Diag::openmp_atomic_update
                                                                      : Diag::openmp_atomic_assignment);
    }
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto body = statement();
  if (!body.ok() || !valid) return body;
  const auto form_kind = form.value_or(Form::update);
  auto memory_order = order.value_or(openmp_memory_order(atomic_default).value_or(MemOrder::relaxed));
  if (!order && !compare && form_kind != Form::update) {
    if (memory_order == MemOrder::acq_rel)
      memory_order = form_kind == Form::read ? MemOrder::acquire : MemOrder::release;
    else if (s_->compatibility() == ast::Compatibility::spec &&
             (form_kind == Form::read ? !ir::atomic_load_order(memory_order) : !ir::atomic_store_order(memory_order)))
      memory_order = MemOrder::relaxed;
  }
  if (compare) return s_->openmp_atomic_compare(body, memory_order, failure_order, begin);
  if (form_kind == Form::update) return s_->openmp_atomic_update(body, memory_order, order.has_value(), begin);
  return s_->openmp_atomic(body, form_kind == Form::read, memory_order, begin);
}

Ex Parser::openmp_ordered_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  if (!clauses.empty() && (clauses.size() != 1 || clauses.front().spelling != "threads")) {
    s_->diag(begin, Diag::openmp_ordered_clause);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, Diag::openmp_ordered_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto body = substatement();
  if (!body.ok()) return body;
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return body;
  }
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  if (!openmp_has_structured_body(root)) {
    s_->diag(begin, Diag::openmp_ordered_body);
    return body;
  }
  openmp_captures(root, body.begin, std::nullopt, std::nullopt, {}, OpenMpRegion::ordered);
  const auto enter = openmp_runtime_entity("__ycxx_omp_ordered_enter_v1", sema::Builtin::void_);
  const auto leave = openmp_runtime_entity("__ycxx_omp_ordered_leave_v1", sema::Builtin::void_);
  return s_->node(ast::OpenMpOrdered{{builder.adopt(root), body.begin - begin}, enter, leave}, begin, pos());
}

Ex Parser::openmp_critical_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  const auto recover = [&] {
    return is(Tk::r_brace) || is(Tk::eof) ? s_->node(ast::ExprStmt{}, begin, pos()) : substatement();
  };
  std::string_view name;
  if (!clauses.empty() && clauses.front().kind == Tk::l_paren) {
    if (clauses.size() < 3 || clauses[1].kind != Tk::identifier || clauses[2].kind != Tk::r_paren) {
      s_->diag(begin, Diag::openmp_critical_clause);
      return recover();
    }
    name = clauses[1].spelling;
    clauses = clauses.subspan(3);
  }
  if (!clauses.empty() && clauses.front().spelling == "hint") {
    clauses = clauses.subspan(1);
    const auto before = s_->diag_count();
    const auto hint = openmp_sync_hint(begin, clauses);
    if (!hint) {
      if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_critical_hint);
      return recover();
    }
    if (name.empty() && (*hint != 0 || s_->compatibility() == ast::Compatibility::clang)) {
      s_->diag(begin, Diag::openmp_critical_hint_name);
      return recover();
    }
  }
  if (!clauses.empty()) {
    s_->diag(begin, Diag::openmp_critical_clause);
    return recover();
  }
  if (!s_->openmp_function() || is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, !s_->openmp_function() ? Diag::openmp_context : Diag::openmp_critical_body);
    return recover();
  }
  const auto body = substatement();
  if (!body.ok()) return body;
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  if (!openmp_has_structured_body(root)) {
    s_->diag(begin, Diag::openmp_critical_body);
    return body;
  }
  const auto id = s_->ins().names.intern(name);
  openmp_captures(root, body.begin, std::nullopt, std::nullopt, {}, OpenMpRegion::ordinary, id);
  const auto char_type = s_->types().add_cv(s_->builtin(sema::Builtin::char_), ast::Cv::const_);
  const QualType name_params[] = {s_->types().pointer(char_type)};
  const auto void_type = s_->builtin(sema::Builtin::void_);
  const QualType lock_params[] = {s_->types().pointer(void_type)};
  const auto enter = openmp_runtime_entity("__ycxx_omp_critical_enter_v1", lock_params[0], name_params);
  const auto leave = openmp_runtime_entity("__ycxx_omp_critical_leave_v1", void_type, lock_params);
  Ex argument;
  if (name.empty()) {
    argument = s_->convert(s_->nullptr_literal(begin, begin + 1), name_params[0], begin);
  } else {
    std::vector<u32> bytes;
    bytes.reserve(name.size());
    for (unsigned char byte : name) bytes.push_back(byte);
    argument = s_->rvalue(s_->string_lvalue(sema::Builtin::char_, std::move(bytes), begin, begin + 1));
  }
  return s_->node(ast::OpenMpCritical{{builder.adopt(root), body.begin - begin}, sema::Sema::at(argument, begin),
                                       id, enter, leave}, begin, pos());
}

std::optional<Parser::OpenMpUnrollClauses> Parser::openmp_unroll_clauses(
    u32 begin, std::span<const pp::OpenMpToken> clauses) {
  if (clauses.empty()) return OpenMpUnrollClauses{OpenMpUnrollMode::bare, 1};
  if (clauses.front().spelling == ",") clauses = clauses.subspan(1);
  if (!clauses.empty() && clauses.front().spelling == "full") {
    if (clauses.size() == 1) return OpenMpUnrollClauses{OpenMpUnrollMode::full, 1};
    const auto mode = s_->compatibility();
    if (mode != ast::Compatibility::gcc && clauses.size() == 4 &&
        clauses[1].spelling == "(" && clauses[3].spelling == ")" &&
        (clauses[2].spelling == "true" || clauses[2].spelling == "false")) {
      return OpenMpUnrollClauses{OpenMpUnrollMode::full, 1,
                                 mode == ast::Compatibility::clang || clauses[2].spelling == "true"};
    }
  }
  if (!clauses.empty() && clauses.front().spelling == "partial") {
    if (clauses.size() == 1) return OpenMpUnrollClauses{OpenMpUnrollMode::partial, 4};
    if (clauses.size() == 4 && clauses[1].spelling == "(" && clauses[3].spelling == ")") {
      if (const auto factor = positive_decimal(clauses[2].spelling)) {
        if (*factor <= max_openmp_unroll_copies) return OpenMpUnrollClauses{OpenMpUnrollMode::partial, *factor};
        s_->diag(begin, Diag::openmp_unroll_expansion);
        return std::nullopt;
      }
    }
  }
  s_->diag(begin, Diag::openmp_unroll_clause);
  return std::nullopt;
}

bool Parser::openmp_unroll_budget(const ast::Red& node, u32 copies) {
  // An outlined worker is compiled once even if the enclosing construct calls it from several copies.
  if (node.is<ast::OpenMpTask>() || node.is<ast::OpenMpFor>() || node.is<ast::OpenMpParallel>()) return true;
  const auto& tree = s_->ins().ast;
  u32 factor = 1;
  if (node.is<ast::OpenMpUnroll>()) {
    const auto transform = node.get<ast::OpenMpUnroll>();
    factor = transform.full ? transform.full_count : tree.get<ast::OpenMpLoop>(transform.loop.id).unroll_factor;
  } else if (node.is<ast::OpenMpFlatten>()) {
    factor = node.get<ast::OpenMpFlatten>().unroll_factor;
  } else if (node.is<ast::OpenMpWorkshare>()) {
    const auto control = node.get<ast::OpenMpWorkshare>().loop.id;
    if (tree.is<ast::OpenMpLoop>(control)) factor = tree.get<ast::OpenMpLoop>(control).unroll_factor;
  }
  if (factor == 0) return true;
  if (copies > max_openmp_unroll_copies / factor) {
    s_->diag(node.offset(), Diag::openmp_unroll_expansion);
    return false;
  }
  bool good = true;
  node.for_each_child([&](const ast::Red& child) {
    good = good && openmp_unroll_budget(child, copies * factor);
  });
  return good;
}

std::optional<ast::Child> Parser::openmp_rectangular_inner(NodeId root) {
  const auto& tree = s_->ins().ast;
  if (!tree.is<ast::For>(root)) return std::nullopt;
  auto nested = tree.get<ast::For>(root).body;
  if (tree.is<ast::Compound>(nested.id)) {
    const auto statements = tree.children(tree.get<ast::Compound>(nested.id).stmts);
    if (statements.size() != 1) return std::nullopt;
    nested = {statements.front().id, nested.at + statements.front().at};
  }
  return tree.is<ast::For>(nested.id) ? std::optional(nested) : std::nullopt;
}

std::optional<Parser::OpenMpRectangle> Parser::openmp_rectangular_controls(NodeId root, u32 begin, u32 end) {
  const auto& tree = s_->ins().ast;
  const auto nested = openmp_rectangular_inner(root);
  if (!nested || !tree.is<ast::DeclStmt>(tree.get<ast::For>(root).init.id) ||
      !tree.is<ast::DeclStmt>(tree.get<ast::For>(nested->id).init.id)) return std::nullopt;
  const auto inner_begin = begin + nested->at;
  const auto inner_end = inner_begin + tree.width(nested->id);
  auto outer = openmp_canonical_control(root, begin, end, OpenMpCanonicalForm::strided);
  auto inner = openmp_canonical_control(nested->id, inner_begin, inner_end, OpenMpCanonicalForm::strided);
  if (!outer || !inner || std::ranges::contains(outer->inputs, inner->induction) ||
      std::ranges::contains(inner->inputs, outer->induction)) return std::nullopt;
  return OpenMpRectangle{std::move(*outer), std::move(*inner), inner_begin};
}

std::optional<ast::OpenMpLoopSizes> Parser::openmp_transform_sizes(
    std::span<const pp::OpenMpToken> clauses, bool allow_one_dimension) {
  const bool single = clauses.size() == 4 && allow_one_dimension;
  if ((!single && clauses.size() != 6) || clauses[0].spelling != "sizes" ||
      clauses[1].kind != Tk::l_paren || clauses.back().kind != Tk::r_paren) return std::nullopt;
  const auto rows = positive_decimal(clauses[2].spelling);
  if (!rows) return std::nullopt;
  if (single) return ast::OpenMpLoopSizes{*rows, 0};
  if (clauses[3].kind != Tk::comma) return std::nullopt;
  const auto columns = positive_decimal(clauses[4].spelling);
  if (!columns) return std::nullopt;
  return ast::OpenMpLoopSizes{*rows, *columns};
}

Ex Parser::openmp_stripe_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  const auto mode = s_->compatibility();
  // GCC 16 ignores stripe. Clang 23 uses contiguous tiles for the recognized forms.
  if (mode == ast::Compatibility::gcc) return substatement();
  const auto sizes = openmp_transform_sizes(clauses, true);
  if (!sizes) s_->diag(begin, Diag::openmp_stripe_sizes);
  if (!is(Tk::kw_for)) {
    s_->diag(begin, Diag::openmp_stripe_loops);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto statement = for_statement();
  if (!sizes || !statement.ok()) return statement;
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return statement;
  }
  const auto invalid = [&] { s_->diag(begin, Diag::openmp_stripe_loops); return statement; };
  auto& builder = s_->builder();
  const auto& tree = s_->ins().ast;
  const auto root = builder.commit(statement.id);
  if (!tree.is<ast::For>(root) || !tree.is<ast::DeclStmt>(tree.get<ast::For>(root).init.id)) return invalid();
  if (!sizes->columns) {
    if (mode == ast::Compatibility::clang) return statement;
    const auto axis = openmp_canonical_control(root, statement.begin, statement.end, OpenMpCanonicalForm::strided);
    if (!axis) return invalid();
    const auto body_begin = statement.begin + axis->body.at;
    openmp_captures(tree.get<ast::For>(root).body.id, body_begin, std::nullopt,
                    OpenMpLoopLocals{axis->induction, std::nullopt, axis->inputs}, {}, OpenMpRegion::unroll);
    return s_->node(ast::OpenMpStripe{{axis->loop.id, statement.begin + axis->loop.at - begin},
                                       {axis->body.id, body_begin - begin}, *sizes}, begin, pos());
  }
  const auto rectangle = openmp_rectangular_controls(root, statement.begin, statement.end);
  if (!rectangle) return invalid();
  const auto& [outer, inner, inner_begin] = *rectangle;
  std::vector<u32> inputs = outer.inputs;
  inputs.insert(inputs.end(), inner.inputs.begin(), inner.inputs.end());
  const auto body_begin = inner_begin + inner.body.at;
  openmp_captures(builder.adopted_node(inner.body.id), body_begin, std::nullopt,
                  OpenMpLoopLocals{outer.induction, std::nullopt, inputs, inner.induction}, {}, OpenMpRegion::unroll);
  const auto controls = s_->node(ast::OpenMpCollapsedLoop{
      {outer.loop.id, statement.begin + outer.loop.at - begin}, {inner.loop.id, inner_begin + inner.loop.at - begin}},
      begin, pos());
  const ast::Child body{inner.body.id, body_begin - begin};
  if (mode == ast::Compatibility::clang) {
    const auto levels = builder.seq(std::span<const ast::OpenMpLoopSizes>(&*sizes, 1));
    return s_->node(ast::OpenMpTile{sema::Sema::at(controls, begin), body, levels}, begin, pos());
  }
  return s_->node(ast::OpenMpStripe{sema::Sema::at(controls, begin), body, *sizes}, begin, pos());
}

Ex Parser::openmp_flatten_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, u16 unroll_factor) {
  if (s_->compatibility() == ast::Compatibility::gcc) return substatement();
  const bool depth_two = clauses.empty() ||
      (clauses.size() == 4 && clauses[0].spelling == "depth" && clauses[1].kind == Tk::l_paren &&
       clauses[2].spelling == "2" && clauses[3].kind == Tk::r_paren);
  if (!depth_two) s_->diag(begin, Diag::openmp_flatten_depth);
  if (!is(Tk::kw_for)) {
    s_->diag(begin, Diag::openmp_flatten_loops);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto statement = for_statement();
  if (!statement.ok() || !depth_two) return statement;
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return statement;
  }
  auto& builder = s_->builder();
  const auto root = builder.commit(statement.id);
  const auto rectangle = openmp_rectangular_controls(root, statement.begin, statement.end);
  if (!rectangle) {
    s_->diag(begin, Diag::openmp_flatten_loops);
    return statement;
  }
  const auto& [outer, inner, inner_begin] = *rectangle;
  std::vector<u32> inputs = outer.inputs;
  inputs.insert(inputs.end(), inner.inputs.begin(), inner.inputs.end());
  const auto body_begin = inner_begin + inner.body.at;
  const auto body = builder.adopted_node(inner.body.id);
  openmp_captures(body, body_begin, std::nullopt,
                  OpenMpLoopLocals{outer.induction, std::nullopt, inputs, inner.induction}, {}, OpenMpRegion::unroll);
  if (unroll_factor > 1 &&
      !openmp_unroll_budget(ast::Red(s_->ins().ast, body, body_begin), unroll_factor)) return statement;
  const auto controls = s_->node(ast::OpenMpCollapsedLoop{
      {outer.loop.id, statement.begin + outer.loop.at - begin}, {inner.loop.id, inner_begin + inner.loop.at - begin}},
      begin, pos());
  return s_->node(ast::OpenMpFlatten{sema::Sema::at(controls, begin), {inner.body.id, body_begin - begin}, unroll_factor},
                  begin, pos());
}

Ex Parser::openmp_scope_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  std::vector<ast::OpenMpScopeReduction> reductions;
  std::set<NameId> listed;
  bool nowait = false;
  const auto take = [&](std::string_view spelling) {
    if (clauses.empty() || clauses.front().spelling != spelling) return false;
    clauses = clauses.subspan(1);
    return true;
  };
  const auto before = s_->diag_count();
  const auto valid = [&] {
    while (!clauses.empty()) {
      if (!nowait && take("nowait")) {
        nowait = true;
      } else {
        if (!take("reduction") || !take("(") || !take("+") || !take(":")) return false;
        do {
          if (clauses.empty() || clauses.front().kind != Tk::identifier) return false;
          const auto name = s_->ins().names.intern(clauses.front().spelling);
          clauses = clauses.subspan(1);
          if (!listed.insert(name).second) return false;
          const auto expression = s_->name_expr(name, begin, begin + 1);
          if (!expression.ok() || !expression.glvalue()) return false;
          const auto item = openmp_reduction_storage(expression);
          auto type = s_->types().canonical(expression.type());
          if (s_->types().is_reference(type)) type = s_->types().canonical(s_->types().referee(type));
          const bool floating = type == s_->builtin(sema::Builtin::float_);
          if (!item || (!floating && type != s_->builtin(sema::Builtin::int_))) return false;
          const QualType params[] = {s_->types().pointer(type), type};
          const auto symbol = floating ? "__ycxx_omp_scope_add_float_v1" : "__ycxx_omp_scope_add_int_v1";
          const auto combine = openmp_runtime_entity(symbol, s_->builtin(sema::Builtin::void_), params);
          reductions.push_back({*item, type, combine});
        } while (take(","));
        if (!take(")")) return false;
      }
      if (take(",") && clauses.empty()) return false;
    }
    return true;
  }();
  if (!valid && !s_->has_error_since(before)) s_->diag(begin, Diag::openmp_scope_clause);
  if (!is(Tk::l_brace)) {
    s_->diag(begin, Diag::openmp_scope_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto body = compound_statement();
  if (!body.ok() || !valid) return body;
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return body;
  }
  auto& builder = s_->builder();
  const auto root = builder.commit(body.id);
  openmp_captures(root, body.begin, std::nullopt, std::nullopt, {}, OpenMpRegion::scope);
  const auto complete = nowait ? EntityId::none : openmp_runtime_entity("__ycxx_omp_barrier_v1", sema::Builtin::void_);
  const auto items = builder.seq(std::span<const ast::OpenMpScopeReduction>(reductions));
  return s_->node(ast::OpenMpScope{sema::Sema::at(body, begin), items, complete}, begin, pos());
}

Ex Parser::openmp_fuse_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  const auto mode = s_->compatibility();
  if (mode == ast::Compatibility::gcc) return substatement();
  std::optional<u32> first, count;
  bool depth = false, apply = false;
  const auto valid = [&] {
    while (!clauses.empty()) {
      if (mode == ast::Compatibility::clang && clauses[0].spelling == "apply") {
        s_->diag(begin, Diag::openmp_fuse_apply_ignored);
        break;
      }
      if (!first && clauses.size() >= 6 && clauses[0].spelling == "looprange" &&
          clauses[1].kind == Tk::l_paren && clauses[3].kind == Tk::comma && clauses[5].kind == Tk::r_paren) {
        first = positive_decimal(clauses[2].spelling);
        count = positive_decimal(clauses[4].spelling);
        if (!first || !count) return false;
        clauses = clauses.subspan(6);
      } else if (!depth && clauses.size() >= 4 && clauses[0].spelling == "depth" &&
                 clauses[1].kind == Tk::l_paren && clauses[2].spelling == "1" && clauses[3].kind == Tk::r_paren) {
        depth = true;
        clauses = clauses.subspan(4);
      } else if (!apply && clauses.size() >= 6 && clauses[0].spelling == "apply" &&
                 clauses[1].kind == Tk::l_paren && clauses[2].spelling == "fused" && clauses[3].kind == Tk::colon &&
                 clauses[4].spelling == "unroll" && clauses[5].kind == Tk::r_paren) {
        apply = true;
        clauses = clauses.subspan(6);
      } else return false;
      if (!clauses.empty() && clauses[0].kind == Tk::comma) {
        clauses = clauses.subspan(1);
        if (clauses.empty()) return false;
      }
    }
    return true;
  }();
  if (!valid) s_->diag(begin, Diag::openmp_fuse_clause);
  if (!is(Tk::l_brace)) {
    s_->diag(begin, Diag::openmp_fuse_loops);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto statement = compound_statement();
  if (!statement.ok() || !valid) return statement;
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return statement;
  }
  auto& builder = s_->builder();
  const auto& tree = s_->ins().ast;
  const auto root = builder.commit(statement.id);
  const auto loops = tree.children(tree.get<ast::Compound>(root).stmts);
  const auto offset = first.value_or(1) - 1;
  const auto length = count.value_or(static_cast<u32>(loops.size()));
  if (offset >= loops.size() || length > loops.size() - offset) {
    s_->diag(begin, Diag::openmp_fuse_range);
    return statement;
  }
  if (std::ranges::any_of(loops, [&](ast::Child loop) { return !tree.is<ast::For>(loop.id); })) {
    s_->diag(begin, Diag::openmp_fuse_loops);
    return statement;
  }
  std::vector<ast::Child> before, fused, after;
  const auto preserve = [&](ast::Child loop) {
    return ast::Child{builder.adopt(loop.id), statement.begin + loop.at - begin};
  };
  for (const auto loop : loops.first(offset)) before.push_back(preserve(loop));
  for (const auto loop : loops.subspan(offset + length)) after.push_back(preserve(loop));
  std::set<u32> indices;
  std::vector<u32> inputs;
  for (const auto loop : loops.subspan(offset, length)) {
    const auto loop_begin = statement.begin + loop.at;
    const auto loop_end = loop_begin + tree.width(loop.id);
    const auto original = tree.get<ast::For>(loop.id);
    const auto control = openmp_canonical_control(loop.id, loop_begin, loop_end, OpenMpCanonicalForm::strided);
    if (!control) {
      s_->diag(loop_begin, Diag::openmp_fuse_loops);
      return statement;
    }
    indices.insert(control->induction);
    inputs.insert(inputs.end(), control->inputs.begin(), control->inputs.end());
    openmp_captures(original.body.id, loop_begin + control->body.at, std::nullopt,
                    OpenMpLoopLocals{control->induction, std::nullopt, control->inputs}, {}, OpenMpRegion::unroll);
    const bool predeclared = tree.is<ast::ExprStmt>(original.init.id);
    const auto fused_loop = s_->node(ast::OpenMpFuseLoop{control->loop, control->body, predeclared}, loop_begin, loop_end);
    fused.push_back(sema::Sema::at(fused_loop, begin));
  }
  if (std::ranges::any_of(inputs, [&](u32 local) { return indices.contains(local); })) {
    s_->diag(begin, Diag::openmp_fuse_variant_bound);
    return statement;
  }
  return s_->node(ast::OpenMpFuse{builder.list(before), builder.list(fused), builder.list(after),
                                   mode == ast::Compatibility::clang}, begin, pos());
}

Ex Parser::openmp_tile_statement(u32 begin, std::span<const pp::OpenMpToken> clauses,
                                  OpenMpRegion region, u32 chunk) {
  const auto before = s_->diag_count();
  std::vector<ast::OpenMpLoopSizes> sizes;
  u32 transform = begin;
  for (;;) {
    if (const auto extents = openmp_transform_sizes(clauses, false)) sizes.push_back(*extents);
    else s_->diag(transform, Diag::openmp_tile_sizes);
    if (!is(Tk::omp_directive)) break;
    const auto& associated = r_->openmp_directives[tok().payload].tokens;
    if (associated.empty() || associated.front().spelling != "tile") break;
    transform = pos();
    clauses = std::span(associated).subspan(1);
    bump();
  }
  if (!is(Tk::kw_for)) {
    s_->diag(begin, Diag::openmp_tile_loops);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto statement = for_statement();
  if (!statement.ok() || s_->has_error_since(before)) return statement;
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return statement;
  }
  const auto invalid = [&] { s_->diag(begin, Diag::openmp_tile_loops); return statement; };
  const auto root = s_->builder().commit(statement.id);
  const auto rectangle = openmp_rectangular_controls(root, statement.begin, statement.end);
  if (!rectangle) return invalid();
  const auto& [outer, inner, inner_begin] = *rectangle;
  std::vector<u32> inputs = outer.inputs;
  inputs.insert(inputs.end(), inner.inputs.begin(), inner.inputs.end());
  if (region == OpenMpRegion::combined_loop && std::ranges::any_of(inputs, [&](u32 local) {
        return std::ranges::binary_search(openmp_parallel_context_->private_locals, local);
      })) {
    s_->diag(begin, Diag::openmp_private_bound);
    return statement;
  }
  const auto body_begin = inner_begin + inner.body.at;
  openmp_captures(s_->builder().adopted_node(inner.body.id), body_begin, std::nullopt,
                  OpenMpLoopLocals{outer.induction, std::nullopt, inputs, inner.induction}, {}, region);
  auto outer_control = s_->builder().get<ast::OpenMpLoop>(outer.loop.id);
  outer_control.chunk = chunk;
  const auto scheduled_outer = s_->node(outer_control, statement.begin + outer.loop.at, statement.end);
  const auto loops = s_->node(ast::OpenMpCollapsedLoop{
      sema::Sema::at(scheduled_outer, begin), {inner.loop.id, inner_begin + inner.loop.at - begin}}, begin, pos());
  const auto levels = s_->builder().seq(std::span<const ast::OpenMpLoopSizes>(sizes));
  return s_->node(ast::OpenMpTile{sema::Sema::at(loops, begin), {inner.body.id, body_begin - begin}, levels},
                  begin, pos());
}

Ex Parser::openmp_collapsed_loop(u32 begin, const OpenMpDataClauses& data,
                                std::span<const std::string_view> lastprivate_names, bool concurrent) {
  const auto shared_original = [&](u32 local) {
    const auto* context = openmp_parallel_context_;
    return context && local < context->first_local &&
           !std::ranges::binary_search(context->private_locals, local);
  };
  std::vector<u32> lastprivate;
  for (const auto spelling : lastprivate_names) {
    const auto name = s_->ins().names.intern(spelling);
    const auto expression = s_->name_expr(name, begin, begin + 1);
    const auto local = s_->as<ast::LocalRef>(expression);
    if (!local || std::ranges::binary_search(data.private_locals, local->local)) {
      if (expression.ok()) s_->diag(begin, Diag::openmp_lastprivate_index);
      return for_statement();
    }
    if (std::ranges::contains(lastprivate, local->local)) {
      if (s_->compatibility() == ast::Compatibility::clang) continue;
      s_->diag(begin, Diag::openmp_lastprivate_duplicate);
      return for_statement();
    }
    if (!shared_original(local->local)) {
      s_->diag(begin, Diag::openmp_lastprivate_shared);
      return for_statement();
    }
    lastprivate.push_back(local->local);
  }
  const auto statement = for_statement(std::span<const u32>(data.private_locals), concurrent);
  if (!statement.ok()) return statement;
  auto& builder = s_->builder();
  const auto& tree = s_->ins().ast;
  const auto root = builder.commit(statement.id);
  const auto invalid = [&] { s_->diag(begin, Diag::openmp_collapse_nest); return statement; };
  const auto outer = openmp_canonical_control(root, statement.begin, statement.end);
  if (!outer) return invalid();
  const auto nested = openmp_rectangular_inner(root);
  if (!nested) return invalid();
  const auto inner_begin = statement.begin + nested->at;
  const auto inner_end = inner_begin + tree.width(nested->id);
  const auto inner = openmp_canonical_control(nested->id, inner_begin, inner_end);
  if (!inner || outer->induction == inner->induction ||
      std::ranges::contains(outer->inputs, inner->induction) ||
      std::ranges::contains(inner->inputs, outer->induction)) return invalid();
  if (std::ranges::any_of(lastprivate, [&](u32 local) {
        return local != outer->induction && local != inner->induction;
      })) {
    s_->diag(begin, Diag::openmp_lastprivate_index);
    return statement;
  }
  if (s_->compatibility() == ast::Compatibility::gcc && lastprivate.size() == 1) {
    const auto other = lastprivate.front() == outer->induction ? inner->induction : outer->induction;
    if (shared_original(other) && !std::ranges::binary_search(data.private_locals, other)) lastprivate.push_back(other);
  }
  if (openmp_simd_region_) {
    const auto include_simd_index = [&](NodeId id, u32 index) {
      if (tree.is<ast::ExprStmt>(tree.get<ast::For>(id).init.id) &&
          !std::ranges::binary_search(data.private_locals, index) &&
          !std::ranges::contains(lastprivate, index)) lastprivate.push_back(index);
    };
    include_simd_index(root, outer->induction);
    include_simd_index(nested->id, inner->induction);
  }
  std::vector<u32> controls = outer->inputs;
  controls.insert(controls.end(), inner->inputs.begin(), inner->inputs.end());
  if (std::ranges::any_of(controls, [&](u32 local) {
        return std::ranges::binary_search(data.private_locals, local);
      })) {
    s_->diag(begin, Diag::openmp_private_bound);
    return statement;
  }
  auto private_locals = data.private_locals;
  std::erase(private_locals, outer->induction);
  std::erase(private_locals, inner->induction);
  const auto body = tree.get<ast::For>(nested->id).body;
  const auto body_begin = inner_begin + body.at;
  openmp_captures(body.id, body_begin, std::nullopt,
                  OpenMpLoopLocals{outer->induction, std::nullopt, controls, inner->induction},
                  private_locals, concurrent ? OpenMpRegion::concurrent_loop : OpenMpRegion::ordinary);
  const auto mode = s_->compatibility() == ast::Compatibility::spec ? ast::OpenMpLastprivateIndex::including_empty
                                                                  : ast::OpenMpLastprivateIndex::nonempty;
  const auto dimension = [&](const OpenMpCanonicalControl& control, u32 axis_begin, u32 axis_end) {
    auto loop = builder.get<ast::OpenMpLoop>(control.loop.id);
    if (std::ranges::contains(lastprivate, control.induction)) loop.lastprivate_index = mode;
    return sema::Sema::at(s_->node(loop, axis_begin, axis_end), begin);
  };
  const auto loops = s_->node(ast::OpenMpCollapsedLoop{dimension(*outer, statement.begin, statement.end),
                                                       dimension(*inner, inner_begin, inner_end)}, begin, pos());
  const auto rank = openmp_runtime_entity("omp_get_thread_num", sema::Builtin::int_);
  const auto threads = openmp_runtime_entity("omp_get_num_threads", sema::Builtin::int_);
  const auto barrier = openmp_runtime_entity("__ycxx_omp_barrier_v1", sema::Builtin::void_);
  return s_->node(ast::OpenMpWorkshare{sema::Sema::at(loops, begin), {inner->body.id, body_begin - begin},
                                       builder.seq(std::span<const u32>(private_locals)), rank, threads, barrier},
                  begin, pos());
}

Ex Parser::openmp_assume_statement(u32 begin, std::span<const pp::OpenMpToken> clauses) {
  const auto mode = s_->compatibility();
  const auto before = s_->diag_count();
  const bool valid = [&] {
    if (clauses.empty()) return false;
    constexpr std::string_view supported[] = {"no_openmp_constructs", "no_openmp_routines", "no_openmp", "no_parallelism"};
    std::set<std::string_view> seen;
    while (!clauses.empty()) {
      const auto name = clauses.front().spelling;
      if (!std::ranges::contains(supported, name) || !seen.insert(name).second) return false;
      clauses = clauses.subspan(1);
      if (!clauses.empty() && clauses.front().kind == Tk::l_paren) {
        if (mode == ast::Compatibility::clang) {
          openmp_ignored_suffix(begin, Diag::openmp_assume_extra_tokens, clauses.size());
          return true;
        }
        const auto close = std::ranges::find(clauses, Tk::r_paren, &pp::OpenMpToken::kind);
        if (close == clauses.end()) return false;
        const auto end = static_cast<std::size_t>(close - clauses.begin());
        const auto condition = openmp_scalar_condition(begin, clauses.subspan(1, end - 1));
        if (!condition.ok() || (mode == ast::Compatibility::spec && !s_->constant_probe_value(condition))) {
          if (!s_->has_error_since(before)) s_->diag(begin, Diag::openmp_assume_condition);
          return false;
        }
        clauses = clauses.subspan(end + 1);
      }
      if (!clauses.empty() && clauses.front().kind == Tk::comma) {
        clauses = clauses.subspan(1);
        if (clauses.empty()) return false;
      }
    }
    return true;
  }();
  if (!valid && !s_->has_error_since(before)) s_->diag(begin, Diag::openmp_assume_clause);
  if (is(Tk::r_brace) || is(Tk::eof)) {
    s_->diag(begin, Diag::openmp_assume_body);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const auto body = substatement();
  if (!body.ok() || mode == ast::Compatibility::clang) return body;
  const auto root = s_->builder().commit(body.id);
  if (!openmp_has_structured_body(root)) {
    s_->diag(begin, Diag::openmp_assume_body);
    return body;
  }
  const auto reject_returns = [&](this auto&& walk, const ast::Red& node) -> void {
    if (node.is<ast::Return>() || node.is<ast::CoReturn>()) {
      s_->diag(node.offset(), Diag::openmp_assume_exit);
      return;
    }
    if (!node.is<ast::Lambda>()) node.for_each_child(walk);
  };
  reject_returns(ast::Red(s_->ins().ast, root, body.begin));
  return body;
}

Ex Parser::openmp_statement(bool immediate_substatement) {
  const u32 begin = pos();
  const auto& pragma = r_->openmp_directives[tok().payload];
  const auto& directive = pragma.tokens;
  bump();
  if (pragma.name() == "requires") {
    s_->diag(begin, Diag::openmp_requires_scope);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (openmp_simd_region_) {
    constexpr std::string_view simdizable[] = {"atomic", "ordered", "scan", "simd"};
    if (!std::ranges::contains(simdizable, pragma.name())) s_->diag(begin, Diag::openmp_simd_nesting);
  }
  constexpr std::string_view standalones[] = {"barrier", "flush", "taskwait", "taskyield"};
  if (immediate_substatement && !directive.empty() && std::ranges::contains(standalones, directive.front().spelling)) {
    s_->diag(begin, Diag::openmp_standalone_substatement);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  // An intervening OpenMP construct changes the default of a closely nested loop.
  const auto default_binding = std::exchange(openmp_loop_default_binding_, OpenMpLoopBinding::none);
  struct RestoreLoopBinding {
    OpenMpLoopBinding& current;
    OpenMpLoopBinding previous;
    ~RestoreLoopBinding() { current = previous; }
  } restore_loop_binding{openmp_loop_default_binding_, default_binding};
  std::size_t next = 0;
  const auto word = [&](std::string_view value) {
    if (next == directive.size() || directive[next].spelling != value) return false;
    ++next;
    return true;
  };
  if (word("assume")) return openmp_assume_statement(begin, std::span(directive).subspan(next));
  if (word("tile")) return openmp_tile_statement(begin, std::span(directive).subspan(next));
  if (word("stripe")) return openmp_stripe_statement(begin, std::span(directive).subspan(next));
  if (word("fuse")) return openmp_fuse_statement(begin, std::span(directive).subspan(next));
  if (word("scope")) return openmp_scope_statement(begin, std::span(directive).subspan(next));
  if (word("flatten")) return openmp_flatten_statement(begin, std::span(directive).subspan(next));
  if (word("teams")) {
    const bool distribute = word("distribute");
    return openmp_teams_statement(begin, std::span(directive).subspan(next), distribute);
  }
  if (word("distribute")) return openmp_distribute_statement(begin, std::span(directive).subspan(next));
  if (word("barrier")) return openmp_barrier_statement(begin, next < directive.size());
  if (word("flush")) return openmp_flush_statement(begin, std::span(directive).subspan(next));
  if (word("simd")) return openmp_simd_statement(begin, std::span(directive).subspan(next));
  if (word("task")) return openmp_task_statement(begin, std::span(directive).subspan(next), false);
  if (word("taskloop")) {
    const bool simd = word("simd");
    return openmp_task_statement(begin, std::span(directive).subspan(next), true, simd);
  }
  if (word("taskwait")) return openmp_taskwait_statement(begin, std::span(directive).subspan(next));
  if (word("taskyield")) return openmp_taskyield_statement(begin, std::span(directive).subspan(next));
  if (word("taskgroup")) return openmp_taskgroup_statement(begin, std::span(directive).subspan(next));
  if (word("single")) return openmp_single_statement(begin, std::span(directive).subspan(next));
  if (word("sections")) return openmp_sections_statement(begin, std::span(directive).subspan(next));
  const auto masked = [&](bool parallel, bool legacy) {
    const bool taskloop = word("taskloop");
    const bool simd = taskloop && word("simd");
    const auto clauses = std::span(directive).subspan(next);
    if (!parallel && !taskloop && !legacy) return openmp_masked_statement(begin, clauses);
    return openmp_masked_combination(begin, clauses, parallel, taskloop, legacy, simd);
  };
  if (word("masked")) return masked(false, false);
  if (word("master")) return masked(false, true);
  if (word("atomic")) return openmp_atomic_statement(begin, std::span(directive).subspan(next), pragma.atomic_default);
  if (word("critical")) return openmp_critical_statement(begin, std::span(directive).subspan(next));
  if (word("ordered")) return openmp_ordered_statement(begin, std::span(directive).subspan(next));
  const bool combined = word("parallel");
  if (combined && !word("for")) {
    if (word("masked")) return masked(true, false);
    if (word("master")) return masked(true, true);
    const bool sections = word("sections");
    if (!sections) openmp_loop_default_binding_ = OpenMpLoopBinding::parallel;
    return openmp_parallel_statement(begin, std::span(directive).subspan(next), sections, [&] {
      return sections ? openmp_sections_body(pos(), {}) : substatement();
    });
  }
  const bool serial_unroll = !combined && word("unroll");
  const bool generic = !combined && !serial_unroll && word("loop");
  if (!combined && !serial_unroll && !generic && !word("for")) {
    s_->diag(begin, Diag::openmp_directive);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  const bool simd = !serial_unroll && !generic && word("simd");
  const OpenMpSimdScope simd_scope{openmp_simd_region_};
  openmp_simd_region_ |= simd;
  std::optional<std::string_view> reduction_name;
  const OpenMpIntegralReduction* reduction_operator = nullptr;
  std::vector<std::string_view> lastprivate_names;
  std::vector<pp::OpenMpToken> data_clauses;
  std::map<NameId, u32> aligned;
  std::optional<u32> simdlen, safelen;
  OpenMpSchedule loop_schedule{};
  bool schedule = false;
  bool nowait = false;
  auto binding = OpenMpLoopBinding::none;
  bool order_concurrent = false;
  bool ordered = false;
  u32 collapse = 0;
  bool clauses_ok = true;
  std::optional<Diag> clause_error = generic ? Diag::openmp_generic_loop_clause
                                    : combined ? Diag::openmp_clause : Diag::openmp_workshare_clause;
  OpenMpUnrollClauses unroll{OpenMpUnrollMode::bare, 1};
  bool has_unroll = serial_unroll;
  if (serial_unroll) {
    const auto parsed = openmp_unroll_clauses(begin, std::span(directive).subspan(next));
    if (!parsed) return is(Tk::kw_for) ? for_statement() : s_->node(ast::ExprStmt{}, begin, pos());
    unroll = *parsed;
    next = directive.size();
  }
  while (next < directive.size() && clauses_ok) {
    word(",");
    if (generic && binding == OpenMpLoopBinding::none && word("bind")) {
      clauses_ok = word("(");
      if (clauses_ok && word("parallel")) binding = OpenMpLoopBinding::parallel;
      else if (clauses_ok && word("teams")) binding = OpenMpLoopBinding::teams;
      else if (clauses_ok && word("thread")) binding = OpenMpLoopBinding::thread;
      clauses_ok = binding != OpenMpLoopBinding::none && word(")");
    } else if (!order_concurrent && word("order")) {
      clauses_ok = word("(");
      if (clauses_ok && (word("reproducible") || word("unconstrained")) && !word(":")) {
        clauses_ok = s_->compatibility() == ast::Compatibility::clang;
        if (clauses_ok) s_->diag(begin, Diag::openmp_order_modifier_colon);
      }
      order_concurrent = clauses_ok = clauses_ok && word("concurrent") && word(")");
    } else if ((generic || (simd && !combined)) && !collapse && word("collapse")) {
      clauses_ok = word("(");
      if (clauses_ok && word("1")) collapse = 1;
      else if (clauses_ok && word("2")) collapse = 2;
      clauses_ok = collapse && word(")");
    } else if (simd && word("aligned")) {
      const auto before = s_->diag_count();
      clauses_ok = word("(");
      if (clauses_ok) {
        const auto remaining = std::span(directive).subspan(next);
        const auto end = openmp_aligned_close(remaining);
        if (end == remaining.end()) clauses_ok = false;
        else {
          const auto count = static_cast<std::size_t>(end - remaining.begin());
          clauses_ok = openmp_aligned_items(begin, u32(next), remaining.first(count), aligned);
          next += count + 1;
        }
      }
      if (!clauses_ok) {
        if (s_->has_error_since(before)) clause_error.reset();
        else clause_error = Diag::openmp_simd_alignment;
      }
    } else if (simd && ((!simdlen && word("simdlen")) || (!safelen && word("safelen")))) {
      const bool preferred = directive[next - 1].spelling == "simdlen";
      clauses_ok = word("(") && next < directive.size();
      if (clauses_ok) {
        auto& length = preferred ? simdlen : safelen;
        length = positive_decimal(directive[next++].spelling);
        clauses_ok = length.has_value() && word(")");
      }
    } else if (combined && !simd && !ordered && word("ordered")) {
      ordered = true;
    } else if (!generic && !schedule && word("schedule")) {
      auto remaining = std::span(directive).subspan(next);
      const auto parsed = openmp_schedule(remaining, combined && !simd);
      next = directive.size() - remaining.size();
      clauses_ok = schedule = parsed.has_value();
      if (parsed) loop_schedule = *parsed;
    } else if (!generic && !combined && !nowait && word("nowait")) {
      nowait = true;
    } else if (!combined && word("lastprivate")) {
      clauses_ok = word("(");
      while (clauses_ok) {
        clauses_ok = next < directive.size() && directive[next].kind == Tk::identifier;
        if (!clauses_ok) break;
        lastprivate_names.push_back(directive[next++].spelling);
        if (!word(",")) break;
      }
      clauses_ok = clauses_ok && word(")");
    } else if (!reduction_name && word("reduction")) {
      clauses_ok = word("(");
      if (clauses_ok && !combined && word("original")) {
        const auto mode = s_->compatibility();
        clauses_ok = mode != ast::Compatibility::gcc && word("(") &&
                     (word("private") || word("shared") || (mode != ast::Compatibility::clang && word("default"))) &&
                     word(")") && word(",");
      }
      if (clauses_ok && next < directive.size()) {
        const auto& token = directive[next];
        auto identifier = token.kind == Tk::identifier ? std::string_view(token.spelling) : lex::spelling(token.kind);
        if (identifier == "-") {
          if (s_->compatibility() == ast::Compatibility::gcc) {
            // The legacy reduction adds the private results, whose bodies can subtract.
            identifier = "+";
            s_->diag(begin, Diag::openmp_legacy_subtract_deprecated);
          } else {
            clause_error = Diag::openmp_legacy_subtract_reduction;
          }
        }
        const auto operation = std::ranges::find(openmp_integral_reductions, identifier,
                                                  &OpenMpIntegralReduction::spelling);
        if (operation != std::end(openmp_integral_reductions) && (!combined || operation->spelling == "+")) {
          reduction_operator = operation;
          ++next;
        }
      }
      clauses_ok = reduction_operator && word(":") && next < directive.size() && directive[next].kind == Tk::identifier;
      if (clauses_ok) {
        reduction_name = directive[next++].spelling;
        clauses_ok = word(")");
      }
    } else if (next < directive.size() && (directive[next].spelling == "private" ||
               (combined && (directive[next].spelling == "num_threads" || directive[next].spelling == "shared" ||
                             directive[next].spelling == "default")))) {
      const auto clause_begin = next++;
      clauses_ok = word("(");
      while (clauses_ok && next < directive.size() && directive[next].spelling != ")") ++next;
      clauses_ok = clauses_ok && word(")");
      if (clauses_ok) {
        const auto clause = std::span(directive).subspan(clause_begin, next - clause_begin);
        data_clauses.insert(data_clauses.end(), clause.begin(), clause.end());
      }
    } else clauses_ok = false;
  }
  if (is(Tk::omp_directive)) {
    const auto& associated = r_->openmp_directives[tok().payload].tokens;
    if (!associated.empty() && associated.front().spelling == "flatten") {
      if (s_->compatibility() == ast::Compatibility::gcc) {
        bump();
      } else if (serial_unroll) {
        bump();
        if (unroll.mode == OpenMpUnrollMode::full) {
          s_->diag(begin, Diag::openmp_flatten_full_unroll);
          return openmp_flatten_statement(begin, std::span(associated).subspan(1));
        }
        const auto factor = unroll.mode == OpenMpUnrollMode::partial ? static_cast<u16>(unroll.factor) : u16{1};
        return openmp_flatten_statement(begin, std::span(associated).subspan(1), factor);
      }
    }
  }
  if (!serial_unroll && is(Tk::omp_directive)) {
    const auto& associated = r_->openmp_directives[tok().payload].tokens;
    if (!associated.empty() && associated.front().spelling == "tile") {
      const auto transform = pos();
      bump();
      const auto tile_clauses = std::span(associated).subspan(1);
      if (!clauses_ok || generic || simd || ordered || order_concurrent || loop_schedule.dynamic || reduction_name ||
          !lastprivate_names.empty() || (!combined && !data_clauses.empty())) {
        s_->diag(begin, Diag::openmp_tile_workshare);
        return openmp_tile_statement(transform, tile_clauses);
      }
      const auto parse_workshare = [&] {
        const auto region = combined ? OpenMpRegion::combined_loop : OpenMpRegion::ordinary;
        const auto before = s_->diag_count();
        const auto tile = openmp_tile_statement(transform, tile_clauses, region, loop_schedule.chunk);
        if (!tile.ok() || s_->has_error_since(before)) return tile;
        const auto rank = openmp_runtime_entity("omp_get_thread_num", sema::Builtin::int_);
        const auto threads = openmp_runtime_entity("omp_get_num_threads", sema::Builtin::int_);
        const auto completion = combined || nowait ? EntityId::none
            : openmp_runtime_entity("__ycxx_omp_barrier_v1", sema::Builtin::void_);
        const auto no_private = s_->builder().seq(std::span<const u32>{});
        return s_->node(ast::OpenMpWorkshare{sema::Sema::at(tile, begin), {}, no_private, rank, threads, completion},
                        begin, pos());
      };
      if (combined) return openmp_parallel_statement(begin, data_clauses, false, parse_workshare);
      return parse_workshare();
    }
    if (!associated.empty() && associated.front().spelling == "unroll") {
      const auto transform = pos();
      bump();
      const auto parsed = openmp_unroll_clauses(transform, std::span(associated).subspan(1));
      const bool has_lastprivate = !lastprivate_names.empty();
      if (!parsed || parsed->mode != OpenMpUnrollMode::partial || has_lastprivate) {
        if (parsed) s_->diag(transform, has_lastprivate ? Diag::openmp_unroll_lastprivate
                                                       : Diag::openmp_unroll_association);
        return is(Tk::kw_for) ? for_statement() : s_->node(ast::ExprStmt{}, begin, pos());
      }
      unroll = *parsed;
      has_unroll = true;
    }
  }
  if (!is(Tk::kw_for)) {
    s_->diag(has_unroll ? pos() : begin, Diag::openmp_loop);
    return s_->node(ast::ExprStmt{}, begin, pos());
  }
  if (!clauses_ok || (ordered && (has_unroll || order_concurrent))) {
    if (clause_error) s_->diag(begin, *clause_error);
    return for_statement();
  }
  if (!s_->openmp_function()) {
    s_->diag(begin, Diag::openmp_context);
    return for_statement();
  }
  if (simdlen && safelen && *simdlen > *safelen) {
    s_->diag(begin, Diag::openmp_simd_length);
    return for_statement();
  }
  if (order_concurrent && safelen && s_->compatibility() == ast::Compatibility::spec) {
    s_->diag(begin, Diag::openmp_simd_concurrent_safelen);
    return for_statement();
  }
  if (generic && binding == OpenMpLoopBinding::none) binding = default_binding;
  if (generic && binding == OpenMpLoopBinding::none) {
    s_->diag(begin, Diag::openmp_generic_loop_binding);
    return for_statement();
  }
  const bool team_binding = binding == OpenMpLoopBinding::teams;
  const bool thread_binding = binding == OpenMpLoopBinding::thread;
  if (team_binding && (!openmp_teams_region_ || openmp_parallel_context_ || openmp_task_context_)) {
    s_->diag(begin, Diag::openmp_loop_teams_binding);
    return for_statement();
  }
  if ((team_binding || thread_binding) && (collapse == 2 || reduction_name || !lastprivate_names.empty())) {
    s_->diag(begin, Diag::openmp_loop_binding_combination);
    return for_statement();
  }
  auto data = openmp_data_clauses(begin, data_clauses, combined ? OpenMpDataConstruct::combined_loop
                                                              : OpenMpDataConstruct::worksharing_loop);
  if (!data) return for_statement();
  if (collapse == 2) {
    if (reduction_name || has_unroll || schedule || nowait) {
      s_->diag(begin, Diag::openmp_collapse_combination);
      return for_statement();
    }
    return openmp_collapsed_loop(begin, *data, lastprivate_names, generic || order_concurrent);
  }
  if (lastprivate_names.size() > 1) {
    s_->diag(begin, Diag::openmp_lastprivate_index);
    return for_statement();
  }
  if (reduction_name && data->threads) {
    s_->diag(begin, Diag::openmp_reduction_num_threads);
    return for_statement();
  }
  if (reduction_name && nowait) {
    s_->diag(begin, Diag::openmp_reduction_nowait);
    return for_statement();
  }
  const auto int_type = s_->builtin(sema::Builtin::int_);
  const auto reduction_type = reduction_operator ? s_->builtin(reduction_operator->type) : int_type;
  std::optional<u32> lastprivate;
  if (!lastprivate_names.empty()) {
    const auto name = s_->ins().names.intern(lastprivate_names.front());
    const auto expression = s_->name_expr(name, begin, begin + 1);
    const auto local = s_->as<ast::LocalRef>(expression);
    if (!local) {
      if (expression.ok()) s_->diag(begin, Diag::openmp_lastprivate_index);
      return for_statement();
    }
    lastprivate = local->local;
  }
  std::optional<u32> reduction;
  if (reduction_name) {
    const auto expression = s_->name_expr(s_->ins().names.intern(*reduction_name), begin, begin + 1);
    const auto local = s_->as<ast::LocalRef>(expression);
    if (!local) {
      if (expression.ok()) s_->diag(begin, Diag::openmp_reduction);
      return for_statement();
    }
    const auto& original = s_->local(local->local);
    const auto type = s_->types().canonical(original.type);
    const bool reference = !combined && s_->types().is_reference(type);
    const auto object = reference ? s_->types().canonical(s_->types().referee(type)) : type;
    if (original.entity != ast::EntityId::none || object != reduction_type) {
      s_->diag(begin, Diag::openmp_reduction);
      return for_statement();
    }
    if (std::ranges::binary_search(data->shared_locals, local->local)) {
      s_->diag(begin, Diag::openmp_shared_reduction);
      return for_statement();
    }
    if (std::ranges::binary_search(data->private_locals, local->local)) {
      s_->diag(begin, Diag::openmp_private_reduction);
      return for_statement();
    }
    if (!combined && !reference && s_->compatibility() == ast::Compatibility::gcc) {
      const auto* context = openmp_parallel_context_;
      if (!context || local->local >= context->first_local ||
          std::ranges::binary_search(context->private_locals, local->local)) {
        s_->diag(begin, Diag::openmp_reduction_original_private);
        return for_statement();
      }
    }
    reduction = local->local;
  }

  const u32 first_local = static_cast<u32>(s_->locals().size());
  const bool concurrent = generic || order_concurrent;
  const Ex loop = serial_unroll || (combined && !concurrent) ? for_statement()
      : for_statement(std::span<const u32>(data->private_locals), concurrent);
  if (!loop.ok()) return loop;
  auto& builder = s_->builder();
  const auto& tree = s_->ins().ast;
  const auto root = builder.commit(loop.id);
  const auto canonical_error = [&] { s_->diag(loop.begin, Diag::openmp_loop); return loop; };
  if (!tree.is<ast::For>(root)) return canonical_error();
  const auto f = tree.get<ast::For>(root);
  const auto comparison = openmp_value_child(f.condition);
  if (f.init.id == NodeId::none || !tree.is<ast::Binary>(comparison.id) ||
      f.increment.id == NodeId::none || f.body.id == NodeId::none)
    return canonical_error();
  std::optional<u32> induction;
  NodeId initializer = NodeId::none;
  u32 initial_at = loop.begin + f.init.at;
  if (tree.is<ast::DeclStmt>(f.init.id)) {
    const auto decls = tree.children(tree.get<ast::DeclStmt>(f.init.id).decls);
    if (decls.size() != 1 || !tree.is<ast::LocalVar>(decls.front().id)) return canonical_error();
    const auto local = tree.get<ast::LocalVar>(decls.front().id);
    if (local.local != first_local) return canonical_error();
    induction = local.local;
    initializer = local.init.id;
    initial_at += decls.front().at + local.init.at;
  } else if (tree.is<ast::ExprStmt>(f.init.id)) {
    auto assignment = tree.get<ast::ExprStmt>(f.init.id).expr;
    initial_at += assignment.at;
    if (assignment.id != NodeId::none && tree.is<ast::ImplicitConversion>(assignment.id)) {
      assignment = tree.get<ast::ImplicitConversion>(assignment.id).operand;
      initial_at += assignment.at;
    }
    if (assignment.id == NodeId::none || !tree.is<ast::Assign>(assignment.id)) return canonical_error();
    const auto init = tree.get<ast::Assign>(assignment.id);
    if (init.op != ast::AssignOp::assign) return canonical_error();
    induction = openmp_local_ref(init.lhs.id);
    initializer = init.rhs.id;
    initial_at += init.rhs.at;
  }
  if (!induction || s_->local(*induction).entity != ast::EntityId::none ||
      s_->types().canonical(s_->local(*induction).type) != int_type ||
      initializer == NodeId::none) return canonical_error();
  const auto initial_info = s_->expression_info(initializer);
  if (s_->types().canonical(initial_info.type) != int_type) return canonical_error();
  auto lastprivate_index = ast::OpenMpLastprivateIndex::none;
  if (simd && tree.is<ast::ExprStmt>(f.init.id) &&
      !std::ranges::binary_search(data->private_locals, *induction))
    lastprivate_index = s_->compatibility() == ast::Compatibility::spec ? ast::OpenMpLastprivateIndex::including_empty
                                                                        : ast::OpenMpLastprivateIndex::nonempty;
  if (lastprivate) {
    if (lastprivate != induction || std::ranges::binary_search(data->private_locals, *lastprivate)) {
      s_->diag(begin, Diag::openmp_lastprivate_index);
      return loop;
    }
    const auto* context = openmp_parallel_context_;
    if (!context || *lastprivate >= context->first_local ||
        std::ranges::binary_search(context->private_locals, *lastprivate)) {
      s_->diag(begin, Diag::openmp_lastprivate_shared);
      return loop;
    }
    lastprivate_index = s_->compatibility() == ast::Compatibility::spec ? ast::OpenMpLastprivateIndex::including_empty
                                                                        : ast::OpenMpLastprivateIndex::nonempty;
  }
  if (reduction == induction ||
      (s_->compatibility() != ast::Compatibility::gcc &&
       std::ranges::binary_search(data->shared_locals, *induction))) {
    s_->diag(loop.begin, Diag::openmp_index_data);
    return loop;
  }
  const auto condition = tree.get<ast::Binary>(comparison.id);
  const bool inclusive = condition.op == ast::BinaryOp::le;
  const auto bound = s_->expression_info(condition.rhs.id);
  std::vector<u32> control_inputs;
  if ((!inclusive && condition.op != ast::BinaryOp::lt && condition.op != ast::BinaryOp::ne) ||
      openmp_local_ref(condition.lhs.id) != induction ||
      s_->types().canonical(bound.type) != int_type ||
      !openmp_control_inputs(initializer, control_inputs) || !openmp_control_inputs(condition.rhs.id, control_inputs))
    return canonical_error();
  const auto step = openmp_positive_step(f.increment.id, *induction);
  ast::Child runtime_step{};
  if (!step) {
    const auto increment = openmp_value_child(f.increment);
    if (!combined || simd || has_unroll || condition.op == ast::BinaryOp::ne || !tree.is<ast::Assign>(increment.id))
      return canonical_error();
    const auto assignment = tree.get<ast::Assign>(increment.id);
    const auto stride = openmp_local_ref(assignment.rhs.id);
    if (assignment.op != ast::AssignOp::add || openmp_local_ref(assignment.lhs.id) != induction || !stride ||
        s_->types().canonical(s_->expression_info(assignment.rhs.id).type) != int_type) return canonical_error();
    control_inputs.push_back(*stride);
    runtime_step = {assignment.rhs.id, increment.at + assignment.rhs.at};
  } else if (*step != 1 && (has_unroll || condition.op == ast::BinaryOp::ne)) return canonical_error();
  if (std::ranges::contains(control_inputs, *induction) ||
      (reduction && std::ranges::contains(control_inputs, *reduction))) return canonical_error();
  if (std::ranges::any_of(control_inputs, [&](u32 local) {
        return std::ranges::binary_search(data->private_locals, local);
      })) {
    s_->diag(loop.begin, Diag::openmp_private_bound);
    return loop;
  }
  std::erase(data->private_locals, *induction);
  const auto region = concurrent ? OpenMpRegion::concurrent_loop : serial_unroll ? OpenMpRegion::unroll
      : ordered ? OpenMpRegion::ordered_loop : combined ? OpenMpRegion::combined_loop : OpenMpRegion::ordinary;
  const auto captures = openmp_captures(f.body.id, loop.begin + f.body.at,
                                        combined ? std::optional(first_local) : std::nullopt,
                                        OpenMpLoopLocals{*induction, reduction, control_inputs}, data->private_locals,
                                        region);
  const u32 bound_at = loop.begin + comparison.at + condition.rhs.at;
  if (serial_unroll && unroll.mode == OpenMpUnrollMode::bare) return loop;
  if (serial_unroll && !tree.is<ast::DeclStmt>(f.init.id)) return canonical_error();
  const auto bound_end = bound_at + tree.width(condition.rhs.id);
  const auto bound_expr = builder.adopt(condition.rhs.id);
  const auto initial_expr = builder.adopt(initializer);
  u32 full_count = 0;
  const bool full = unroll.mode == OpenMpUnrollMode::full;
  if (full) {
    const auto difference = openmp_constant_loop_difference(
        {initial_expr, initial_at, initial_at + tree.width(initializer), initial_info},
        {bound_expr, bound_at, bound_end, bound});
    if (!difference) {
      s_->diag(begin, Diag::openmp_unroll_full_bound);
      return loop;
    }
    if (!unroll.fully_unroll) return loop;
    const auto count = std::max<std::int64_t>(0, *difference + inclusive);
    if (count > max_openmp_unroll_copies) {
      s_->diag(begin, Diag::openmp_unroll_expansion);
      return loop;
    }
    full_count = static_cast<u32>(count);
  }
  if (has_unroll) {
    const auto copies = full ? full_count : unroll.factor;
    if (copies > 1 && !openmp_unroll_budget(ast::Red(tree, f.body.id, loop.begin + f.body.at), copies))
      return loop;
  }
  auto controls_end = bound_end;
  if (runtime_step.id != NodeId::none) {
    const auto stride_at = loop.begin + runtime_step.at;
    controls_end = std::max(controls_end, stride_at + tree.width(runtime_step.id));
    runtime_step = {builder.adopt(runtime_step.id), stride_at - initial_at};
  }
  const Ex bounds = s_->node(ast::OpenMpLoopBounds{{initial_expr, 0}, {bound_expr, bound_at - initial_at},
                                                  step.value_or(1), runtime_step}, initial_at, controls_end);
  auto logical_reduction = ast::OpenMpLogicalReduction::none;
  if (reduction_operator && reduction_operator->logical)
    logical_reduction = s_->compatibility() == ast::Compatibility::clang ? ast::OpenMpLogicalReduction::preserve_empty
                                                                        : ast::OpenMpLogicalReduction::normalize_empty;
  const Ex loop_control = s_->node(ast::OpenMpLoop{{bounds.id, 0}, *induction,
                                                 reduction.value_or(ast::OpenMpLoop::no_reduction), loop_schedule.chunk,
                                                 reduction_operator ? reduction_operator->identity : 0,
                                                 inclusive, lastprivate_index, logical_reduction,
                                                 static_cast<std::uint16_t>(unroll.factor),
                                                 loop_schedule.dynamic},
                                   initial_at, controls_end);
  const auto control = sema::Sema::at(loop_control, begin);
  ast::Child body{builder.adopt(f.body.id), loop.begin + f.body.at - begin};
  if (ordered) {
    const auto void_type = s_->builtin(sema::Builtin::void_);
    const auto pointer = s_->types().pointer(void_type);
    const auto wide = s_->builtin(s_->world().target.ptrdiff_type);
    const QualType iteration[] = {pointer, wide};
    const auto create = openmp_runtime_entity("__ycxx_omp_ordered_create_v1", pointer, {&wide, 1});
    const auto destroy = openmp_runtime_entity("__ycxx_omp_ordered_destroy_v1", void_type, {&pointer, 1});
    const auto begin_iteration = openmp_runtime_entity("__ycxx_omp_ordered_iteration_v1", void_type, iteration);
    const auto finish = openmp_runtime_entity("__ycxx_omp_ordered_finish_v1", sema::Builtin::void_);
    const auto ordered_body = s_->node(ast::OpenMpOrderedLoop{body, create, destroy, begin_iteration, finish}, begin, pos());
    body = sema::Sema::at(ordered_body, begin);
  }
  if (serial_unroll) return s_->node(ast::OpenMpUnroll{control, body, full, full_count}, begin, pos());
  const auto private_locals = builder.seq(std::span<const u32>(data->private_locals));
  if (combined) {
    const auto shared = builder.seq(std::span<const u32>(captures));
    return s_->node(ast::OpenMpFor{control, body, shared, private_locals, openmp_worker_entity(), data->threads},
                    begin, pos());
  }
  const auto rank = thread_binding ? EntityId::none
      : openmp_runtime_entity(team_binding ? "omp_get_team_num" : "omp_get_thread_num", sema::Builtin::int_);
  const auto threads = thread_binding ? EntityId::none
      : openmp_runtime_entity(team_binding ? "omp_get_num_teams" : "omp_get_num_threads", sema::Builtin::int_);
  auto completion = EntityId::none;
  if (reduction) {
    const QualType params[] = {s_->types().pointer(reduction_type), reduction_type, s_->builtin(sema::Builtin::bool_)};
    completion = openmp_runtime_entity(reduction_operator->completion, s_->builtin(sema::Builtin::void_),
                                       std::span(params).first(reduction_operator->logical ? 3 : 2));
  } else if (!nowait && !team_binding && !thread_binding) {
    completion = openmp_runtime_entity("__ycxx_omp_barrier_v1", sema::Builtin::void_);
  }
  return s_->node(ast::OpenMpWorkshare{control, body, private_locals, rank, threads, completion}, begin, pos());
}

}  // namespace ycxx::parse
