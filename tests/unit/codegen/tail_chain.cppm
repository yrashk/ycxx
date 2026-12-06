// The hand-built L2 function the back-end tests tail-call through (#318, coroutine symmetric
// transfer): `step(Link* p)` with `struct Link { void (*next)(Link*); long count; }`. While the
// count is not zero it decrements it and tail-calls `p->next(p)`; at zero it returns. Each frame
// also holds a 256-byte object, so a chain of calls that did not release the frame first would
// need hundreds of megabytes of stack.
export module ycxx.unit.tail_chain;

import std;
import ycxx.ir;
import ycxx.ir.l2;

export namespace ycxx::unit {

struct Link {
  void (*next)(Link*);
  long count;
};

l2::Function tail_chain() {
  using enum l2::Type;
  using l2::Op;
  using Edge = l2::Builder::SuccArgs;

  l2::Builder b;
  const l2::Type inputs[] = {state, ptr};
  auto entry = b.begin_block(inputs);
  const auto object = b.value(Op::alloca, ptr, {}, {256, 16, 0});
  const auto at = b.value(Op::ptradd, ptr, {b.param(entry, 1), b.value(Op::const_, i64, {}, {8})});
  const auto count = b.value(Op::load, i64, {b.param(entry, 0), at}, {0});
  const l2::Type stored[] = {state};
  const ir::ValueId keep[] = {b.param(entry, 0), object, count};
  const std::uint64_t alias[] = {0};
  const auto saved = b.peek().result(b.emit(Op::store, stored, keep, alias));
  const auto zero = b.value(Op::const_, i64, {}, {0});
  const ir::ValueId done[] = {b.value(Op::icmp, i1, {count, zero}, {std::to_underlying(ir::Pred::eq)})};
  const Edge edges[] = {{ir::BlockId(1), {saved}}, {ir::BlockId(2), {saved, b.param(entry, 1), at, count}}};
  b.emit(Op::cond_br, {}, done, {}, 0, edges);

  const l2::Type last_types[] = {state};
  auto last = b.begin_block(last_types);
  const ir::ValueId returned[] = {b.param(last, 0)};
  b.emit(Op::ret, {}, returned);

  const l2::Type next_types[] = {state, ptr, ptr, i64};
  auto next = b.begin_block(next_types);
  const auto less = b.value(Op::sub, i64, {b.param(next, 3), b.value(Op::const_, i64, {}, {1})});
  const ir::ValueId update[] = {b.param(next, 0), b.param(next, 2), less};
  const auto updated = b.peek().result(b.emit(Op::store, stored, update, alias));
  const auto callee = b.value(Op::load, ptr, {updated, b.param(next, 1)}, {0});
  const ir::ValueId jump[] = {updated, callee, b.param(next, 1)};
  b.emit(Op::tail_call_ind, {}, jump);
  return b.finish({});
}

}  // namespace ycxx::unit
