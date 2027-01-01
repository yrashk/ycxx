// The node kinds: one closed list, `Nodes`, of plain aggregates (docs/design/ast.md §3.3). Nodes
// hold no position; a child edge holds its offset relative to the parent. Fingerprint, equality,
// walking, dispatch and compaction are derived from these definitions by reflection, so adding a
// kind is adding a struct and listing it.
//
// This first list is the core's: enough expression and structure kinds to exercise the
// machinery, including every sequencing shape of §3.7.4. The parser (M2) and sema (M3) add the
// rest of the language's kinds here.
export module ycxx.ast.nodes;

import std;
import ycxx.ast.handles;
import ycxx.ast.schema;

export namespace ycxx::ast {

// ---------------------------------------------------------------- expressions

// A literal; its value is a constant (§5.5).
struct Literal {
  // A folded enclosing-variable read is not an integer-literal token ([conv.ptr]).
  static constexpr u8 from_enclosing_local = 0x80;
  ExprInfo info;
  ConstId value;
};

// A name that resolved to an entity.
struct DeclRef {
  ExprInfo info;
  EntityId entity;
  bool reference = false;  // the entity holds the address of the object this expression denotes
};

// A name that resolved to a block-scope variable or a parameter: an index into
// `BodySema::locals`, whose first entries are the function's parameters (§4.4).
struct LocalRef {
  ExprInfo info;
  u32 local;
};

// An enclosing automatic object inaccessible by identity. Sema must replace its permitted
// non-odr-uses and diagnose any remaining occurrence before the body can be lowered.
struct EnclosingLocal {
  ExprInfo info;
  NameId name;
  ConstId value;  // none while a template initializer is value-dependent
  bool local_class;
};

// Both forms preserve a single operand's type and value category. C++ observes
// written parentheses (`decltype((x))`, `(f)(x)`, §3.4). C generic selection
// evaluates only the chosen association (N3096 §6.5.1.1).
enum class GroupingForm : u8 { parenthesized, generic_selection };

struct Paren {
  ExprInfo info;
  [[=sequenced]] Child operand;
  GroupingForm form = GroupingForm::parenthesized;
};

enum class UnaryOp : u8 { plus, minus, not_, compl_, deref, address_of, pre_inc, pre_dec, post_inc, post_dec, real_part, imag_part };

struct Unary {
  ExprInfo info;
  UnaryOp op;
  [[=sequenced]] Child operand;
};

// The binary operators whose operands are unsequenced ([intro.execution]).
enum class BinaryOp : u8 { mul, div, rem, add, sub, lt, gt, le, ge, eq, ne, bit_and, bit_xor, bit_or, shl, shr };

struct Binary {
  static constexpr u8 rewritten_three_way = 0x80;  // The built-in comparison with a synthesized zero.
  ExprInfo info;
  BinaryOp op;
  [[=unsequenced]] Child lhs;
  [[=unsequenced]] Child rhs;
};

// The built-in three-way comparison `a <=> b` ([expr.spaceship]): `lhs` and `rhs` are prvalues of
// their common arithmetic or object pointer type. The result, a prvalue of a comparison category
// type ([cmp.categories]), is a copy of one of `results`: the static data members of that type
// that name its values, `less`, `equal` (`equivalent`), `greater` and, for
// `std::partial_ordering`, `unordered`.
struct ThreeWay {
  ExprInfo info;
  [[=unsequenced]] Child lhs;
  [[=unsequenced]] Child rhs;
  SeqId<EntityId> results;
};

// The binary operators whose left operand is sequenced before the right: shifts ([expr.shift]),
// `&&` and `||` ([expr.log.and], [expr.log.or]), the comma ([expr.comma]) and pointer-to-member
// access ([expr.mptr.oper]).
enum class OrderedOp : u8 { shl, shr, logical_and, logical_or, comma, dot_star, arrow_star };

struct OrderedBinary {
  ExprInfo info;
  OrderedOp op;
  [[=sequenced(0)]] Child lhs;
  [[=sequenced(1)]] Child rhs;
};

// Simple and compound assignment operators. The node specifies operand sequencing.
enum class AssignOp : u8 { assign, mul, div, rem, add, sub, shl, shr, bit_and, bit_xor, bit_or, trivial_class_copy };

// For a compound assignment `E1 op= E2` ([expr.assign]), `computation` is the type `E1 op E2`
// is computed in: the common type of the usual arithmetic conversions, the promoted type of `E1`
// for a shift, or `E1`'s pointer type for pointer `+=` and `-=`. `rhs` is already converted to
// it (or, for a shift, promoted; for a pointer, an integer), and the result is converted back to
// `E1`'s type. A simple assignment's `rhs` is converted to `E1`'s type, and `computation` is
// `E1`'s type too.
// A `trivial_class_copy` is an assignment whose implicit operator and representation copy
// were checked by sema. The right side can designate its source object directly.
struct Assign {
  ExprInfo info;
  AssignOp op;
  [[=sequenced(1)]] Child lhs;
  [[=sequenced(0)]] Child rhs;
  QualType computation;
};

// Unsequenced C assignment outside a bit-field (N3096 §6.5.16,
// N3220 §6.5.17). The operand conversions and computation type follow Assign.
// A compound reads the destination as part of its left operand. The store
// follows both value computations and supplies the unqualified prvalue.
// For a discarded trivial_class_copy, rhs is the converted record
// source. The result never designates lhs, even for an exact self-copy.
struct ScalarAssign {
  ExprInfo info{};
  [[=unsequenced]] Child lhs;
  [[=unsequenced]] Child rhs;
  AssignOp op = AssignOp::assign;
  QualType computation = info.type;
};

// `c ? a : b` ([expr.cond]): the condition is sequenced before the operand that is evaluated,
// and only one of `then_` and `else_` is evaluated. The condition is converted to bool; the two
// operands are converted to the result type.
struct Conditional {
  // In ExprInfo::flags when a class glvalue used the legacy value conversion.
  static constexpr u8 unchecked_class_copy = 0x80;
  ExprInfo info;
  [[=sequenced(0)]] Child condition;
  [[=sequenced(1)]] Child then_;
  [[=sequenced(2)]] Child else_;
};

// `a[b]`: `a` is sequenced before `b` ([expr.sub]).
struct Subscript {
  ExprInfo info;
  [[=sequenced(0)]] Child base;
  [[=sequenced(1)]] Child index;
};

// A builtin that is a call of a C library function (docs/EXTENSIONS.md). Constant evaluation
// reads the bytes itself; at run time it stays the library call.
enum class LibraryBuiltin : u8 { none, memchr, memcmp };

// A call: the callee is sequenced before the arguments, which are indeterminately sequenced
// with each other ([expr.call]).
struct Call {
  ExprInfo info;
  EntityId function;  // none for a call through a pointer or object
  [[=sequenced(0)]] Child callee;
  [[=indeterminately_sequenced(1)]] ChildList args;
  LibraryBuiltin builtin = LibraryBuiltin::none;
};

// C permits interleaving argument evaluations, including around nested calls.
// All operands finish before entry to the called function (N3096 §6.5.2.2/8).
struct UnsequencedCall {
  ExprInfo info;
  EntityId function;
  [[=unsequenced]] Child callee;
  [[=unsequenced]] ChildList args;
};

// A single-object new-expression ([expr.new]): allocation is sequenced before initialization.
// `allocation` calls the selected allocation function with the size, then the new-placement's
// arguments, if `placement`. A non-allocating form ([new.delete.placement]) reuses the storage it
// is given. Any other allocation function with a non-throwing exception specification may return
// null, and the object is then not initialized ([expr.new]/20). `deallocation` is the matching
// deallocation function an exception from the initialization calls ([expr.new]/28), none when
// there is none: without a new-placement, the usual function, which takes the size after the
// storage and `release`'s arguments; with one, the matching placement function (#1135). Both can
// be the class's own ([class.free]).
enum class UsualRelease : u8 {
  storage,  // the storage alone: a class's `operator delete(void*)`
  sized,    // and the size
  aligned,  // and the allocation call's alignment argument, for a new-extended alignment: GCC 16.2
            // and Clang 23 release unsized here ([expr.delete]/10 leaves it unspecified)
};
struct NewObject {
  ExprInfo info;
  [[=sequenced(0)]] Child allocation;
  [[=sequenced(1)]] Child init;
  bool placement = false;
  bool reuses_storage = false;
  UsualRelease release = UsualRelease::sized;
  EntityId deallocation = EntityId::none;
};

// Single-object delete of a complete scalar or class object ([expr.delete]): the operand is
// the typed pointer prvalue. When it is non-null, the destructor (none when trivial) ends the
// object, and the usual deallocation function `function`, global or the class's own
// ([class.free]), releases its storage. `arguments` follow the storage: none, the size, or for a
// new-extended alignment the size and the `std::align_val_t` alignment ([expr.delete]/11).
struct DeleteObject {
  ExprInfo info;
  EntityId function;
  [[=sequenced(0)]] Child address;
  [[=sequenced(1)]] ChildList arguments;
  EntityId destructor = EntityId::none;
};

// Scalar delete through a nonthrowing virtual destructor of a native class ([expr.delete]).
// A non-null operand supplies the receiver for its deleting destructor's table slot.
struct VirtualDelete {
  ExprInfo info;
  [[=sequenced(0)]] Child address;
  u32 slot;
};

// One-dimensional array new ([expr.new]). The bound is converted to size_t, a literal when sema
// folded written literal arithmetic, and the initializer describes each element. A cookie-free
// allocation is the call `allocation` (none: not supported yet) of the selected operator new[]:
// its first argument is the element size, a literal, and the rest are the new-placement's. The
// function receives bound × element size bytes instead, or SIZE_MAX bytes past that product's
// range, which no allocation can satisfy ([expr.new]/9). A non-throwing allocation function may
// return null, and the elements are then not initialized ([expr.new]/20).
struct NewArray {
  ExprInfo info;
  [[=sequenced(0)]] Child bound;
  [[=sequenced(1)]] Child allocation;
  [[=sequenced(2)]] Child element_init;
};

// Array delete ([expr.delete]) preserves the typed pointer operand and the usual unsized deallocator.
struct DeleteArray {
  ExprInfo info;
  EntityId function;
  [[=sequenced]] Child operand;
};

// Built-in functions handled during evaluation (docs/EXTENSIONS.md).
enum class BuiltinOp : u8 {
  fabs, strlen, trap, unreachable, add_overflow, mul_overflow, nansl, ctz_gcc_zero, clzll, clz,
  fp_isnan, fp_issignaling, fp_signbit,  // GNU classification of a binary32, binary64 or x87 operand, as int
  // GNU type-generic bit operations on the operand's own integer type, as int. `ctzg` and `clzg`
  // take a second, `int` operand when the call gives a fallback for zero.
  ctzg, clzg, popcountg, parityg, ffsg, clrsbg, bswap16, bswap32, bswap64,
  // GNU classification of a floating operand, as int: `fp_classify` takes the five `int` results
  // for NaN, infinite, normal, subnormal and zero first, then the operand.
  fp_isinf, fp_isfinite, fp_isnormal, fp_classify,
  // The `<math.h>` comparison macros on two operands of one floating type, as int.
  fp_isgreater, fp_isgreaterequal, fp_isless, fp_islessequal, fp_islessgreater, fp_isunordered,
  // `__builtin_clear_padding(p)`: the first operand is the pointer and the second the pointee's
  // alignment; the rest are `size_t` literals, in threes, each a byte offset, a byte count and
  // the mask of the bits to clear in each byte.
  clear_padding,
  // WebAssembly native linear-memory, bulk-memory, and IEEE-754 instructions.
  wasm_memory_size, wasm_memory_grow, wasm_memory_copy, wasm_memory_fill,
  wasm_fp_sqrt, wasm_fp_ceil, wasm_fp_floor, wasm_fp_trunc, wasm_fp_nearest, wasm_fp_copysign,
  complex,
  // `__builtin_return_address(n)` and `__builtin_frame_address(n)`: the one operand is the level
  // `n`, an `unsigned int` literal.
  return_address, frame_address,
  // `__builtin_coro_*` on a coroutine frame's header (`CoroutineFrameHeader`, #318). Each takes the
  // frame (or, for `coro_promise`, the frame or the promise) as a `void*`, then a `ptrdiff_t`
  // literal: the byte offset of the word it reads (`coro_done`: the resume function, which is null
  // once the coroutine is suspended at its final suspend point; `coro_resume`, `coro_destroy`: the
  // function they call with the frame), or for `coro_promise` the signed offset from its operand to
  // the result.
  coro_done, coro_resume, coro_destroy, coro_promise,
  // GNU `__builtin_sub_overflow`, as `add_overflow` and `mul_overflow`.
  sub_overflow,
};
struct BuiltinCall {
  ExprInfo info;
  BuiltinOp op;
  [[=indeterminately_sequenced]] ChildList args;
};

// Native atomic operations. Orders and the update operation use ir::MemOrder and ir::Rmw values.
enum class AtomicOp : u8 { load, store, rmw, compare_exchange, fence, floating_update, integer_conditional_update };
struct AtomicCall {
  ExprInfo info;
  AtomicOp op;
  u8 order;
  u8 failure_order;
  u8 update;
  bool returns_new;
  bool rhs_before_address;
  bool reverse_operands;
  [[=indeterminately_sequenced]] ChildList args;
};

// The written destination type and source expression of __builtin_bit_cast.
struct BitCast {
  ExprInfo info;
  QualType destination;
  [[=sequenced]] Child source;
  u32 type_at;
  bool supported;
};

// A folded __builtin_constant_p result. The operand is retained for expression analysis,
// including noexcept, but is never executed.
struct ConstantProbe {
  ExprInfo info;
  [[=sequenced]] Child operand;
  bool proved;
};

// Variadic operations ([cstdarg.syn]). Operands are the normalized cursor addresses.
enum class VaOp : u8 { start, arg, copy, end };
struct VariadicBuiltin {
  ExprInfo info;
  VaOp op;
  [[=indeterminately_sequenced]] ChildList args;
};

// The standard conversions ([conv]) and the others an implicit conversion sequence is made of.
// `integral` covers integral promotions ([conv.prom]) and conversions ([conv.integral]), told
// apart by the types, and `floating` floating-point promotions ([conv.fpprom]) and conversions
// ([conv.double]); `floating_integral` goes either way between the two ([conv.fpint]); `to_void`
// is a discarded-value expression's conversion ([expr.context]).
enum class ConversionKind : u8 {
  lvalue_to_rvalue, integral, floating_integral, user_defined, derived_to_base,
  array_to_pointer, function_to_pointer, qualification, boolean, null_pointer, to_void,
  pointer,  // [conv.ptr]: an object pointer to `cv void*`
  floating,
  array_copy,  // [dcl.struct.bind]: initialize the hidden array, element by element
  base_to_derived,  // [expr.static.cast]: undo a direct base adjustment
  pointer_to_integral, integral_to_pointer,  // [expr.reinterpret.cast]
  reinterpret,  // [expr.reinterpret.cast]: the value or glvalue as another type, never constant
  real_to_complex,  // C99 / GNU: real arithmetic value to `_Complex T` (`{val, 0}`)
};

// A conversion node of width zero beyond its operand (§3.3). `function` names a user-defined
// conversion function or the direct base class in a class adjustment.
struct ImplicitConversion {
  ExprInfo info;
  ConversionKind conversion;
  EntityId function;
  [[=sequenced]] Child operand;
};

// The caller selects a built-in conversion after language-specific checks
// (N3096 §6.3, [conv]). A read retains the source bit-field width for
// promotion. Other prvalues no longer designate the bit-field.
constexpr ImplicitConversion builtin_conversion(NodeId operand, ConversionKind kind, QualType to,
                                                ValueCategory category = ValueCategory::prvalue,
                                                u8 source_bit_width = 0) {
  const bool keep_width = kind == ConversionKind::lvalue_to_rvalue || category != ValueCategory::prvalue;
  const ExprInfo info{to, category, 0, keep_width ? source_bit_width : u8(0)};
  return {info, kind, EntityId::none, {operand, 0}};
}

// Class member access ([expr.ref]): `object.member`, or with `arrow` 1 `object->member`, whose
// object is then the pointer. `field` is the member's position among its class's non-static data
// members, the access path step the IR takes. With `reference` 1 the member is a reference, and
// the result is the object it refers to ([expr.ref]/7.2).
struct Member {
  ExprInfo info;
  EntityId member;
  u32 field;
  u32 arrow;
  u32 reference;
  [[=sequenced]] Child object;
};

// Temporary materialization ([conv.rval], [class.temporary]): a temporary object initialized from
// the prvalue `operand`, as an xvalue. It is destroyed by `destructor` (none if trivial) at the end
// of the full-expression, or, with `extended` 1, when the reference it was bound to goes out of
// scope ([class.temporary]/6). `extended` 2 marks a call's argument object for a parameter of class
// type ([expr.call]/7), passed by value; it too ends with the full-expression.
struct Materialize {
  ExprInfo info;
  EntityId destructor;
  u32 extended;
  [[=sequenced]] Child operand;
};

// N3096 §6.5.2.2 and [expr.call]. A by-value record argument needs
// independent storage. The xvalue identifies that object internally,
// without changing the value category of the source expression.
constexpr Materialize materialized_object(QualType type, Child operand, EntityId destructor,
                                          bool extended, bool argument) {
  return {{type, ValueCategory::xvalue, 0}, destructor, extended ? 1u : argument ? 2u : 0u, operand};
}

// A constructor call initializing a prvalue's result object ([class.ctor], [dcl.init.general]):
// `T(args)`, `T{args}`, or an initialization that resolved to `ctor`. With `zero_first` 1 the
// object is zero-initialized first (value-initialization, [dcl.init.general]/9).
struct CtorCall {
  ExprInfo info;
  EntityId ctor;
  u32 zero_first;
  [[=indeterminately_sequenced]] ChildList args;
};

// `this` ([expr.prim.this]): a prvalue pointer to the object a non-static member function was
// called on. An implicit member access ([class.mfct.non.static]) names it with width 0.
struct This {
  ExprInfo info;
};

// A call of a non-static member function ([expr.call], [class.mfct.non.static]): `object` is the
// implicit object argument as a pointer prvalue (`&a` for `a.f()`, `p` for `p->f()`, `this` for an
// implicit call), sequenced before the arguments.
struct MemberCall {
  ExprInfo info;
  EntityId function;
  [[=sequenced(0)]] Child object;
  [[=indeterminately_sequenced(1)]] ChildList args;
};

// An explicit destructor call ([class.dtor]): the object ends its lifetime without
// releasing its storage. A trivial destructor has no function to call.
struct ExplicitDestroy {
  ExprInfo info;
  EntityId function;
  [[=sequenced]] Child object;  // the object's address
};

// The ABI slot relative to the table's address point, and the statically selected member
// that supplies the default arguments.
struct VirtualMemberSelection {
  u32 slot;
  EntityId function = EntityId::none;  // none for peer-only virtual call profiles
  constexpr bool operator==(const VirtualMemberSelection&) const = default;
};

// An unqualified ordinary virtual call ([class.virtual]).
struct VirtualMemberCall {
  ExprInfo info;
  QualType callee;  // pointer to the ABI function type, which includes the receiver parameter
  SeqId<VirtualMemberSelection> selection;  // one record keeps the payload within the inline budget
  [[=sequenced(0)]] Child object;
  [[=indeterminately_sequenced(1)]] ChildList args;
};

// An immediate virtual member call ([expr.const.core], [class.virtual]). `function` is the
// statically selected member, which also supplies any default arguments. Only an unqualified
// call needs the receiver's dynamic type.
struct ImmediateVirtualCall {
  ExprInfo info;
  EntityId function;
  [[=sequenced(0)]] Child object;
  [[=indeterminately_sequenced(1)]] ChildList args;
  u8 qualified;
};

// `dynamic_cast<cv void*>(p)` ([expr.dynamic.cast]): the address of the most derived object.
struct DynamicCastVoid {
  ExprInfo info;
  [[=sequenced]] Child operand;
};

// A typed runtime pointer cast ([expr.dynamic.cast]) through `runtime`, Itanium `__dynamic_cast`
// (§2.9.7), with the source and target classes' RTTI. `hint` is its `src2dst` argument.
struct DynamicCastPointer {
  ExprInfo info;
  EntityId source_rtti;
  EntityId target_rtti;
  EntityId runtime;
  std::int8_t hint = -1;
  [[=sequenced]] Child operand;
};

// A typed runtime cast to a reference ([expr.dynamic.cast]/9): `cast` is the pointer cast of the
// operand's address, and a null result calls `bad_cast` (`__cxa_bad_cast`, Itanium C++ ABI §3.4),
// which throws std::bad_cast. Otherwise the result designates the object the pointer points to.
struct DynamicCastReference {
  ExprInfo info;
  EntityId bad_cast;
  [[=sequenced]] Child cast;
};

// `typeid` whose result is known without evaluating anything ([expr.typeid]/4, /5): an lvalue of
// `const std::type_info` that designates `object`, the type's Itanium descriptor (Itanium C++ ABI
// §2.9.2). The operand of `typeid(expression)` is unevaluated and is not kept.
struct TypeidStatic {
  ExprInfo info;
  EntityId object;
};

// `typeid` of a glvalue of polymorphic class type ([expr.typeid]/3): the descriptor of the most
// derived object, from the type_info slot of its virtual table (Itanium C++ ABI §2.5.2). When the
// operand is `*p`, a null `p` calls `bad_typeid` (`__cxa_bad_typeid`, §3.4), which throws
// `std::bad_typeid`.
struct TypeidDynamic {
  ExprInfo info;
  EntityId bad_typeid;
  [[=sequenced]] Child operand;
};

// Assignment notation calls a member function with the argument sequenced before its object
// ([expr.assign], [over.match.oper]). `object` is the implicit pointer argument.
struct AssignmentCall {
  ExprInfo info;
  EntityId function;
  [[=sequenced(0)]] Child rhs;
  [[=sequenced(1)]] Child object;
};

// Aggregate initialization after analysis ([dcl.init.aggr], [dcl.init.general]). The sequence
// contains one converted initializer per aggregate element, with omissions filled in and any
// brace elision and designators resolved. A sub-aggregate's initializer is an `InitList` or a
// prvalue of its type. The normalized children execute in order. C++ requires
// that order. For C automatic integer arrays it is one permitted choice (#4249).
struct InitList {
  ExprInfo info;
  [[=sequenced]] ChildList elems;
  // A union has at most one initializer. Its physical field index
  // participates in identity even when two variants have the same type.
  // Zero for positional initialization and all non-union lists.
  u32 union_member = 0;
};

// A lambda-expression ([expr.prim.lambda]): a prvalue of its closure type, whose captures are
// initialized in field order by `inits`, `MemberInit`s ([expr.prim.lambda.capture]/15).
struct Lambda {
  ExprInfo info;
  EntityId closure;
  [[=sequenced]] ChildList inits;
};

// Value-initialization of an object of the type ([dcl.init.general]): for a scalar, zero; for an
// aggregate without constructors, every element value-initialized.
struct ValueInit {
  ExprInfo info;
};

// Default-initialization of an object of scalar or aggregate type that performs no
// initialization ([dcl.init.general]/7.3): its value is erroneous, or indeterminate.
struct DefaultInit {
  ExprInfo info;
};

// Default-initialization of a complete automatic object with an Itanium vtable.
struct PeerRootInit {
  ExprInfo info;
  EntityId vtable;
};

// An omitted field initialized from its default member initializer ([class.mem.general]).
// Its child was analysed at the declaration; `this` is the enclosing InitList's destination.
struct DefaultMemberInit {
  ExprInfo info;
  [[=sequenced]] Child init;
};

// A type- or value-dependent construct of a template's definition ([temp.dep]), analysed no
// further: its operands as written. Its type is `Builtin::dependent`, or the type [temp.dep.expr]
// fixes when the construct is only value-dependent. A template's bodies are instantiated by
// analysing their tokens again with the template arguments bound (ast.md §6.4 as amended by #88),
// so this kind needs no payload beyond its operands.
struct Dependent {
  static constexpr u8 enclosing_local_read = 0x80;
  ExprInfo info;
  [[=indeterminately_sequenced]] ChildList operands;
};

// The name of an unqualified function call that lookup did not find at a template's definition
// ([temp.dep.candidate]): argument-dependent lookup at the point of instantiation may.
struct DepName {
  ExprInfo info;
  NameId name;
};

// ---------------------------------------------------------------- structure

struct ExprStmt {
  Child expr;
};

// The destructors a scope exit runs are not listed on the exiting statement: each object names
// its own (`LocalVar::destructor`, `Materialize::destructor`, `DestroyMember`), and `function_ir`
// derives every exit edge's calls from the scopes it leaves (ast.md §3.7.3, #135).
struct Return {
  Child value;
};

struct Compound {
  ChildList stmts;
};

struct If {
  Child init;
  Child condition;
  Child then_;
  Child else_;
};

// [stmt.if]: `if consteval`, or with `negated` 1 `if !consteval`. The first substatement runs when
// the statement is evaluated in a manifestly constant-evaluated context.
struct IfConsteval {
  u32 negated;
  Child then_;
  Child else_;
};

// A statement-position asm-declaration ([dcl.asm]) with an ordinary string.
struct Asm {
  ConstId text;
};

// GNU extended asm with an empty template, no operands and a single memory clobber.
struct AsmMemoryBarrier {};

// [dcl.pre]: `static_assert(condition, message)`, checked when it was analysed. The condition is
// converted to bool; the message is a string literal's `VString`, or none.
struct StaticAssert {
  Child condition;
  ConstId message;
};

// [stmt.while]: the condition is converted to bool.
struct While {
  Child condition;
  Child body;
};

// [stmt.do]
struct Do {
  Child body;
  Child condition;
};

// [stmt.for]: `init` is a statement; `condition` and `increment` may be absent.
struct For {
  Child init;
  Child condition;
  Child increment;
  Child body;
};

enum class OpenMpLastprivateIndex : u8 { none, nonempty, including_empty };
enum class OpenMpLogicalReduction : u8 { none, normalize_empty, preserve_empty };

struct OpenMpLoopBounds {
  Child initial;
  Child bound;
  u32 step = 1;
  Child stride{};
};

struct OpenMpCollapsedLoop {
  Child outer;
  Child inner;
};

// The checked loop bounds, private local indices, and schedule.
struct OpenMpLoop {
  static constexpr u32 no_reduction = ~0u;
  Child bounds;
  u32 induction;
  u32 reduction;
  u32 chunk;  // Zero selects the contiguous static partition.
  std::int32_t reduction_identity;
  bool inclusive;
  OpenMpLastprivateIndex lastprivate_index = OpenMpLastprivateIndex::none;
  OpenMpLogicalReduction logical_reduction = OpenMpLogicalReduction::none;
  u16 unroll_factor = 1;
  bool dynamic = false;
  bool has_reduction() const { return reduction != no_reduction; }
};

struct OpenMpFor {
  Child loop;
  Child body;
  SeqId<u32> shared;
  SeqId<u32> private_locals;
  EntityId worker;
  u32 threads;  // Zero uses the runtime's default request.
};

struct OpenMpOrdered {
  Child body;
  EntityId enter;
  EntityId leave;
};

struct OpenMpOrderedLoop {
  Child body;
  EntityId create;
  EntityId destroy;
  EntityId iteration;
  EntityId finish;
};

struct OpenMpWorkshare {
  Child loop;
  Child body;
  SeqId<u32> private_locals;
  EntityId rank;     // Absent for thread binding, which uses rank zero.
  EntityId threads;  // Absent for thread binding, which uses one participant.
  EntityId completion = EntityId::none;
};

struct OpenMpUnroll {
  Child loop;
  Child body;
  bool full;
  u32 full_count;
};

struct OpenMpLoopSizes {
  u32 rows;
  u32 columns;
  constexpr bool operator==(const OpenMpLoopSizes&) const = default;
};

struct OpenMpTile {
  Child loops;
  Child body;
  SeqId<OpenMpLoopSizes> sizes;
};

struct OpenMpStripe {
  Child loops;
  Child body;
  OpenMpLoopSizes sizes;
};

struct OpenMpFlatten {
  Child loops;
  Child body;
  u16 unroll_factor;
};

struct OpenMpFuseLoop {
  Child control;
  Child body;
  bool predeclared;
};

struct OpenMpFuse {
  ChildList before;
  ChildList loops;
  ChildList after;
  bool update_external_index;
};

struct OpenMpSimd {
  static constexpr u32 no_induction = ~0u;
  Child loop;
  Child condition;
  Child data;
  u32 induction;
  OpenMpLastprivateIndex index;
};

struct OpenMpSimdData {
  SeqId<u32> private_locals;
  SeqId<u32> lastprivate_locals;
  u32 reduction;
};

struct OpenMpSingle {
  Child body;
  EntityId rank;
  EntityId barrier = EntityId::none;
  SeqId<u32> copyprivate_locals;
  EntityId publish = EntityId::none;
};

struct OpenMpSections {
  ChildList sequences;
  SeqId<u32> private_locals;
  SeqId<u32> firstprivate_locals;
  EntityId rank;
  EntityId threads;
  EntityId barrier = EntityId::none;
};

struct OpenMpMasked {
  Child body;
  EntityId rank;
  int filter;
};

struct OpenMpCritical {
  Child body;
  Child argument;
  NameId name;
  EntityId enter;
  EntityId leave;
};

struct OpenMpParallel {
  Child body;
  SeqId<u32> shared;
  SeqId<u32> private_locals;
  SeqId<u32> firstprivate_locals;
  EntityId worker;
  u32 threads;  // Zero uses the runtime's default request.
};

struct OpenMpParallelConditionBody {
  Child body;
  Child condition;
  EntityId runtime;
  Child message;
  bool warning = false;
};

struct OpenMpTeams {
  Child body;
  SeqId<u32> shared;
  SeqId<u32> private_locals;
  EntityId worker;
  EntityId runtime;
  u32 teams;
  u32 thread_limit;
};

struct OpenMpBarrier {
  EntityId runtime;
};

enum class OpenMpDependenceKind : u8 { read, write, mutex };

struct OpenMpDependence {
  u32 local;
  OpenMpDependenceKind kind;
  constexpr bool operator==(const OpenMpDependence&) const = default;
};

struct OpenMpTask {
  Child body;
  SeqId<u32> shared;
  SeqId<u32> private_locals;
  SeqId<u32> firstprivate_locals;
  SeqId<OpenMpDependence> dependences;
  EntityId worker;
  EntityId submit;
};

struct OpenMpReductionItem {
  u32 local = OpenMpLoop::no_reduction;
  EntityId global = EntityId::none;
  constexpr bool operator==(const OpenMpReductionItem&) const = default;
};

struct OpenMpScopeReduction {
  OpenMpReductionItem item;
  QualType type;
  EntityId combine;
  constexpr bool operator==(const OpenMpScopeReduction&) const = default;
};

struct OpenMpScope {
  Child body;
  SeqId<OpenMpScopeReduction> reductions;
  EntityId completion;
};

struct OpenMpTaskReductionBody {
  Child body;
  OpenMpReductionItem item;
  EntityId find;
  EntityId bind;
};

struct OpenMpTaskFinalBody {
  Child body;
  Child condition;
  bool immediate;
};

struct OpenMpTaskwait {
  EntityId runtime;
  SeqId<OpenMpDependence> dependences;
};

struct OpenMpTaskyield {
  EntityId runtime;
};

struct OpenMpTaskloopControl {
  Child loop;
  Child immediate;
  Child final;
  EntityId threads;
  u32 requested_tasks;
};

struct OpenMpTaskloopBody {
  Child control;
  Child body;
  SeqId<u32> lastprivate_locals;
  u32 grainsize;
  OpenMpLastprivateIndex lastprivate_index = OpenMpLastprivateIndex::none;
};

struct OpenMpTaskgroup {
  Child body;
  EntityId enter;
  EntityId leave;
  OpenMpReductionItem reduction;
};

// The outlined definition reuses the enclosing part's local indices and source offsets.
struct OpenMpWorker {
  Child region;
};

// [stmt.expand]: a dependent body has one pattern. A concrete body has one
// compound statement per element, preceded by any hidden range declaration.
struct ExpansionStmt {
  Child init;
  Child range;
  ChildList body;
  bool dependent;
};

// [stmt.break], [stmt.cont].
struct Break {};
struct Continue {};

// A block-scope simple-declaration ([stmt.dcl]): its `LocalVar`s, in order.
struct DeclStmt {
  ChildList decls;
};

// A condition that declares a variable ([stmt.pre]/4): the `LocalVar`, then the variable's value
// converted to bool, or for a `switch` promoted ([stmt.switch]/5). It stands where the condition's
// expression would.
struct CondDecl {
  Child var;
  Child value;
};

// [stmt.switch]: `init` is a statement or none; `condition` is the promoted integral or
// enumeration value (or a `CondDecl`). Its `Case` and `Default` labels are in `body`, outside any
// nested switch.
struct Switch {
  Child init;
  Child condition;
  Child body;
};

// [stmt.label]: a case label, its value converted to the condition's type (none in a template's
// definition while it is value-dependent), and the statement it labels, which is none at the end
// of a compound statement.
struct Case {
  ConstId value;
  Child stmt;
};
struct Default {
  Child stmt;
};
// An identifier label; labels have function scope ([stmt.label]/2).
struct Label {
  NameId name;
  Child stmt;
};
// [stmt.goto]
struct Goto {
  NameId label;
};

// A call's argument taken from its parameter's default argument ([dcl.fct.default]): the tree
// analysed at the declaration, converted to the parameter's type. Its nodes are positioned at the
// call, which is in another item.
struct DefaultArg {
  ExprInfo info;
  [[=sequenced]] Child arg;
  // Written token range in the declaration item, present for a dependent default.
  ItemId source{};
  u32 source_begin = 0;
  u32 source_end = 0;
  SeqId<u32> dependent_calls{};
};

// A source-line expression in a default argument. An early constant evaluation uses its
// lexical line. Evaluation at an actual call uses the enclosing source-line context.
struct SourceLine {
  ExprInfo info;
  u32 lexical_line;
};

// A source-location descriptor pointer in a default argument. Its value is bound at the call.
struct SourceLocation {
  ExprInfo info;
};

// A default expression that observes the invocation site, including through nested defaults.
// The declaration records the observations; use of the argument supplies the values.
struct DefaultSourceContext {
  ExprInfo info;
  [[=sequenced]] Child arg;
  bool observes_line = false;
  u32 line = 0;
  EntityId descriptor_type = EntityId::none;
  ConstId descriptor_address = ConstId::none;
};

// ---------------------------------------------------------------- declarations (item trees)

// One declarator of an item ([dcl.decl]): the ordinal of its record in `ItemSema::decls`, its
// initializer, and, for a variable with static storage duration whose initializer is a constant
// expression, the constant it is initialized with ([basic.start.static]); `ConstId::none` means
// zero-initialization when there is no initializer.
struct Declarator {
  u32 decl;
  Child init;
  ConstId value;
};

// The root of a declaration's item tree: its declarators in order.
struct DeclGroup {
  ChildList declarators;
};

// A block-scope variable: an index into `BodySema::locals` (§4.4), its initializer, and the
// destructor that ends it at scope exit, or none ([stmt.dcl], [class.dtor]). For an array it
// destroys each element, the last first.
struct LocalVar {
  u32 local;
  Child init;
  EntityId destructor;
};

// A non-static data member's initialization in a constructor ([class.base.init]): from its
// mem-initializer, its default member initializer, or default-initialized. The statements of a
// constructor's body come in declaration order before the compound statement.
struct MemberInit {
  u32 field;
  QualType type;  // the member's declared type
  Child init;
  // A variant member of the anonymous union `field` holds ([class.union.anon]): its index in
  // that union, which this initializes, with `type` its type; ~0u for `field` itself.
  u32 variant = ~0u;
  // With `field` ~0u: 1 for the virtual base of class `type`, 0 for the direct nonvirtual base.
  // A class can have both (#2511).
  u32 virtual_ = 0;
};

// A delegating constructor initializes the same complete object before its body ([class.base.init]).
struct DelegatingInit {
  Child call;
};

// A destructor's body ([class.dtor]): `body`, then on every way out of it the destruction of the
// members (`DestroyMember`s, in reverse declaration order). A virtual destructor's class's own
// usual deallocation function, selected as for `delete this` ([class.dtor]/16), is `deallocation`,
// which takes the size after the storage when `deallocation_sized`; none for the global one. The
// deleting destructor calls it.
struct Destructor {
  Child body;
  ChildList members;
  EntityId deallocation = EntityId::none;
  bool deallocation_sized = true;
};
struct DestroyMember {
  u32 field;
  QualType type;  // the member's declared type; an array's elements are destroyed last first
  EntityId destructor;
  u32 virtual_ = 0;  // with `field` ~0u, as for `MemberInit`
};

// The dynamic initialization of a namespace-scope variable ([basic.start.dynamic]), a statement
// of the unit's initialization function: `init`, the variable's initializer from its declaration
// (another item's tree, so its nodes take this node's position), initializes the object of
// `variable`, of type `type`. Its `destructor`, if any, is then registered to run at exit
// ([basic.start.term]) through `atexit` (`__cxa_atexit`) with `dso` (`__dso_handle`), the
// image's handle (Itanium C++ ABI §3.3.5). A variable with vague linkage, which other units may
// initialize too, has a `guard` (`EntityId::none` otherwise): the statement does nothing once its
// first byte is nonzero, and sets it after the initialization (Itanium C++ ABI §2.8).
struct StaticInit {
  EntityId variable;
  QualType type;
  Child init;
  EntityId destructor;
  EntityId atexit;
  EntityId dso;
  EntityId guard = EntityId::none;
};

// A block-scope variable with static storage duration ([stmt.dcl]/3): `BodySema::locals[local]`
// names its entity. `value` is the constant it is initialized with ([basic.start.static]);
// otherwise `init`, if any, initializes it the first time control passes here, once, under its
// guard, and then `destructor`, if any, is registered to run at exit ([basic.start.term]).
struct StaticVar {
  u32 local;
  Child init;
  ConstId value;
  EntityId destructor;
  bool usable_in_constant_expressions;  // control may pass the declaration ([expr.const])
};

struct Attribute {
  NameId scope;  // NameId of the attribute-namespace, or of "" for none
  NameId name;
  ChildList args;
};

// [expr.throw]: a rethrow has no operand. A class exception object's operand is its
// copy-initialization ([except.throw]/3), and `destructor` the destructor it potentially invokes
// (none when trivial). `staged` 1 marks a trivial one-field class built in a temporary and copied
// into the runtime's storage; otherwise the object is built in place.
struct Throw {
  ExprInfo info;
  [[=sequenced]] Child operand;
  EntityId exception_class = EntityId::none;
  EntityId destructor = EntityId::none;
  u32 staged = 0;
};

// [except.pre], [except.handle]: the protected block and its ordered handlers.
struct TryBlock {
  Child body;
  ChildList handlers;
  bool constructor_or_destructor = false;
};

enum class HandlerKind : u8 { typed, catch_all, invalid };

struct Handler {
  HandlerKind kind;
  QualType type;  // builtin void for a catch-all or invalid declaration
  u32 local;  // no local for catch (...) or an unnamed reference or scalar
  u32 exception_object;  // the adjusted exception object for a by-value class parameter, or ~0u
  Child parameter;  // a class parameter's initialization, including for an unnamed parameter
  Child body;
};

// Coroutines ([dcl.fct.def.coroutine], [expr.await], [expr.yield], [stmt.return.coroutine];
// docs/design/coroutines.md). An await-expression once its operand is an awaiter: `co_await`
// as written, the operand of a `co_yield` (`promise.yield_value(e)`), or the initial or final
// await of the replacement body.
enum class AwaitKind : u8 { plain, yield, initial, final_ };
// What `await_suspend` returns ([expr.await]/3): for `handle`, `parts[2]` already calls
// `.address()` on the returned `coroutine_handle<Z>`, so it is a `void*`.
enum class SuspendKind : u8 { void_, bool_, handle };
enum class AwaitPart : u8 { operand, ready, suspend, resume };
struct CoAwait {
  ExprInfo info;  // the await-resume expression's type and value category ([expr.await]/4)
  u32 awaiter;  // the hidden reference local bound to `e`, the awaiter ([expr.await]/3)
  AwaitKind kind;
  SuspendKind suspend;
  // By `AwaitPart`: `o` materialized as `e`; `e.await_ready()` contextually converted to bool;
  // `e.await_suspend(h)`; `e.await_resume()`.
  [[=sequenced]] ChildList parts;
};

// `co_return` ([stmt.return.coroutine]): `call` is `promise.return_value(e)` or
// `promise.return_void()`; `operand` is an operand of type void, evaluated first, or none.
struct CoReturn {
  Child operand;
  Child call;
};

// The parts of a coroutine's replacement body ([dcl.fct.def.coroutine]/5), by index.
enum class CoroutinePart : u8 {
  allocation,         // the allocation function's call (/9)
  deallocation,       // the deallocation function's call (/12)
  promise,            // the promise's LocalVar (/5)
  get_return_object,  // `promise.get_return_object()` (/7)
  conversion,         // the result object from the stored `get_return_object()`, or none (/7)
  initial,            // the initial await expression
  body,               // the function-body as written
  unhandled,          // `promise.unhandled_exception()`
  final_,             // the final await expression
  return_void,        // `promise.return_void()` for flowing off the end, or none ([stmt.return.coroutine]/3)
  // The result when the allocation returns null: T::get_return_object_on_allocation_failure(),
  // converted to the return type, or none when the promise does not declare it (/10).
  allocation_failure,
  count
};
// The function's body root when it is a coroutine: `copies` are the parameter copies' LocalVars
// in parameter order (/13); a LocalRef to a non-reference parameter in `parts` means its copy.
struct CoroutineBody {
  u32 promise;  // the promise's local
  ChildList copies;
  ChildList parts;  // by `CoroutinePart`; a missing part is none
};
// In a CoroutineBody's prologue: an lvalue naming the original parameter `local` (/9, /13).
struct CoroParam {
  ExprInfo info;
  u32 local;
};
// In a CoroutineBody's allocation and deallocation calls: the frame's size, a `std::size_t`
// prvalue, and its address, a `void*` prvalue. Lowering supplies both (/9, /12).
struct CoroFrameSize {
  ExprInfo info;
};
struct CoroFramePtr {
  ExprInfo info;
};

using BaseNodes = closed_list<Literal, DeclRef, Paren, Unary, Binary, OrderedBinary, Assign, Subscript, Call,
                          ImplicitConversion, ExprStmt, Return, Compound, If, LocalVar, Attribute, LocalRef,
                          Conditional, While, Do, For, Break, Continue, DeclStmt, Declarator, DeclGroup,
                          IfConsteval, StaticAssert, Member, InitList, ValueInit, DefaultInit, This,
                          MemberCall, Materialize, CtorCall, MemberInit, Destructor, DestroyMember, Dependent,
                          DepName, CondDecl, Switch, Case, Default, Label, Goto, BuiltinCall, Lambda, DefaultArg,
                          StaticInit, StaticVar, NewObject, DeleteObject, VirtualDelete, VariadicBuiltin, AssignmentCall,
                          NewArray, DeleteArray, DelegatingInit, VirtualMemberCall, Throw, TryBlock, Handler,
                          DefaultMemberInit, ExplicitDestroy, PeerRootInit, DynamicCastVoid, DynamicCastPointer,
                          DynamicCastReference,
                          TypeidStatic, TypeidDynamic, Asm,
                          ConstantProbe, ThreeWay, SourceLine, DefaultSourceContext, SourceLocation,
                          ImmediateVirtualCall, BitCast, AtomicCall, AsmMemoryBarrier, EnclosingLocal, CoAwait,
                          CoReturn, CoroutineBody, CoroParam, CoroFrameSize, CoroFramePtr, OpenMpFor,
                          OpenMpWorker, OpenMpParallel, OpenMpLoop, OpenMpBarrier, OpenMpTask, OpenMpTaskReductionBody, OpenMpTaskwait, OpenMpTaskgroup,
                          OpenMpWorkshare, OpenMpUnroll, OpenMpSingle,
                          OpenMpCritical, OpenMpMasked, OpenMpTaskFinalBody, OpenMpTaskyield, OpenMpLoopBounds,
                          OpenMpSections, OpenMpTaskloopControl, OpenMpTaskloopBody, OpenMpCollapsedLoop, OpenMpSimd,
                          OpenMpSimdData, OpenMpTeams, OpenMpParallelConditionBody, OpenMpTile, OpenMpStripe,
                          OpenMpFuse, OpenMpFuseLoop, OpenMpFlatten, OpenMpScope, OpenMpOrdered, OpenMpOrderedLoop>;

using Nodes = BaseNodes::append<ExpansionStmt, UnsequencedCall, ScalarAssign>;
static_assert(Nodes::size < max_node_kinds);

template <class T>
constexpr bool is_node_kind = Nodes::contains<T>;

// Every kind is checked: permitted members, trivially copyable, payload at most 32 bytes (§9.6),
// sequencing annotations where they belong (§3.7.4).
static_assert(std::ranges::all_of(Nodes::infos, check_node_kind));

}  // namespace ycxx::ast
