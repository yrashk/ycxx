// Module implementation unit for WebAssembly Basic C ABI lowering helpers in ycxx.ir.lower.
// Kept out of lower.cppm so routine edits do not regenerate BMIs across downstream modules.
module ycxx.ir.lower;

import std;
import ycxx.ir;
import ycxx.ir.l2;

namespace ycxx::ir::detail {

using T = l2::Type;
using Op2 = l2::Op;

ValueId wasm_align_ptr(l2::Builder& b, ValueId ptr, std::uint32_t align, std::uint8_t ptr_bytes,
                       std::span<const Origin> origin) {
  if (align <= 1) return ptr;
  const T pi = l2::ptr_int(ptr_bytes);
  const ValueId addr = b.value(Op2::ptr2int, pi, {ptr}, {}, 0, origin);
  const ValueId bump = b.value(Op2::const_, pi, {}, {std::uint64_t(align - 1)}, 0, origin);
  const ValueId added = b.value(Op2::add, pi, {addr, bump}, {}, 0, origin);
  const ValueId mask = b.value(Op2::const_, pi, {}, {std::uint64_t(-std::int64_t(align))}, 0, origin);
  const ValueId aligned = b.value(Op2::and_, pi, {added, mask}, {}, 0, origin);
  return b.value(Op2::int2ptr, T::ptr, {aligned}, {}, 0, origin);
}

std::pair<ValueId, ValueId> wasm_emit_va_arg(l2::Builder& b, ValueId state, ValueId cursor, l2::Type fetch,
                                             std::uint64_t size, std::uint32_t align, std::uint8_t ptr_bytes,
                                             std::span<const Origin> origin) {
  const T pi = l2::ptr_int(ptr_bytes);
  const ValueId cur = b.value(Op2::load, T::ptr, {state, cursor}, {0}, 0, origin);
  const ValueId aligned = wasm_align_ptr(b, cur, align, ptr_bytes, origin);
  const T mem_t = fetch == T::i1 ? T::i8 : fetch;
  ValueId val = b.value(Op2::load, mem_t, {state, aligned}, {0}, 0, origin);
  if (fetch == T::i1) val = b.value(Op2::trunc, T::i1, {val}, {}, 0, origin);
  const ValueId step = b.value(Op2::const_, pi, {}, {size}, 0, origin);
  const ValueId next = b.value(Op2::ptradd, T::ptr, {aligned, step}, {}, 0, origin);
  const T st[] = {T::state};
  const ValueId store_ops[] = {state, cursor, next};
  const std::uint64_t alias[] = {0};
  const ValueId after = b.peek().result(b.emit(Op2::store, st, store_ops, alias, 0, {}, origin));
  return {after, val};
}

std::pair<ValueId, ValueId> wasm_emit_va_arg_addr(l2::Builder& b, ValueId state, ValueId cursor,
                                                  std::uint64_t size, std::uint32_t align, std::uint8_t ptr_bytes,
                                                  std::span<const Origin> origin) {
  const T pi = l2::ptr_int(ptr_bytes);
  const ValueId cur = b.value(Op2::load, T::ptr, {state, cursor}, {0}, 0, origin);
  const ValueId aligned = wasm_align_ptr(b, cur, align, ptr_bytes, origin);
  const ValueId step = b.value(Op2::const_, pi, {}, {size}, 0, origin);
  const ValueId next = b.value(Op2::ptradd, T::ptr, {aligned, step}, {}, 0, origin);
  const T st[] = {T::state};
  const ValueId store_ops[] = {state, cursor, next};
  const std::uint64_t alias[] = {0};
  const ValueId after = b.peek().result(b.emit(Op2::store, st, store_ops, alias, 0, {}, origin));
  return {after, aligned};
}

ValueId wasm_emit_varargs_buffer(l2::Builder& b, ValueId& state, std::span<const WasmVarArg> args,
                                 std::uint8_t ptr_bytes, std::uint32_t& frame_objects,
                                 std::span<const Origin> origin) {
  if (args.empty()) return b.value(Op2::const_, T::ptr, {}, {0}, 0, origin);
  std::uint64_t total = 0;
  std::uint32_t max_align = 1;
  std::vector<std::uint64_t> offsets;
  offsets.reserve(args.size());
  for (const WasmVarArg& a : args) {
    const std::uint32_t al = std::max<std::uint32_t>(a.align, 1);
    max_align = std::max(max_align, al);
    total = (total + al - 1) / al * al;
    offsets.push_back(total);
    total += a.size;
  }
  if (total == 0) return b.value(Op2::const_, T::ptr, {}, {0}, 0, origin);
  const T pi = l2::ptr_int(ptr_bytes);
  const ValueId buf = b.value(Op2::alloca, T::ptr, {}, {total, max_align, 0x80000000u + frame_objects++}, 0, origin);
  const T st[] = {T::state};
  const std::uint64_t alias[] = {0};
  for (std::size_t i = 0; i < args.size(); ++i) {
    ValueId dst = buf;
    if (offsets[i] != 0) {
      const ValueId off = b.value(Op2::const_, pi, {}, {offsets[i]}, 0, origin);
      dst = b.value(Op2::ptradd, T::ptr, {buf, off}, {}, 0, origin);
    }
    ValueId val = args[i].value;
    if (args[i].type == T::i1) val = b.value(Op2::zext, T::i8, {val}, {}, 0, origin);
    const ValueId store_ops[] = {state, dst, val};
    state = b.peek().result(b.emit(Op2::store, st, store_ops, alias, 0, {}, origin));
  }
  return buf;
}

}  // namespace ycxx::ir::detail
