// The step machine of the L1 interpreter (optimization design §2.3; DECISIONS §4.6): abstract
// memory and one handler per op, gathered by `ir::eval_table`.
//
// Memory is abstract ([basic.memobj]): an object is a type and a run of cells, one per scalar
// leaf in declaration order (an array's elements in order). Each cell holds its lifetime state
// (before, alive, after: [basic.life]; the initializing store comes before `obj.begin`), what it
// holds (an indeterminate value, an erroneous one, or a value: [basic.indet]) and the value. A
// pointer is `(object, access path)` with provenance: it never becomes an integer, and arithmetic
// moves it only within its array. A pointer to a non-array object is treated as one to an array
// of one element ([expr.add]), with a flag for one past it.
//
// The machine is trampolined: calls push a frame on its own stack, never the C++ one. It stops
// whenever it needs something from outside (a callee's body, a global variable) or every
// `poll_interval` steps, and the driver (`evaluate`, interp.cppm) fetches it or polls for
// cancellation, then resumes it. It counts steps, one per node, and nested calls, against the
// limits of its `Config` ([implimits]). The same machine runs in `constant` mode, where
// [expr.const] holds, and in `runtime` mode, for whole programs.
//
// Bodies must pass `ir::verify`. Within that, nothing in a body crashes the machine: an operation
// the α slice does not evaluate yet, or a value of the wrong kind, is a failure with a reason.
export module ycxx.interp:machine;

import std;
import ycxx.ast;
import ycxx.fp;
import ycxx.ir;
import :reason;

export namespace ycxx::interp {

using ir::ConstId;
using ir::EntityId;
using ir::NodeId;
using ir::PathStep;
using ir::QualType;
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i64 = std::int64_t;

enum class Mode : u8 { constant, runtime };

struct EnumRange {
  ast::Bits128 minimum;
  ast::Bits128 maximum;
};

struct EnumLayout {
  QualType underlying;
  std::optional<EnumRange> range;  // present for a non-fixed enumeration
};

// The addressed fields of a flat record, in declaration order.
struct ConstantRecordField {
  QualType type;
  u64 offset;
  bool mutable_;
  u8 bit_width = 0;
};

struct ConstantRecordBase {
  EntityId entity = EntityId::none;
  QualType type;
  u64 offset;
  u64 size;
};

struct ConstantRecordLayout {
  u64 size;
  std::vector<ConstantRecordField> fields{};
  std::vector<ConstantRecordBase> bases{};  // nonvirtual direct bases, in declaration order
  bool dynamic = false;
  std::optional<ConstantRecordBase> primary_base{};
  bool flat_array_element = false;
  // [class.union.general] The C++ constant evaluator can form the other
  // members' addresses without adding cells to the initialized aggregate.
  std::vector<ConstantRecordField> inactive_union_members{};
};

struct VirtualTarget {
  EntityId function = EntityId::none;
  EntityId owner = EntityId::none;
  bool is_constexpr = false;
};

// The converted operands of the integer comparison returned by the evaluation entry.
struct FailedIntegerComparison {
  ir::Pred predicate;
  QualType type;
  ast::Bits128 left, right;
};

struct Config {
  Mode mode = Mode::constant;
  ast::Compatibility compatibility = ast::Compatibility::spec;
  u64 step_limit = u64{1} << 22;  // nodes executed
  u32 depth_limit = 512;          // nested calls ([implimits]: recursive constexpr calls)
  u32 poll_interval = 4096;       // steps between cancellation polls; 0: never
  std::function<std::optional<EnumLayout>(EntityId)> enum_layout{};
  std::function<std::optional<ConstantRecordLayout>(QualType)> record_layout{};
  std::function<std::optional<ConstantRecordLayout>(QualType)> local_scalar_array_layout{};
  std::function<std::optional<VirtualTarget>(EntityId, EntityId, EntityId, bool)> virtual_target{};
  EntityId constant_destructor = EntityId::none;
  std::optional<FailedIntegerComparison>* failed_integer_comparison = nullptr;
};

// An interpreter-only observation of a generated call in the constant-evaluation entry.
struct ByteCapture {
  NodeId site;
  std::optional<std::string> bytes{};
};

// An integer or enumeration is held normalized to its representation type: sign-extended from
// its width when signed, zero-extended otherwise, to 64 bits; a 128-bit integer has its high half
// in `hi`, which is 0 for every narrower type. A floating value is its encoding in its type's
// format as a 128-bit integer whose high half is `hi`: binary32 in the low 32 bits, x87's sign
// and exponent in the low 16 bits of `hi`, binary128's in the top 16.
enum class VKind : u8 { none, integer, null, object, function, floating };
struct Value {
  VKind kind = VKind::none;
  bool past = false;  // object: one past the end of a non-array object
  bool gcc_nested_end = false;  // an erased pointer cast at the end of a complete nested array
  u32 ref = 0;        // object: the object's index; function: the EntityId
  u64 bits = 0;       // integer: the value; object: the access path's id
  u64 hi = 0;         // integer: high bits; object: signed byte displacement beyond the access path

  constexpr Value() = default;
  constexpr Value(VKind kind, bool past = false, u32 ref = 0, u64 bits = 0, u64 hi = 0)
      : kind(kind), past(past), ref(ref), bits(bits), hi(hi) {}
  static constexpr Value integer(u64 bits) { return {VKind::integer, false, 0, bits}; }
  static constexpr Value wide(ast::Bits128 v) { return {VKind::integer, false, 0, v.lo, v.hi}; }
  static constexpr Value floating(u64 bits, u64 hi = 0) { return {VKind::floating, false, 0, bits, hi}; }
  static constexpr Value null() { return {VKind::null}; }
  static constexpr Value function(EntityId e) { return {VKind::function, false, std::to_underlying(e), 0}; }
  constexpr i64 displacement() const { return i64(hi); }
  constexpr bool operator==(const Value&) const = default;
};

// A namespace-scope variable, as the host answers for it (query-engine.md §B7: in the engine,
// `constant_value(V, ctx)` for one usable in constant expressions).
struct GlobalVar {
  QualType type{};                // as declared, cv included
  std::optional<ConstId> value;   // its value when constant-initialized; else zero
  bool usable = false;            // usable in constant expressions ([expr.const])
  std::optional<ConstantRecordLayout> record{};  // the record itself or the array's leaf element
  bool reference = false;         // a reference, `type` the pointer to its referee ([dcl.ref])
};

// A callee, as the host answers for it (in the engine, a fetch of `function_ir(F, ctx)`).
struct Callee {
  const ir::Function* body = nullptr;  // none: not defined ([expr.const]: before the evaluation)
  bool is_constexpr = false;           // a constexpr or consteval function ([dcl.constexpr])
  bool unsupported = false;            // defined, but its body has no L1 yet
  EntityId default_constructs = EntityId::none;  // owner of a supported implicit default constructor
  EntityId lifetime_class = EntityId::none;      // owner of a constructor or destructor
  std::span<const ast::Loc> locations{};  // optional debug side table for the evaluation's caller
};

// Where an evaluation was: the function and the node, innermost first. The caller maps each to a
// position through that function's `function_debug`.
struct Site {
  EntityId function{};
  NodeId node{};
  constexpr bool operator==(const Site&) const = default;
};

struct Failure {
  Reason reason = Reason::ill_formed;
  u64 arg = 0;  // the message's `{0}`
  std::vector<Site> stack;
  EntityId global = EntityId::none;  // the global whose missing value or declaration caused the failure
};

// A result, described without the machine's object numbers.
enum class Base : u8 { global, literal, local };
struct Result {
  enum class Kind : u8 { integer, null, address, function, floating, aggregate };
  Kind kind = Kind::integer;
  QualType type{};
  u64 bits = 0;              // integer, normalized to `type`; floating, its encoding
  u64 hi = 0;                // integer of 128 bits: the high half
  Base base = Base::local;   // address
  EntityId entity{};         // address of a global; function
  ConstId literal{};         // address within a string literal object
  std::vector<PathStep> path;
  bool past = false;
  i64 offset = 0;            // address: in bytes from the start of the object
  std::vector<Result> elements;  // aggregate: record fields or array elements in order
  bool gcc_nested_end = false;
  bool operator==(const Result&) const = default;
};

enum class Event : u8 { done, failed, need_body, need_global, poll };

struct Ops;

class Machine {
public:
  Machine(const ast::Interners& in, const ast::Target& target, Config config, ByteCapture* byte_capture = nullptr)
      : in_(&in), target_(&target), config_(std::move(config)), byte_capture_(byte_capture) {
    paths_.push_back({0, {}});
  }
  Machine(const Machine&) = delete;

  // Starts the evaluation of `entry`, named `name` in sites, with its parameters' values.
  // If the class result address is omitted, the machine supplies storage and describes its value.
  void start(const ir::Function& entry, EntityId name, std::span<const Value> args);
  // Runs until the evaluation ends or needs something; `need_*` names it in `wanted()`.
  Event run();
  EntityId wanted() const { return wanted_; }
  // Answer `need_body` and `need_global`.
  void give_body(EntityId e, Callee c) { bodies_[std::to_underlying(e)] = c; }
  void give_global(EntityId e, std::optional<GlobalVar> g);

  const Failure& failure() const { return failure_; }
  u64 steps() const { return steps_; }
  // Whether an `if consteval` took its consteval edge: the value holds only where the evaluation
  // is manifestly constant-evaluated ([expr.const]).
  bool observed_constant_context() const { return observed_constant_context_; }
  // After `done`: the entry's results, described.
  std::vector<Result> results() const;

private:
  friend struct Ops;

  enum class Flow : u8 { next, jumped, called, returned, suspend, stop };
  enum class Life : u8 { before, alive, after };
  // `constant`: a global's initial value, the ConstId in `v.bits`, decoded when first read.
  enum class Fill : u8 { indeterminate, erroneous, value, constant };
  enum class Origin : u8 { automatic, dynamic, global, literal };
  enum class Use : u8 { read, callee_read, write, callee_write, initialize, lifetime, gcc_member_receiver };
  enum class Kind : u8 { integer, pointer, array, function, floating, other };

  struct Cell {
    Life life = Life::before;
    Fill fill = Fill::indeterminate;
    Value v{};
  };
  struct RecordStorage {
    struct Field {
      ConstantRecordField layout;
      u32 cell;
      u32 ncells;
      const RecordStorage* nested = nullptr;  // record type, or the leaf record of an array
    };
    // A nonvirtual base subobject: its cells precede the members' ([class.base.init]/13).
    struct BaseField {
      ConstantRecordBase layout;
      u32 cell;
      u32 ncells;
      const RecordStorage* nested;
    };
    QualType type;
    u64 size;
    u32 ncells;
    std::vector<Field> fields;
    std::vector<BaseField> bases;
    bool dynamic;
    std::optional<ConstantRecordBase> primary_base;
    bool flat_array_element;
    std::vector<ConstantRecordField> inactive_union_members{};
    const ConstantRecordField* inactive_member(u64 index) const {
      if (index < fields.size() || index - fields.size() >= inactive_union_members.size()) return nullptr;
      return &inactive_union_members[index - fields.size()];
    }
  };
  struct Object {
    QualType type{};
    Origin origin = Origin::automatic;
    bool storage = true;    // false once deallocated
    bool outside = false;   // its lifetime began outside the evaluation
    bool switch_bypassed = false;  // the switch dispatch bypassed this local's vacuous declaration
    bool mutable_lifetimes_outside = false;  // [expr.const.init] constant destruction
    bool usable = true;     // readable in constant mode
    bool read_only = false; // a string literal object
    EntityId entity{};
    ConstId literal{};
    u32 cell0 = 0, ncells = 0;
    const RecordStorage* record = nullptr;  // owned by a layout cache
    const RecordStorage* array_record = nullptr;
    bool local_scalar_array_record = false;
    bool ordered_record_array = false;  // its flat elements' fields are initialized in order
    u32 initialized_subobjects = 0;  // scalar leaves completed in element and declaration order
    Life record_life = Life::before;        // distinct from the lifetimes of its subobjects
    Life primary_base_life = Life::before;
    bool dynamic_initialized = false;     // set only by a completed constructor
    bool unknown_reference = false;       // an opaque referent can alias another outside object

    bool local_record_array() const { return origin == Origin::automatic && ordered_record_array; }
    bool orders_subobject_initialization() const { return local_record_array() || local_scalar_array_record; }
  };
  struct StorageExtent {
    u64 cells;
    u64 bytes;
  };
  struct PathNode {
    u32 parent = 0;
    PathStep step{};
  };
  struct Shape {
    Kind kind = Kind::other;
    u32 width = 0;  // integer width or floating encoding width
    ast::FloatFormat format = ast::FloatFormat::none;  // floating
    bool is_signed = false;
    std::optional<ast::Builtin> integer_type;
    std::optional<EnumRange> enum_range;
    QualType inner{};  // pointee or element; none for std::nullptr_t
    bool is_nullptr = false;
    u64 bound = 0;     // array
    u64 leaves = 0;    // cells of an object of this type
    u64 size = 0;      // bytes ([basic.types.general]); 0 for a function type
    bool is_const = false;
    bool is_volatile = false;
  };
  struct Frame {
    const ir::Function* fn = nullptr;
    EntityId entity{};
    std::vector<Value> regs;
    u32 node = 0;
    std::optional<Value> initializing_dynamic_subobject{};
    std::optional<u32> cv_inactive_object{};  // complete receiver under construction or destruction
  };
  // A designated subobject: its object, its cells and its type.
  struct Place {
    u32 obj = 0;
    u32 cell0 = 0, ncells = 0;
    QualType type{};
    bool mutable_field = false;
    bool primary_base = false;
    const RecordStorage* record = nullptr;
  };
  // An unsequenced group ([intro.execution]): the accesses its operands made so far.
  struct Access {
    u32 obj, cell0, ncells, segment;
    bool write;
  };
  struct Group {
    std::size_t frame;
    u32 segment = 0;
    std::vector<Access> accesses;
  };

  // ------------------------------------------------------------ types

  const Shape& shape(QualType q);
  bool similar(QualType a, QualType b);
  std::optional<QualType> referee_of(QualType t) const;
  bool accessible_as(QualType object, QualType glvalue);

  // ------------------------------------------------------------ paths

  u32 child(u32 path, PathStep s);
  std::vector<PathStep> steps_of(u32 path) const;
  u32 extend(u32 path, std::span<const u64> words);

  // ------------------------------------------------------------ objects

  const RecordStorage* record_storage(QualType t, const ConstantRecordLayout* known = nullptr);
  const RecordStorage* local_scalar_array_storage(QualType type);
  std::optional<RecordStorage> build_record_storage(QualType type, const ConstantRecordLayout& layout);
  StorageExtent storage_extent(QualType t, const RecordStorage* array_record);
  bool can_allocate(u64 ncells) const;
  u32 make_object(QualType t, Origin o, const RecordStorage* record = nullptr,
                  const RecordStorage* array_record = nullptr);
  void fill_zero(const Object& object);
  void fill_zero(QualType t, u32 cell, const RecordStorage* record);
  bool fill_constant(QualType t, u32 cell, ConstId value, const RecordStorage* array_record = nullptr);
  bool fill_record_constant(const RecordStorage& record, u32 cell, ConstId value);
  struct InactiveVariant {
    const ConstantRecordField* field = nullptr;
    bool terminal = false;
  };
  std::optional<Place> resolve(const Value& p, std::span<const u64> extra, bool& past,
                               InactiveVariant* inactive = nullptr);
  Flow locate(const Value& p, std::span<const u64> extra, QualType t, Use use, bool volatile_, Place& out);
  bool pending_subobject(const Place& p) const;
  void set_lifetime(const Place& p, bool complete, Life life);
  // Begins the lifetimes of the leaves at `p` that a write just initialized ([basic.life]/1).
  void begin_initialized(const Place& p);
  Flow read_cell(QualType type, u32 cell, Value& out);
  bool copyable(QualType t);
  bool copyable(const Place& p);
  Flow copy_record(const Place& dst, const Place& src);
  Flow note_access(const Place& p, bool write);
  Flow constant(ConstId c, QualType type, Value& out);
  std::optional<u32> literal_object(ConstId s);
  Flow global_object(EntityId e, u32& out);
  Flow unknown_global_object(EntityId e, QualType type, u32& out, const ConstantRecordLayout* known = nullptr);
  Flow unknown_global_reference(EntityId e, QualType pointer, u32& out);
  Flow address(u32 obj, QualType pointee, i64 offset, Value& out);
  Flow address_from_path(u32 obj, QualType pointee, std::span<const u32> indices, i64 offset, Value& out);
  u64 complete_size(const Object& object);
  i64 offset_of(const Value& p);
  bool may_overlap(const Value& a, const Value& b);
  Result describe(const Value& v, QualType t);
  Flow capture_element(QualType t, u32 cell, Result& result, const RecordStorage* record);
  Flow capture_result(u32 object);
  Flow capture_bytes(const Value& length, const Value& data, QualType pointer_type);

  // The bytes an `ir::BuiltinFn` reads from the designated object and following array elements.
  struct Bytes {
    Value base;     // the array; the object itself when `single`
    QualType type;  // the element's
    u64 index = 0;  // of the first element
    u64 bound = 0;  // the array's elements; 1 when `single`
    bool single = false;
    u64 width = 1;
    u64 start = 0;   // first byte within the element
    std::vector<u64> strides{};  // leaf elements per element of each nested array
    const RecordStorage* record = nullptr;
    u64 remaining() const { return (bound - index) * width - start; }
  };
  Flow bytes_at(const Value& p, Bytes& out, bool allow_representation);
  static std::vector<u64> byte_element_path(const Bytes& view, u64 index);
  Flow read_byte(const Bytes& b, u64 i, u8& out);
  Flow read_scalar_byte(const Place& place, u64 offset, u8& out);
  Flow read_record_byte(const Value& base, std::vector<u64> path, const RecordStorage& record, u64 offset, u8& out);
  Value byte_pointer(const Bytes& b, u64 i);
  Flow find_byte(const Value& s, const Value& c, u64 n, Value& out);
  bool is_initialized_global_row_start(const Value& p);
  Flow compare_bytes(const Value& a, const Value& b, u64 n, bool distinct_row_operands, Value& out);

  // ------------------------------------------------------------ execution

  Flow fail(Reason r, u64 arg = 0, EntityId global = EntityId::none);
  Flow unsupported(NodeId n) { return fail(Reason::unsupported, std::to_underlying(frames_.back().fn->node(n).op)); }
  Value& reg(Frame& f, ir::ValueId v) { return f.regs[ir::raw(v)]; }
  Value operand(Frame& f, NodeId n, u32 i) { return f.regs[ir::raw(f.fn->operands_of(n)[i])]; }
  QualType type_of(Frame& f, ir::ValueId v) const { return f.fn->value(v).type.type; }
  QualType result_type(Frame& f, NodeId n) const { return type_of(f, *f.fn->results_of(n).begin()); }
  Flow set(Frame& f, NodeId n, Value v, u32 i = 0) {
    f.regs[ir::raw(f.fn->results_of(n)[i])] = v;
    return Flow::next;
  }
  Flow jump(Frame& f, NodeId n, u32 succ);
  Flow bind_parameter(Frame& f, ir::ValueId parameter, const Value& value);
  Flow enter(Frame& f, NodeId n, const ir::Function* body, EntityId callee, std::span<const ir::ValueId> args,
             std::optional<Value> adjusted_receiver, EntityId lifetime_class);

  // Integer helpers: `x` normalized to an integer type of `width` bits.
  static u64 norm(u64 x, u32 width, bool is_signed);
  static bool fits(i64 x, u32 width) { return width >= 64 || (x >= -(i64{1} << (width - 1)) && x < (i64{1} << (width - 1))); }
  static std::optional<i64> signed_offset(ast::Bits128 bits) {
    const i64 offset = i64(bits.lo);
    if (ast::bits_of(offset) != bits) return std::nullopt;
    return offset;
  }
  static bool fits_unsigned(u64 x, u32 width) { return width >= 64 || x < (u64{1} << width); }
  // An integer of shape `s` as 128 bits, sign- or zero-extended, and back, reduced modulo 2^width.
  static ast::Bits128 wide_of(const Value& v, const Shape& s) {
    if (s.width == 128) return {v.bits, v.hi};
    return {v.bits, s.is_signed && i64(v.bits) < 0 ? ~u64{0} : 0};
  }
  static Value of_wide(ast::Bits128 x, const Shape& s) {
    return s.width == 128 ? Value::wide(x) : Value::integer(norm(x.lo, s.width, s.is_signed));
  }
  Flow int_shape(Frame& f, QualType t, const Shape*& s);
  Flow arith(Frame& f, NodeId n);
  Flow arith128(Frame& f, NodeId n, const Shape& s);
  Flow divide(Frame& f, NodeId n);
  Flow divide128(Frame& f, NodeId n, const Shape& s);
  Flow shift(Frame& f, NodeId n);
  Flow compare_pointers(Frame& f, NodeId n, ir::Pred pred, const Value& a, const Value& b);

  // Floating-point helpers: the shape of a floating type, the operations and the conversions.
  Flow float_shape(QualType t, const Shape*& s);
  Flow float_arith(Frame& f, NodeId n);
  Flow float_compare(Frame& f, NodeId n);
  Flow float_convert(Frame& f, NodeId n);
  // Whether a floating shape's values are computed on the host's `float` or `double`, not in software.
  static bool computes(const Shape& s) { return ast::computes(s.format); }
  Flow soft_arith(Frame& f, NodeId n, const Shape& s, const Value& a, const Value& b);
  Flow soft_compare(Frame& f, NodeId n, const Shape& s, const Value& a, const Value& b);
  Flow soft_convert(Frame& f, NodeId n, const Shape& to, const Shape& from, const Value& a);
  Flow pointer_index(const Value& p, QualType elem, u32& base_path, i64& index, u64& bound, bool& single);

  const ast::Interners* in_;
  const ast::Target* target_;
  Config config_;
  ByteCapture* byte_capture_;

  std::vector<Frame> frames_;
  std::vector<Object> objects_;
  std::vector<Cell> cells_;
  std::vector<PathNode> paths_;
  std::map<std::pair<u32, u64>, u32> path_index_;
  std::map<u32, Shape> shapes_;
  std::map<u32, Callee> bodies_;
  std::map<u32, std::optional<GlobalVar>> global_info_;
  std::map<u32, u32> globals_;
  std::map<u32, std::optional<RecordStorage>> records_;
  std::vector<Group> groups_;
  std::map<u32, std::optional<RecordStorage>> local_scalar_array_records_;

  EntityId wanted_{};
  Event pending_ = Event::done;
  bool failed_ = false;
  bool observed_constant_context_ = false;
  Failure failure_;
  u64 steps_ = 0;
  u32 since_poll_ = 0;
  std::vector<Value> results_;
  std::vector<QualType> result_types_;
  std::optional<u32> entry_result_;
  std::optional<Result> record_result_;
};

}  // namespace ycxx::interp

namespace ycxx::interp {

using ir::Op;

// ------------------------------------------------------------------ types

const Machine::Shape& Machine::shape(QualType q) {
  QualType c = in_->canonical(q);
  u32 key = std::to_underlying(c);
  if (auto it = shapes_.find(key); it != shapes_.end()) return it->second;
  Shape s;
  const auto cv = std::to_underlying(ast::cv_of(c));
  s.is_const = (cv & std::to_underlying(ast::Cv::const_)) != 0;
  s.is_volatile = (cv & std::to_underlying(ast::Cv::volatile_)) != 0;
  auto b = ast::builtin_of(*in_, c);
  if (config_.enum_layout && in_->types.is<ast::TEnum>(c)) {
    if (auto layout = config_.enum_layout(in_->types.get<ast::TEnum>(c).entity)) {
      b = ast::builtin_of(*in_, layout->underlying);
      s.enum_range = layout->range;
    }
  }
  if (b) {
    if (ast::is_integral(*b) && ast::width_of(*target_, *b) <= 128) {
      s.kind = Kind::integer;
      s.integer_type = b;
      s.width = ast::width_of(*target_, *b);
      s.is_signed = ast::is_signed(*target_, *b);
      s.leaves = 1;
      s.size = (*target_)[*b].size;
    } else if (ast::is_floating(*b) && ast::native_values((*target_)[*b].format)) {
      s.kind = Kind::floating;
      s.format = (*target_)[*b].format;
      s.width = ast::fp_format(s.format).width();
      s.leaves = 1;
      s.size = (*target_)[*b].size;
    } else if (*b == ast::Builtin::nullptr_t) {
      s.kind = Kind::pointer;
      s.is_nullptr = true;
      s.leaves = 1;
      s.size = (*target_)[*b].size;
    }
  } else if (in_->types.is<ast::TPointer>(c)) {
    s.kind = Kind::pointer;
    s.inner = in_->types.get<ast::TPointer>(c).pointee;
    s.leaves = 1;
    s.size = target_->pointer_size;
  } else if (in_->types.is<ast::TArray>(c)) {
    auto a = in_->types.get<ast::TArray>(c);
    s.kind = Kind::array;
    s.inner = a.elem;
    s.bound = a.bound == ConstId::none ? 0 : in_->values.get<ast::VInt>(a.bound).bits.lo;
    // An array's elements carry its cv ([basic.type.qualifier]); `canonical` pushed it there.
    Shape e = shape(a.elem);
    s.is_const = e.is_const;
    s.is_volatile = e.is_volatile;
    s.leaves = e.leaves * s.bound;
    s.size = e.size * s.bound;
  } else if (in_->types.is<ast::TFunction>(c)) {
    s.kind = Kind::function;
  }
  return shapes_.emplace(key, s).first->second;
}

// Similar types ([conv.qual]): the same up to cv-qualification at every level.
bool Machine::similar(QualType a, QualType b) {
  QualType ca = ast::without_cv(in_->canonical(a)), cb = ast::without_cv(in_->canonical(b));
  if (ca == cb) return true;
  const Shape sa = shape(ca), sb = shape(cb);
  if (sa.kind != sb.kind) return false;
  if (sa.kind == Kind::pointer) return !sa.is_nullptr && !sb.is_nullptr && similar(sa.inner, sb.inner);
  if (sa.kind == Kind::array) return sa.bound == sb.bound && similar(sa.inner, sb.inner);
  return false;
}

std::optional<QualType> Machine::referee_of(QualType t) const {
  const QualType c = in_->canonical(t);
  if (in_->types.is<ast::TLRef>(c)) return in_->types.get<ast::TLRef>(c).referee;
  if (in_->types.is<ast::TRRef>(c)) return in_->types.get<ast::TRRef>(c).referee;
  return std::nullopt;
}

// [basic.lval]/11: an object is accessed through a glvalue of a similar type or, outside constant
// evaluation, of its signed or unsigned counterpart.
bool Machine::accessible_as(QualType object, QualType glvalue) {
  if (similar(object, glvalue)) return true;
  // A reference member's initialization stores its referent's address in the member's
  // pointer cell ([dcl.init.ref]).
  if (const auto referee = referee_of(glvalue)) {
    const Shape& pointer = shape(object);
    return pointer.kind == Kind::pointer && !pointer.is_nullptr && similar(pointer.inner, *referee);
  }
  if (config_.mode == Mode::constant) return false;
  auto a = ast::builtin_of(*in_, object), b = ast::builtin_of(*in_, glvalue);
  if (!a || !b || *a == ast::Builtin::bool_ || *b == ast::Builtin::bool_) return false;
  if (!ast::is_integral(*a) || !ast::is_integral(*b)) return false;
  auto integer = [](ast::Builtin x) { return ast::is_signed_integer(x) || ast::is_unsigned_integer(x); };
  if (!integer(*a) || !integer(*b)) return false;
  return ast::unsigned_counterpart(*a) == ast::unsigned_counterpart(*b);
}

// ------------------------------------------------------------------ paths

// Paths are interned in a trie: id 0 is the empty path, and each node is its parent plus a step.
u32 Machine::child(u32 path, PathStep s) {
  auto key = std::pair(path, ir::encode(s));
  if (auto it = path_index_.find(key); it != path_index_.end()) return it->second;
  u32 id = u32(paths_.size());
  paths_.push_back({path, s});
  path_index_.emplace(key, id);
  return id;
}

std::vector<PathStep> Machine::steps_of(u32 path) const {
  std::vector<PathStep> r;
  for (; path != 0; path = paths_[path].parent) r.push_back(paths_[path].step);
  std::ranges::reverse(r);
  return r;
}

// `path` followed by an immediate access path: its length, then its encoded steps.
u32 Machine::extend(u32 path, std::span<const u64> words) {
  for (u64 w : words) path = child(path, ir::decode_step(w));
  return path;
}

// ------------------------------------------------------------------ objects

const Machine::RecordStorage* Machine::record_storage(QualType t, const ConstantRecordLayout* known) {
  const QualType type = in_->canonical(t);
  if (!in_->types.is<ast::TClass>(type)) return nullptr;
  const u32 key = std::to_underlying(type);
  auto [it, inserted] = records_.try_emplace(key);
  auto& storage = it->second;
  if (storage) return &*storage;
  std::optional<ConstantRecordLayout> layout;
  if (!known && inserted && config_.record_layout) {
    layout = config_.record_layout(type);
    if (layout) known = &*layout;
  }
  if (!known) return nullptr;
  storage = build_record_storage(type, *known);
  return storage ? &*storage : nullptr;
}

const Machine::RecordStorage* Machine::local_scalar_array_storage(QualType t) {
  const QualType type = in_->canonical(t);
  auto [it, inserted] = local_scalar_array_records_.try_emplace(std::to_underlying(type));
  auto& storage = it->second;
  if (inserted && config_.local_scalar_array_layout)
    if (const auto layout = config_.local_scalar_array_layout(type))
      storage = build_record_storage(type, *layout);
  return storage ? &*storage : nullptr;
}

std::optional<Machine::RecordStorage> Machine::build_record_storage(QualType type,
                                                                   const ConstantRecordLayout& layout) {
  RecordStorage record{type, layout.size, 0, {}, {}, layout.dynamic, layout.primary_base, layout.flat_array_element};
  if (config_.mode == Mode::constant) record.inactive_union_members = layout.inactive_union_members;
  record.bases.reserve(layout.bases.size());
  for (const auto& base : layout.bases) {
    const auto* nested = record_storage(base.type);
    if (!nested || nested->ncells > std::numeric_limits<u32>::max() - record.ncells) return std::nullopt;
    record.bases.push_back({base, record.ncells, nested->ncells, nested});
    record.ncells += nested->ncells;
  }
  record.fields.reserve(layout.fields.size());
  for (const auto& field : layout.fields) {
    QualType leaf = field.type;
    while (shape(leaf).kind == Kind::array) leaf = shape(leaf).inner;
    const auto* nested = in_->types.is<ast::TClass>(in_->canonical(leaf)) ? record_storage(leaf) : nullptr;
    const u64 leaves = storage_extent(field.type, nested).cells;
    if ((leaves == 0 && !nested) || leaves > std::numeric_limits<u32>::max() - record.ncells) return std::nullopt;
    record.fields.push_back({field, record.ncells, u32(leaves), nested});
    record.ncells += u32(leaves);
  }
  return record;
}

// A stored record array needs its leaf layout only for this object. Its cell stride follows
// declaration order, while its byte stride includes target padding.
Machine::StorageExtent Machine::storage_extent(QualType t, const RecordStorage* array_record) {
  const Shape& s = shape(t);
  if (!array_record) return {s.leaves, s.size};
  if (similar(t, array_record->type)) return {array_record->ncells, array_record->size};
  if (s.kind != Kind::array) return {s.leaves, s.size};
  const auto e = storage_extent(s.inner, array_record);
  if (e.bytes == 0 || s.bound > std::numeric_limits<u32>::max() ||
      s.bound > u64(std::numeric_limits<i64>::max()) / e.bytes ||
      (e.cells != 0 && s.bound > std::numeric_limits<u32>::max() / e.cells))
    return {0, 0};
  return {e.cells * s.bound, e.bytes * s.bound};
}

bool Machine::can_allocate(u64 ncells) const {
  constexpr u64 max_cells = std::numeric_limits<u32>::max();
  return ncells <= max_cells && cells_.size() <= max_cells - ncells;
}

u32 Machine::make_object(QualType t, Origin o, const RecordStorage* record, const RecordStorage* array_record) {
  Object ob;
  ob.type = in_->canonical(t);
  ob.origin = o;
  ob.cell0 = u32(cells_.size());
  ob.ncells = record ? record->ncells : u32(storage_extent(ob.type, array_record).cells);
  ob.record = record;
  ob.array_record = array_record;
  cells_.resize(cells_.size() + ob.ncells);
  objects_.push_back(ob);
  return u32(objects_.size() - 1);
}

void Machine::fill_zero(const Object& object) {
  fill_zero(object.type, object.cell0, object.record ? object.record : object.array_record);
}

void Machine::fill_zero(QualType t, u32 cell, const RecordStorage* record) {
  const Shape s = shape(t);
  if (s.kind == Kind::array) {
    const u64 n = storage_extent(s.inner, record).cells;
    for (u64 i = 0; i < s.bound; ++i) fill_zero(s.inner, u32(cell + i * n), record);
    return;
  }
  if (record && similar(t, record->type)) {
    for (const auto& base : record->bases) fill_zero(base.layout.type, cell + base.cell, base.nested);
    for (const auto& field : record->fields) fill_zero(field.layout.type, cell + field.cell, field.nested);
    return;
  }
  cells_[cell].fill = Fill::value;
  cells_[cell].v = s.kind == Kind::pointer ? Value::null() : s.kind == Kind::floating ? Value::floating(0) : Value::integer(0);
}

// [dcl.init.aggr]: each aggregate supplies a value for every element. Leave pointer and
// other scalar constants to the usual lazy load, which can ask the host for another global.
bool Machine::fill_constant(QualType t, u32 cell, ConstId value, const RecordStorage* array_record) {
  const ast::Values& vs = in_->values;
  const Shape& s = shape(t);
  switch (s.kind) {
  case Kind::array: {
    if (!vs.is<ast::VAggregate>(value)) return false;
    auto aggregate = vs.get<ast::VAggregate>(value);
    auto elements = in_->seqs.elements(aggregate.elems);
    if (!similar(t, aggregate.type) || elements.size() != s.bound) return false;
    const u32 leaves = u32(storage_extent(s.inner, array_record).cells);
    for (ConstId element : elements) {
      if (!fill_constant(s.inner, cell, element, array_record)) return false;
      cell += leaves;
    }
    return true;
  }
  case Kind::integer:
    if (!vs.is<ast::VInt>(value) || ast::builtin_of(*in_, vs.get<ast::VInt>(value).type) != s.integer_type)
      return false;
    break;
  case Kind::floating:
    if (!vs.is<ast::VFloat>(value) || !similar(t, vs.get<ast::VFloat>(value).type)) return false;
    break;
  case Kind::pointer:
    if (!vs.is<ast::VNullptr>(value) && (s.is_nullptr || !vs.is<ast::VLvalue>(value))) return false;
    break;
  default:
    return array_record && similar(t, array_record->type) && fill_record_constant(*array_record, cell, value);
  }
  cells_[cell] = {Life::alive, Fill::constant, {VKind::none, false, 0, std::to_underlying(value)}};
  return true;
}

bool Machine::fill_record_constant(const RecordStorage& record, u32 cell, ConstId value) {
  const auto& values = in_->values;
  if (!values.is<ast::VAggregate>(value)) return false;
  const auto aggregate = values.get<ast::VAggregate>(value);
  const auto elements = in_->seqs.elements(aggregate.elems);
  const auto& fields = record.fields;
  const auto& bases = record.bases;
  // [dcl.init.aggr]/2: the bases' values, then the members'.
  if (!similar(record.type, aggregate.type) || elements.size() != bases.size() + fields.size()) return false;
  for (std::size_t i = 0; i < bases.size(); ++i)
    if (!fill_record_constant(*bases[i].nested, cell + bases[i].cell, elements[i])) return false;
  for (std::size_t i = 0; i < fields.size(); ++i)
    if (!fill_constant(fields[i].layout.type, cell + fields[i].cell, elements[bases.size() + i], fields[i].nested))
      return false;
  return true;
}

// The subobject `p` designates, followed by `extra`. `past` is set when it is one past the end
// of an object; then the place is the object it is past. None when the path does not fit the
// object's type or names an inactive variant. In the latter case the
// caller may obtain the declaration, never a place in the active storage.
std::optional<Machine::Place> Machine::resolve(const Value& p, std::span<const u64> extra, bool& past,
                                               InactiveVariant* inactive) {
  if (p.displacement() != 0) return std::nullopt;
  const Object& ob = objects_[p.ref];
  Place pl{p.ref, ob.cell0, ob.ncells, ob.type};
  pl.record = ob.record ? ob.record : ob.array_record;
  past = p.past;
  std::vector<PathStep> path = steps_of(u32(p.bits));
  for (u64 w : extra) path.push_back(ir::decode_step(w));
  for (std::size_t i = 0; i < path.size(); ++i) {
    if (past) return std::nullopt;  // a step below a past-the-end place
    // No constant evaluation reaches a virtual base: its class has no constexpr constructor
    // ([dcl.constexpr]/3).
    if (path[i].step == ir::Step::vbase) return std::nullopt;
    if (i == 0 && path[i].step == ir::Step::base && ob.record && ob.record->primary_base) {
      const auto& base = *ob.record->primary_base;
      if (path[i].index != std::to_underlying(base.entity) || path.size() != 1) return std::nullopt;
      pl.type = base.type;
      pl.ncells = 0;  // the supported primary base is fieldless
      pl.primary_base = true;
      pl.record = nullptr;
      continue;
    }
    const auto* record = pl.record;
    if (path[i].step == ir::Step::base && record && similar(pl.type, record->type)) {
      const auto base = std::ranges::find(record->bases, path[i].index,
                                          [](const auto& b) { return std::to_underlying(b.layout.entity); });
      if (base == record->bases.end()) return std::nullopt;
      pl.type = base->layout.type;
      pl.cell0 += base->cell;
      pl.ncells = base->ncells;
      pl.record = base->nested;
      continue;
    }
    // The layout describes the class independently of cv.
    if (path[i].step == ir::Step::field && record && similar(pl.type, record->type)) {
      const auto index = path[i].index;
      if (index >= record->fields.size()) {
        if (inactive) *inactive = {record->inactive_member(index), i + 1 == path.size()};
        return std::nullopt;
      }
      const auto& field = record->fields[index];
      pl.type = field.layout.type;
      pl.cell0 += field.cell;
      pl.ncells = field.ncells;
      pl.mutable_field = pl.mutable_field || field.layout.mutable_;
      pl.record = field.nested;
      continue;
    }
    const Shape& s = shape(pl.type);
    if (path[i].step != ir::Step::elem || s.kind != Kind::array) return std::nullopt;
    if (path[i].index > s.bound) return std::nullopt;
    const u64 n = storage_extent(s.inner, pl.record).cells;
    pl.type = s.inner;
    if (path[i].index == s.bound) {
      past = true;
      pl.ncells = 0;
      pl.cell0 = u32(pl.cell0 + s.bound * n);
      continue;
    }
    pl.cell0 = u32(pl.cell0 + path[i].index * n);
    pl.ncells = u32(n);
  }
  return pl;
}

// Checks an access of a `t` through pointer `p` (and `extra`): [basic.life], [basic.lval],
// [dcl.type.cv] and, in constant mode, [expr.const]. On success `out` is the place.
Machine::Flow Machine::locate(const Value& p, std::span<const u64> extra, QualType t, Use use, bool volatile_,
                              Place& out) {
  if (p.kind == VKind::null) return fail(Reason::null_access);
  if (p.kind != VKind::object) return fail(p.kind == VKind::function ? Reason::access_type : Reason::ill_formed);
  const Object& ob = objects_[p.ref];
  if (!ob.storage && use != Use::gcc_member_receiver) return fail(Reason::storage_ended);
  bool past = false;
  InactiveVariant inactive;
  auto pl = resolve(p, extra, past, &inactive);
  if (inactive.field && (use == Use::read || use == Use::callee_read))
    return fail(Reason::inactive_union_member);
  if (!pl) return fail(Reason::past_end_access);
  if (past) return fail(Reason::past_end_access);
  if (!accessible_as(pl->type, t)) return fail(Reason::access_type);
  out = *pl;
  if (use == Use::lifetime || use == Use::gcc_member_receiver) return Flow::next;
  // For ordered subobjects, only a store emitted by the initializer can
  // write before the leaf's lifetime begins. Other writes require a live object.
  const bool may_initialize = use == Use::initialize || (use == Use::write && !ob.orders_subobject_initialization());
  const Life record_life = pl->primary_base ? ob.primary_base_life : ob.record_life;
  if (pl->ncells == 0 && (record_life == Life::after || (!may_initialize && record_life == Life::before)))
    return fail(Reason::outside_lifetime);
  for (u32 c = pl->cell0; c < pl->cell0 + pl->ncells; ++c) {
    Life life = cells_[c].life;
    if (life == Life::after || (!may_initialize && life == Life::before)) return fail(Reason::outside_lifetime);
  }
  const Life life = pl->ncells == 0 ? record_life : cells_[pl->cell0].life;
  const bool writing = use == Use::write || use == Use::callee_write || use == Use::initialize;
  if (ob.mutable_lifetimes_outside && pl->mutable_field)
    return fail(writing ? Reason::modify_outside : Reason::not_usable);
  const bool initializing = may_initialize && life == Life::before;
  const bool constant = config_.mode == Mode::constant;
  if (constant && volatile_ && !initializing) return fail(Reason::volatile_access);
  const auto& object_type = shape(ob.type);
  // The complete object's cv applies between construction and destruction ([class.ctor], [class.dtor]).
  const bool cv_inactive = ob.record && (object_type.is_const || object_type.is_volatile) &&
      std::ranges::any_of(frames_, [object = pl->obj](const Frame& frame) { return frame.cv_inactive_object == object; });
  const bool subobject = p.bits != 0 || !extra.empty();
  const auto& place_type = shape(pl->type);
  const bool actual_volatile = (subobject && place_type.is_volatile) || (object_type.is_volatile && !cv_inactive);
  if (constant && !initializing && use != Use::callee_write && actual_volatile)
    return fail(Reason::volatile_object_access);
  if (writing) {
    if (ob.read_only) return fail(Reason::modify_const);
    const bool actual_const = (subobject && place_type.is_const) ||
                              (object_type.is_const && !cv_inactive && !pl->mutable_field);
    if (life == Life::alive && actual_const)
      return fail(Reason::modify_const);
    if (use == Use::callee_write && actual_volatile) return fail(Reason::volatile_object_access);
    if (constant && (ob.outside || (ob.switch_bypassed && config_.compatibility == ast::Compatibility::gcc)))
      return fail(Reason::modify_outside);
  } else if (constant && (!ob.usable || (ob.outside && pl->mutable_field))) {
    const EntityId global = !ob.usable && ob.origin == Origin::global ? ob.entity : EntityId::none;
    return fail(Reason::not_usable, 0, global);
  }
  return use == Use::callee_read || use == Use::callee_write ? Flow::next : note_access(*pl, writing);
}

bool Machine::pending_subobject(const Place& p) const {
  const Object& object = objects_[p.obj];
  return object.record_life == Life::before && p.ncells == 1 && !p.record &&
         p.cell0 - object.cell0 == object.initialized_subobjects && cells_[p.cell0].life == Life::before;
}

void Machine::set_lifetime(const Place& p, bool complete, Life life) {
  Object& ob = objects_[p.obj];
  if (complete && (ob.record || ob.array_record)) ob.record_life = life;
  if (p.primary_base || (complete && life == Life::after)) ob.primary_base_life = life;
  if ((complete || p.primary_base) && life == Life::after) ob.dynamic_initialized = false;
  for (u32 c = p.cell0; c < p.cell0 + p.ncells; ++c) cells_[c].life = life;
}

void Machine::begin_initialized(const Place& p) {
  // An object that orders its subobjects' initialization begins each with obj.begin instead.
  if (objects_[p.obj].orders_subobject_initialization()) return;
  for (u32 c = p.cell0; c < p.cell0 + p.ncells; ++c)
    if (cells_[c].life == Life::before) cells_[c].life = Life::alive;
}

Machine::Flow Machine::read_cell(QualType type, u32 cell, Value& out) {
  Cell& c = cells_[cell];
  switch (c.fill) {
  case Fill::constant:
    // Decoding an address can allocate another object's cells or request its declaration.
    if (Flow fl = constant(ConstId(u32(c.v.bits)), type, out); fl != Flow::next) return fl;
    cells_[cell].fill = Fill::value;
    cells_[cell].v = out;
    break;
  case Fill::indeterminate:
    return fail(Reason::read_indeterminate);
  case Fill::erroneous:
    // P2795: the erroneous value, zero on every target ycxx has ([basic.indet]).
    if (config_.mode == Mode::constant) return fail(Reason::read_erroneous);
    out = shape(type).kind == Kind::pointer    ? Value::null()
          : shape(type).kind == Kind::floating ? Value::floating(0)
                                               : Value::integer(0);
    break;
  case Fill::value:
    out = c.v;
    break;
  }
  return Flow::next;
}

// A record or an array of known bound: what a trivial copy copies as its cells.
bool Machine::copyable(QualType t) {
  const QualType c = in_->canonical(t);
  return in_->types.is<ast::TClass>(c) || (shape(c).kind == Kind::array && shape(c).bound != 0);
}

// A place whose cells are its whole value: scalar leaves, or records laid out without
// a dynamic part (whose dynamic type a cell copy would not carry).
bool Machine::copyable(const Place& p) {
  if (p.primary_base) return false;
  QualType leaf = p.type;
  while (shape(leaf).kind == Kind::array) leaf = shape(leaf).inner;
  if (!in_->types.is<ast::TClass>(in_->canonical(leaf))) return shape(leaf).leaves == 1;
  return p.record && similar(leaf, p.record->type) && !p.record->dynamic && !p.record->primary_base;
}

Machine::Flow Machine::copy_record(const Place& dst, const Place& src) {
  const Object& source = objects_[src.obj];
  auto contains_mutable = [&](this auto&& visit, const RecordStorage& record) -> bool {
    return std::ranges::any_of(record.fields, [&](const auto& field) {
      return field.layout.mutable_ || (field.nested && visit(*field.nested));
    }) || std::ranges::any_of(record.bases, [&](const auto& base) { return visit(*base.nested); });
  };
  if (config_.mode == Mode::constant && (source.outside || source.mutable_lifetimes_outside) &&
      src.record && contains_mutable(*src.record))
    return fail(Reason::not_usable);
  // The source and destination have the same type, so the same cells. Copy the scalar values
  // and their pointer provenance. The destination's lifetime is controlled by its caller's
  // obj.begin, or is already that of the enclosing object being initialized or assigned.
  for (u32 i = 0; i < src.ncells; ++i) {
    const Cell& from = cells_[src.cell0 + i];
    if (from.fill == Fill::indeterminate) return fail(Reason::read_indeterminate);
    if (from.fill == Fill::erroneous && config_.mode == Mode::constant) return fail(Reason::read_erroneous);
    Cell& to = cells_[dst.cell0 + i];
    to.fill = from.fill;
    to.v = from.v;
  }
  return Flow::next;
}

// Records an access in the frame's open unsequenced groups, and reports a conflict with another
// operand of one of them ([intro.execution]/10). A callee's accesses are indeterminately
// sequenced with the caller's, so they belong to no group of the caller.
Machine::Flow Machine::note_access(const Place& p, bool write) {
  std::size_t depth = frames_.size() - 1;
  for (Group& g : groups_) {
    if (g.frame != depth) continue;
    for (const Access& a : g.accesses) {
      if (a.segment == g.segment || a.obj != p.obj || !(write || a.write)) continue;
      if (a.cell0 < p.cell0 + p.ncells && p.cell0 < a.cell0 + a.ncells) return fail(Reason::unsequenced);
    }
    g.accesses.push_back({p.obj, p.cell0, p.ncells, g.segment, write});
  }
  return Flow::next;
}

// Each evaluation of a string literal may give a distinct object ([lex.string]/9), so each gets
// its own, and comparing two of them is unspecified.
std::optional<u32> Machine::literal_object(ConstId s) {
  if (!in_->values.is<ast::VString>(s)) return std::nullopt;
  auto str = in_->values.get<ast::VString>(s);
  const Shape a = shape(str.type);
  if (a.kind != Kind::array) return std::nullopt;
  const Shape e = shape(a.inner);
  if (e.kind != Kind::integer) return std::nullopt;
  auto units = in_->seqs.elements(str.units);
  if (units.size() != a.bound) return std::nullopt;
  u32 o = make_object(str.type, Origin::literal);
  objects_[o].read_only = true;
  objects_[o].outside = true;
  objects_[o].literal = s;
  for (u32 i = 0; i < units.size(); ++i) {
    Cell& c = cells_[objects_[o].cell0 + i];
    c = {Life::alive, Fill::value, Value::integer(norm(units[i], e.width, e.is_signed))};
  }
  return o;
}

// A constant as a value of type `type`: an integer, a null pointer, or an address: of a function,
// or of an object (a string literal object or a global variable), with its byte offset and
// subobject path when stored. A global's object may first need the host.
Machine::Flow Machine::constant(ConstId c, QualType type, Value& out) {
  const ast::Values& vs = in_->values;
  const Shape& s = shape(type);
  if (vs.is<ast::VInt>(c)) {
    if (s.kind != Kind::integer) return fail(Reason::ill_formed);
    // A value of any integer type, as 128 bits, is congruent to itself in every narrower type.
    out = of_wide(vs.get<ast::VInt>(c).bits, s);
    return Flow::next;
  }
  if (vs.is<ast::VFloat>(c)) {
    if (s.kind != Kind::floating) return fail(Reason::ill_formed);
    const auto bits = vs.get<ast::VFloat>(c).bits;
    out = Value::floating(bits.lo, bits.hi);
    return Flow::next;
  }
  if (vs.is<ast::VNullptr>(c)) {
    out = Value::null();
    return Flow::next;
  }
  if (!vs.is<ast::VLvalue>(c) || s.kind != Kind::pointer || s.is_nullptr) return fail(Reason::unsupported_constant);
  auto l = vs.get<ast::VLvalue>(c);
  auto indices = in_->seqs.elements(l.path);
  u32 o = 0;
  if (vs.is<ast::VString>(l.base)) {
    auto lit = literal_object(l.base);
    if (!lit) return fail(Reason::unsupported_constant);
    o = *lit;
  } else if (vs.is<ast::VEntity>(l.base)) {
    EntityId e = vs.get<ast::VEntity>(l.base).entity;
    if (shape(s.inner).kind == Kind::function) {
      if (l.offset != 0) return fail(Reason::unsupported_constant);
      out = Value::function(e);
      return Flow::next;
    }
    if (Flow fl = global_object(e, o); fl != Flow::next) return fl;
  } else {
    return fail(Reason::unsupported_constant);
  }
  if (!indices.empty() || ast::is_void(*in_, s.inner)) {
    const Flow flow = address_from_path(o, s.inner, indices, l.offset, out);
    if (flow == Flow::next) out.gcc_nested_end = l.gcc_nested_end;
    return flow;
  }
  return address(o, s.inner, l.offset, out);
}

// A path ending at an array's bound represents one past that array ([expr.add]). An offset
// one object size beyond a designated object gives the singleton's one-past position.
Machine::Flow Machine::address_from_path(u32 obj, QualType pointee, std::span<const u32> indices, i64 offset,
                                         Value& out) {
  Value pointer{VKind::object, false, obj, 0};
  for (u32 index : indices) pointer.bits = child(u32(pointer.bits), {ir::Step::elem, index});
  bool past = false;
  auto place = resolve(pointer, {}, past);
  if (!place || (!ast::is_void(*in_, pointee) && !similar(place->type, pointee)))
    return fail(Reason::unsupported_constant);
  const i64 start = offset_of(pointer);
  if (offset != start) {
    const Object& object = objects_[obj];
    const u64 size = indices.empty() ? complete_size(object) : storage_extent(place->type, object.array_record).bytes;
    const auto relative = signed_offset(ast::wide::sub(ast::bits_of(offset), ast::bits_of(start)));
    if (!relative) return fail(Reason::unsupported_constant);
    if (!past && *relative >= 0 && u64(*relative) == size) {
      pointer.past = true;
    } else if (config_.compatibility == ast::Compatibility::gcc) {
      pointer.hi = u64(*relative);
    } else {
      return fail(Reason::unsupported_constant);
    }
  }
  out = pointer;
  return Flow::next;
}

// A pointer to `pointee` at `offset` bytes into object `obj`: down through array elements until
// the type is `pointee`, or one past the end of the last such element or of the whole object.
Machine::Flow Machine::address(u32 obj, QualType pointee, i64 offset, Value& out) {
  const Object& object = objects_[obj];
  QualType cur = object.type;
  if (config_.compatibility == ast::Compatibility::gcc && similar(cur, pointee))
    return address_from_path(obj, pointee, {}, offset, out);
  u32 path = 0;
  if (offset < 0) return fail(Reason::unsupported_constant);
  u64 off = u64(offset);
  for (;;) {
    const Shape cs = shape(cur);
    if (similar(cur, pointee)) {
      if (off == 0) {
        out = Value{VKind::object, false, obj, path};
        return Flow::next;
      }
      if (path == 0 && off == complete_size(objects_[obj])) {
        out = Value{VKind::object, true, obj, path};
        return Flow::next;
      }
    }
    if (cs.kind != Kind::array) return fail(Reason::unsupported_constant);
    const u64 es = storage_extent(cs.inner, object.array_record).bytes;
    if (es == 0 || off / es > cs.bound) return fail(Reason::unsupported_constant);
    u64 index = off / es;
    off -= index * es;
    path = child(path, {ir::Step::elem, u32(index)});
    cur = cs.inner;
    if (index == cs.bound) {
      if (off != 0 || !similar(cur, pointee)) return fail(Reason::unsupported_constant);
      out = Value{VKind::object, false, obj, path};
      return Flow::next;
    }
  }
}

// The object of a namespace-scope variable, made on first use from what the host says of it. Its
// scalar values are decoded when first read: a value may be the address of another global.
Machine::Flow Machine::global_object(EntityId e, u32& out) {
  if (auto it = globals_.find(std::to_underlying(e)); it != globals_.end()) {
    out = it->second;
    return Flow::next;
  }
  auto info = global_info_.find(std::to_underlying(e));
  if (info == global_info_.end()) {
    wanted_ = e;
    pending_ = Event::need_global;
    return Flow::suspend;
  }
  if (!info->second) return fail(Reason::ill_formed, 0, e);
  const GlobalVar& g = *info->second;
  if (config_.mode == Mode::constant && !g.usable && !g.value && g.record &&
      in_->types.is<ast::TClass>(in_->canonical(g.type)))
    return unknown_global_object(e, g.type, out, &*g.record);  // an object the host describes opaquely
  if (config_.mode == Mode::constant && !g.usable && !g.record) {
    if (in_->types.is<ast::TClass>(in_->canonical(g.type))) return unknown_global_object(e, g.type, out);
    if (g.reference && in_->types.is<ast::TClass>(in_->canonical(shape(g.type).inner)))
      return unknown_global_reference(e, g.type, out);
  }
  const Shape s = shape(g.type);
  const RecordStorage* layout = nullptr;
  if (g.record) {
    QualType leaf = in_->canonical(g.type);
    while (shape(leaf).kind == Kind::array) leaf = shape(leaf).inner;
    layout = record_storage(leaf, &*g.record);
    if (!layout || !g.usable || !g.value) return fail(Reason::unsupported_constant);
  }
  const auto* record = s.kind == Kind::array ? nullptr : layout;
  const auto* array_record = s.kind == Kind::array ? layout : nullptr;
  const auto extent = storage_extent(g.type, array_record);
  const u64 leaves = record ? record->ncells : extent.cells;
  if (!can_allocate(leaves) || (leaves == 0 && !layout) ||
      (array_record && (extent.bytes == 0 || array_record->dynamic || array_record->primary_base)) ||
      (!g.record && g.value && s.kind != Kind::array && leaves != 1))
    return fail(Reason::unsupported_constant);
  u32 o = make_object(g.type, Origin::global, record, array_record);
  Object& ob = objects_[o];
  ob.entity = e;
  ob.outside = true;
  ob.usable = g.usable;
  if (record) {
    if (!fill_record_constant(*record, ob.cell0, *g.value)) return fail(Reason::unsupported_constant);
    ob.record_life = Life::alive;
  } else if (g.value && s.kind == Kind::array) {
    if (!fill_constant(ob.type, ob.cell0, *g.value, array_record)) return fail(Reason::unsupported_constant);
    if (array_record) ob.record_life = Life::alive;
  } else if (g.value) {
    cells_[ob.cell0] = {Life::alive, Fill::constant, {VKind::none, false, 0, std::to_underlying(*g.value)}};
  } else {
    for (u32 c = ob.cell0; c < ob.cell0 + ob.ncells; ++c) cells_[c].life = Life::alive;
    if (config_.mode == Mode::runtime || !g.usable)
      fill_zero(ob);  // static storage is zero-initialized ([basic.start.static])
  }
  globals_.emplace(std::to_underlying(e), o);
  out = o;
  return Flow::next;
}

// [expr.const]: a class object whose lifetime began outside the evaluation and that is not usable
// in constant expressions is one specific object, alive throughout the evaluation, whose dynamic
// type is constexpr-unknown. Its address and its non-virtual member functions can be used; an
// lvalue-to-rvalue conversion of any of its subobjects cannot (`Object::usable`), nor can a
// virtual call or a write (`Object::outside`).
Machine::Flow Machine::unknown_global_object(EntityId e, QualType type, u32& out, const ConstantRecordLayout* known) {
  const RecordStorage* record = record_storage(type, known);
  if (!record || !can_allocate(record->ncells)) return fail(Reason::unsupported_constant);
  const u32 o = make_object(type, Origin::global, record);
  Object& ob = objects_[o];
  ob.entity = e;
  ob.outside = true;
  ob.usable = false;
  for (u32 c = ob.cell0; c < ob.cell0 + ob.ncells; ++c) cells_[c].life = Life::alive;
  fill_zero(ob);
  ob.record_life = Life::alive;
  ob.primary_base_life = Life::alive;
  globals_.emplace(std::to_underlying(e), o);
  out = o;
  return Flow::next;
}

// [expr.const]: a reference not usable in constant expressions binds an unspecified object of its
// referenced type, alive throughout the evaluation, whose dynamic type is constexpr-unknown. The
// reference's own cell holds that object's address.
Machine::Flow Machine::unknown_global_reference(EntityId e, QualType pointer, u32& out) {
  const QualType referee = shape(pointer).inner;
  const RecordStorage* record = record_storage(referee);
  if (!record || !can_allocate(record->ncells + 1)) return fail(Reason::unsupported_constant);
  const u32 target = make_object(referee, Origin::global, record);
  {
    Object& ob = objects_[target];
    ob.outside = true;
    ob.usable = false;
    ob.unknown_reference = true;
    for (u32 c = ob.cell0; c < ob.cell0 + ob.ncells; ++c) cells_[c].life = Life::alive;
    fill_zero(ob);
    ob.record_life = Life::alive;
    ob.primary_base_life = Life::alive;
  }
  Value address_value;
  if (Flow fl = address(target, referee, 0, address_value); fl != Flow::next) return fl;
  const u32 o = make_object(pointer, Origin::global);
  Object& ob = objects_[o];
  ob.entity = e;
  ob.outside = true;
  cells_[ob.cell0] = {Life::alive, Fill::value, address_value};
  globals_.emplace(std::to_underlying(e), o);
  out = o;
  return Flow::next;
}

void Machine::give_global(EntityId e, std::optional<GlobalVar> g) {
  global_info_[std::to_underlying(e)] = std::move(g);
}

// ------------------------------------------------------------------ integers

u64 Machine::norm(u64 x, u32 width, bool is_signed) {
  if (width >= 64) return x;
  u64 mask = (u64{1} << width) - 1;
  x &= mask;
  if (is_signed && (x >> (width - 1)) & 1) x |= ~mask;
  return x;
}

Machine::Flow Machine::int_shape(Frame&, QualType t, const Shape*& s) {
  s = &shape(t);
  if (s->kind != Kind::integer) return fail(Reason::ill_formed);
  return Flow::next;
}

// add, sub, mul, neg, and, or, xor: computed modulo 2^64, then checked against the result type
// under `nsw`/`nuw` ([expr.pre]/4: a signed result outside its type's range is undefined).
// Checked addition and multiplication report signed overflow alongside the converted result.
Machine::Flow Machine::arith(Frame& f, NodeId n) {
  const ir::Node& nd = f.fn->node(n);
  const bool checked = nd.op == Op::sadd_overflow || nd.op == Op::smul_overflow;
  if (checked && config_.mode != Mode::constant) return unsupported(n);
  const Shape* s;
  if (Flow fl = int_shape(f, result_type(f, n), s); fl != Flow::next) return fl;
  Value a = operand(f, n, 0), b = nd.op == Op::neg ? Value::integer(0) : operand(f, n, 1);
  if (nd.op == Op::neg) std::swap(a, b);  // 0 - x
  if (a.kind != VKind::integer || b.kind != VKind::integer) return fail(Reason::ill_formed);
  if (s->width == 128) return arith128(f, n, *s);
  u64 x = a.bits, y = b.bits, r = 0;
  i64 sx = i64(x), sy = i64(y);
  bool sov = false, uov = false;  // signed and unsigned overflow of the exact result
  constexpr i64 max = std::numeric_limits<i64>::max(), min = std::numeric_limits<i64>::min();
  switch (nd.op) {
  case Op::add:
  case Op::sadd_overflow:
    r = x + y;
    sov = (sy > 0 && sx > max - sy) || (sy < 0 && sx < min - sy) || !fits(i64(r), s->width);
    uov = r < x || !fits_unsigned(r, s->width);
    break;
  case Op::sub:
  case Op::neg:
    r = x - y;
    sov = (sy < 0 && sx > max + sy) || (sy > 0 && sx < min + sy) || !fits(i64(r), s->width);
    uov = y > x;
    break;
  case Op::mul:
  case Op::smul_overflow:
    r = x * y;
    // The quotient test uses the wrapped product. Avoid dividing the signed minimum by -1.
    sov = (sx != 0 && ((sx == -1 && sy == min) || i64(r) / sx != sy)) || !fits(i64(r), s->width);
    uov = (x != 0 && r / x != y) || !fits_unsigned(r, s->width);
    break;
  case Op::and_: r = x & y; break;
  case Op::or_: r = x | y; break;
  case Op::xor_: r = x ^ y; break;
  default: return unsupported(n);
  }
  if ((nd.flags & ir::bit(ir::Flag::nsw)) && sov) return fail(Reason::signed_overflow);
  if ((nd.flags & ir::bit(ir::Flag::nuw)) && uov) return fail(Reason::unsigned_overflow);
  if (checked) set(f, n, Value::integer(sov), 1);
  return set(f, n, Value::integer(norm(r, s->width, s->is_signed)));
}

// arith for the 128-bit types: computed modulo 2^128, with the same overflow checks.
Machine::Flow Machine::arith128(Frame& f, NodeId n, const Shape& s) {
  using namespace ast::wide;
  const ir::Node& nd = f.fn->node(n);
  ast::Bits128 x = wide_of(operand(f, n, 0), s), y = nd.op == Op::neg ? ast::Bits128{} : wide_of(operand(f, n, 1), s), r;
  if (nd.op == Op::neg) std::swap(x, y);  // 0 - x
  bool nx = ast::is_negative(x), ny = ast::is_negative(y);
  bool sov = false, uov = false;  // signed and unsigned overflow of the exact result
  switch (nd.op) {
  case Op::add:
    r = add(x, y);
    sov = nx == ny && ast::is_negative(r) != nx;
    uov = ult(r, x);
    break;
  case Op::sub:
  case Op::neg:
    r = sub(x, y);
    sov = nx != ny && ast::is_negative(r) != nx;
    uov = ult(x, y);
    break;
  case Op::mul: {
    r = mul(x, y);
    uov = !is_zero(x) && udivrem(r, x).quot != y;
    // The product of the magnitudes, which must fit 2^127 - 1, or 2^127 when negative.
    ast::Bits128 mx = nx ? neg(x) : x, my = ny ? neg(y) : y, m = mul(mx, my);
    bool wraps = !is_zero(mx) && udivrem(m, mx).quot != my;
    ast::Bits128 limit{~u64{0}, ~u64{0} >> 1};
    if (nx != ny && !is_zero(m)) limit = add(limit, {1, 0});
    sov = wraps || ult(limit, m);
    break;
  }
  case Op::and_: r = bit_and(x, y); break;
  case Op::or_: r = bit_or(x, y); break;
  case Op::xor_: r = bit_xor(x, y); break;
  default: return unsupported(n);
  }
  if ((nd.flags & ir::bit(ir::Flag::nsw)) && sov) return fail(Reason::signed_overflow);
  if ((nd.flags & ir::bit(ir::Flag::nuw)) && uov) return fail(Reason::unsigned_overflow);
  return set(f, n, of_wide(r, s));
}

// [expr.mul]/4: division by zero is undefined, and so is a quotient that is not representable
// (then `a % b` is undefined too).
Machine::Flow Machine::divide(Frame& f, NodeId n) {
  const ir::Node& nd = f.fn->node(n);
  const Shape* s;
  if (Flow fl = int_shape(f, result_type(f, n), s); fl != Flow::next) return fl;
  Value a = operand(f, n, 0), b = operand(f, n, 1);
  if (a.kind != VKind::integer || b.kind != VKind::integer) return fail(Reason::ill_formed);
  if (s->width == 128) return divide128(f, n, *s);
  if (b.bits == 0) return fail(Reason::division_by_zero);
  u64 r = 0;
  bool is_signed = nd.op == Op::sdiv || nd.op == Op::srem;
  if (is_signed) {
    i64 x = i64(a.bits), y = i64(b.bits);
    if (x == std::numeric_limits<i64>::min() && y == -1) return fail(Reason::quotient_overflow);
    if (!fits(x / y, s->width)) return fail(Reason::quotient_overflow);
    r = u64(nd.op == Op::sdiv ? x / y : x % y);
    if (nd.op == Op::sdiv && (nd.flags & ir::bit(ir::Flag::exact)) && x % y) return fail(Reason::inexact);
  } else {
    u64 x = norm(a.bits, s->width, false), y = norm(b.bits, s->width, false);
    r = nd.op == Op::udiv ? x / y : x % y;
    if (nd.op == Op::udiv && (nd.flags & ir::bit(ir::Flag::exact)) && x % y) return fail(Reason::inexact);
  }
  return set(f, n, Value::integer(norm(r, s->width, s->is_signed)));
}

Machine::Flow Machine::divide128(Frame& f, NodeId n, const Shape& s) {
  using namespace ast::wide;
  const ir::Node& nd = f.fn->node(n);
  ast::Bits128 x = wide_of(operand(f, n, 0), s), y = wide_of(operand(f, n, 1), s);
  if (is_zero(y)) return fail(Reason::division_by_zero);
  bool is_signed = nd.op == Op::sdiv || nd.op == Op::srem;
  constexpr ast::Bits128 min{0, u64{1} << 63}, minus_one{~u64{0}, ~u64{0}};
  if (is_signed && s.is_signed && x == min && y == minus_one) return fail(Reason::quotient_overflow);
  QuotRem qr = is_signed ? sdivrem(x, y) : udivrem(x, y);
  bool quotient = nd.op == Op::sdiv || nd.op == Op::udiv;
  if (quotient && (nd.flags & ir::bit(ir::Flag::exact)) && !is_zero(qr.rem)) return fail(Reason::inexact);
  return set(f, n, of_wide(quotient ? qr.quot : qr.rem, s));
}

// The count is checked in its original type. A left shift wraps unless its
// flags impose stronger conditions. Arithmetic right shift rounds down.
Machine::Flow Machine::shift(Frame& f, NodeId n) {
  const ir::Node& nd = f.fn->node(n);
  const Shape* s;
  const Shape* cs;
  if (Flow fl = int_shape(f, result_type(f, n), s); fl != Flow::next) return fl;
  if (Flow fl = int_shape(f, type_of(f, f.fn->operands_of(n)[1]), cs); fl != Flow::next) return fl;
  Value a = operand(f, n, 0), b = operand(f, n, 1);
  if (a.kind != VKind::integer || b.kind != VKind::integer) return fail(Reason::ill_formed);
  ast::Bits128 count = wide_of(b, *cs);
  if ((cs->is_signed && ast::is_negative(count)) || count.hi != 0 || count.lo >= s->width)
    return fail(Reason::shift_count, count.lo);
  if (nd.flags & ir::bit(ir::Flag::nonnegative_lhs)) {
    const bool negative = s->width == 128 ? i64(a.hi) < 0 : i64(norm(a.bits, s->width, true)) < 0;
    if (negative) return fail(Reason::negative_left_shift);
  }
  u32 k = u32(count.lo);
  if (s->width == 128) {
    using namespace ast::wide;
    ast::Bits128 x = wide_of(a, *s), r;
    switch (nd.op) {
    case Op::shl:
      r = shl(x, k);
      if ((nd.flags & ir::bit(ir::Flag::nsw)) && ashr(r, k) != x) return fail(Reason::signed_overflow);
      if ((nd.flags & ir::bit(ir::Flag::nuw)) && lshr(r, k) != x) return fail(Reason::unsigned_overflow);
      break;
    case Op::lshr: r = lshr(x, k); break;
    case Op::ashr: r = ashr(x, k); break;
    default: return unsupported(n);
    }
    if ((nd.flags & ir::bit(ir::Flag::exact)) && k && !is_zero(x) && countr_zero(x) < k) return fail(Reason::inexact);
    return set(f, n, of_wide(r, *s));
  }
  u64 r = 0;
  switch (nd.op) {
  case Op::shl:
    r = norm(a.bits << k, s->width, s->is_signed);
    if ((nd.flags & ir::bit(ir::Flag::nsw)) && (i64(r) >> k) != i64(a.bits)) return fail(Reason::signed_overflow);
    if ((nd.flags & ir::bit(ir::Flag::nuw)) && (norm(r, s->width, false) >> k) != norm(a.bits, s->width, false))
      return fail(Reason::unsigned_overflow);
    break;
  case Op::lshr:
    r = norm(a.bits, s->width, false) >> k;
    break;
  case Op::ashr:
    r = u64(i64(norm(a.bits, s->width, true)) >> k);
    break;
  default: return unsupported(n);
  }
  if ((nd.flags & ir::bit(ir::Flag::exact)) && k && (norm(a.bits, s->width, false) & ((u64{1} << k) - 1)))
    return fail(Reason::inexact);
  return set(f, n, Value::integer(norm(r, s->width, s->is_signed)));
}

// ------------------------------------------------------------------ floating point

// Values are computed in the type's own format, binary32 as `float` and binary64 as `double`, with
// the host's IEEE arithmetic in its default mode: round to nearest, ties to even. [expr.pre]/6
// would allow greater precision; ycxx computes as the target's code does, so both agree.
template <class T>
using FloatBits = std::conditional_t<sizeof(T) == 4, u32, u64>;
template <class T>
T decode(u64 bits) { return std::bit_cast<T>(static_cast<FloatBits<T>>(bits)); }
template <class T>
u64 encode(T x) { return std::bit_cast<FloatBits<T>>(x); }
// `x` truncated to an integer of `width` bits ([conv.fpint]); none when that does not fit.
template <class T>
std::optional<u64> truncate(T x, u32 width, bool is_signed) {
  if (!std::isfinite(x)) return std::nullopt;
  T t = std::trunc(x);
  // 2^(width - 1) and 2^width are exact in both formats.
  T top = std::ldexp(T(1), int(is_signed ? width - 1 : width));
  if (is_signed ? (t < -top || t >= top) : (t <= T(-1) || t >= top)) return std::nullopt;
  return is_signed ? u64(std::int64_t(t)) : u64(t);
}

// A 128-bit integer rounded to nearest, ties to even ([conv.fpint]/2): its top 64 bits, with
// a sticky bit for any below them, round as the whole value does.
template <class T>
T from_wide(ast::Bits128 v, bool is_signed) {
  bool negative = is_signed && ast::is_negative(v);
  ast::Bits128 m = negative ? ast::wide::neg(v) : v;
  T r;
  if (m.hi == 0) {
    r = static_cast<T>(m.lo);
  } else {
    u32 drop = ast::wide::bit_width(m) - 64;  // 1 to 64
    u64 top = ast::wide::lshr(m, drop).lo;
    u64 below = drop == 64 ? m.lo : m.lo & ((u64{1} << drop) - 1);
    r = std::ldexp(static_cast<T>(top | u64(below != 0)), int(drop));
  }
  return negative ? -r : r;
}
// `x` truncated to a 128-bit integer ([conv.fpint]/1); none when that does not fit.
template <class T>
std::optional<ast::Bits128> truncate_wide(T x, bool is_signed) {
  if (!std::isfinite(x)) return std::nullopt;
  T t = std::trunc(x);
  T top = std::ldexp(T(1), is_signed ? 127 : 128);
  if (is_signed ? (t < -top || t >= top) : (t <= T(-1) || t >= top)) return std::nullopt;
  T a = std::fabs(t);
  // Both halves are exact: scaling by a power of two, and the bits of `a` below 2^64.
  u64 hi = static_cast<u64>(std::ldexp(a, -64));
  u64 lo = static_cast<u64>(a - std::ldexp(static_cast<T>(hi), 64));
  ast::Bits128 m{lo, hi};
  return t < 0 ? ast::wide::neg(m) : m;
}

// Values of the formats ycxx holds in software (ycxx.fp): x87 extended and binary128, as the
// 128-bit integer of their encoding.
fp::Bits soft(const Value& v) { return {v.bits, v.hi}; }
Value soft(fp::Bits b) { return Value::floating(b.lo, b.hi); }

Machine::Flow Machine::float_shape(QualType t, const Shape*& s) {
  s = &shape(t);
  if (s->kind != Kind::floating) return fail(Reason::ill_formed);
  return Flow::next;
}

// fadd, fsub, fmul, fdiv, fneg, fabs. In constant mode ([expr.const], [expr.pre]/4), a division by zero
// ([expr.mul]/4) and a newly generated NaN are not constant. GCC mode also rejects overflow
// from finite operands and permits propagation of a NaN operand. A change of sign on a NaN
// is constant in every mode. Runtime operations use IEEE semantics.
Machine::Flow Machine::float_arith(Frame& f, NodeId n) {
  const ir::Node& nd = f.fn->node(n);
  const Shape* s;
  if (Flow fl = float_shape(result_type(f, n), s); fl != Flow::next) return fl;
  Value a = operand(f, n, 0), b = nd.op == Op::fneg || nd.op == Op::fabs ? a : operand(f, n, 1);
  if (a.kind != VKind::floating || b.kind != VKind::floating) return fail(Reason::ill_formed);
  if (!computes(*s)) return soft_arith(f, n, *s, a, b);
  auto compute = [&](auto x, auto y) -> Flow {
    using T = decltype(x);
    T r{};
    switch (nd.op) {
    case Op::fadd: r = x + y; break;
    case Op::fsub: r = x - y; break;
    case Op::fmul: r = x * y; break;
    case Op::fdiv:
      if (config_.mode == Mode::constant && y == T(0)) return fail(Reason::division_by_zero);
      r = x / y;
      break;
    case Op::fneg: r = -x; break;
    case Op::fabs: r = std::fabs(x); break;
    default: return unsupported(n);
    }
    if (config_.mode == Mode::constant && nd.op != Op::fneg && nd.op != Op::fabs) {
      const bool gcc = config_.compatibility == ast::Compatibility::gcc;
      if (std::isnan(r) && !(gcc && (std::isnan(x) || std::isnan(y)))) return fail(Reason::float_nan);
      if (gcc && std::isinf(r) && std::isfinite(x) && std::isfinite(y)) return fail(Reason::float_overflow);
    }
    return set(f, n, Value::floating(encode(r)));
  };
  if (s->width == 32) return compute(decode<float>(a.bits), decode<float>(b.bits));
  return compute(decode<double>(a.bits), decode<double>(b.bits));
}

// [expr.rel], [expr.eq]: IEEE's comparisons; a NaN is unordered, so only `!=` holds for it.
Machine::Flow Machine::float_compare(Frame& f, NodeId n) {
  const Shape* s;
  if (Flow fl = float_shape(type_of(f, f.fn->operands_of(n)[0]), s); fl != Flow::next) return fl;
  Value a = operand(f, n, 0), b = operand(f, n, 1);
  if (a.kind != VKind::floating || b.kind != VKind::floating) return fail(Reason::ill_formed);
  if (!computes(*s)) return soft_compare(f, n, *s, a, b);
  auto compare = [&](auto x, auto y) -> Flow {
    bool r;
    switch (ir::Pred(f.fn->imms_of(n)[0])) {
      using enum ir::Pred;
    case eq: r = x == y; break;
    case ne: r = x != y; break;
    case lt: r = x < y; break;
    case le: r = x <= y; break;
    case gt: r = x > y; break;
    case ge: r = x >= y; break;
    default: return fail(Reason::ill_formed);
    }
    return set(f, n, Value::integer(r));
  };
  if (s->width == 32) return compare(decode<float>(a.bits), decode<float>(b.bits));
  return compare(decode<double>(a.bits), decode<double>(b.bits));
}

// fconv ([conv.double], [conv.fpprom]: rounded to nearest; beyond the range, an infinity, as in
// Clang), f2i ([conv.fpint]: truncated; a value the integer type cannot hold is undefined), i2f
// ([conv.fpint]: rounded to nearest).
Machine::Flow Machine::float_convert(Frame& f, NodeId n) {
  const ir::Node& nd = f.fn->node(n);
  const Shape& to = shape(result_type(f, n));
  const Shape& from = shape(type_of(f, f.fn->operands_of(n)[0]));
  Value a = operand(f, n, 0);
  if ((to.kind == Kind::floating && !computes(to)) || (from.kind == Kind::floating && !computes(from)))
    return soft_convert(f, n, to, from, a);
  switch (nd.op) {
  case Op::fconv: {
    if (to.kind != Kind::floating || from.kind != Kind::floating || a.kind != VKind::floating) return fail(Reason::ill_formed);
    if (from.width == to.width) return set(f, n, a);
    if (to.width == 32) return set(f, n, Value::floating(encode(static_cast<float>(decode<double>(a.bits)))));
    return set(f, n, Value::floating(encode(static_cast<double>(decode<float>(a.bits)))));
  }
  case Op::f2i: {
    if (to.kind != Kind::integer || from.kind != Kind::floating || a.kind != VKind::floating) return fail(Reason::ill_formed);
    if (to.width == 128) {
      auto r = from.width == 32 ? truncate_wide(decode<float>(a.bits), to.is_signed)
                                : truncate_wide(decode<double>(a.bits), to.is_signed);
      if (!r) return fail(Reason::float_to_integer);
      return set(f, n, Value::wide(*r));
    }
    auto r = from.width == 32 ? truncate(decode<float>(a.bits), to.width, to.is_signed)
                              : truncate(decode<double>(a.bits), to.width, to.is_signed);
    if (!r) return fail(Reason::float_to_integer);
    return set(f, n, Value::integer(norm(*r, to.width, to.is_signed)));
  }
  case Op::i2f: {
    if (to.kind != Kind::floating || from.kind != Kind::integer || a.kind != VKind::integer) return fail(Reason::ill_formed);
    bool s = from.is_signed;
    if (from.width == 128) {
      ast::Bits128 v = wide_of(a, from);
      // Rounding the largest values up to 2^128 overflows `float` to an infinity, as in Clang and GCC.
      if (to.width == 32) return set(f, n, Value::floating(encode(from_wide<float>(v, s))));
      return set(f, n, Value::floating(encode(from_wide<double>(v, s))));
    }
    if (to.width == 32) return set(f, n, Value::floating(encode(s ? static_cast<float>(i64(a.bits)) : static_cast<float>(a.bits))));
    return set(f, n, Value::floating(encode(s ? static_cast<double>(i64(a.bits)) : static_cast<double>(a.bits))));
  }
  default: return unsupported(n);
  }
}

// fadd, fsub, fmul, fdiv, fneg and fabs of a value held in software, with float_arith's rules.
Machine::Flow Machine::soft_arith(Frame& f, NodeId n, const Shape& s, const Value& a, const Value& b) {
  const Op op = f.fn->node(n).op;
  const fp::Format format = ast::fp_format(s.format);
  const fp::Bits x = soft(a), y = soft(b);
  if (op == Op::fneg) return set(f, n, soft(fp::negate(format, x)));
  if (op == Op::fabs) return set(f, n, soft(fp::abs(format, x)));
  const fp::Class cx = fp::classify(format, x), cy = fp::classify(format, y);
  if (config_.mode == Mode::constant && op == Op::fdiv && cy == fp::Class::zero) return fail(Reason::division_by_zero);
  fp::Result r;
  switch (op) {
  case Op::fadd: r = fp::add(format, x, y); break;
  case Op::fsub: r = fp::subtract(format, x, y); break;
  case Op::fmul: r = fp::multiply(format, x, y); break;
  case Op::fdiv: r = fp::divide(format, x, y); break;
  default: return unsupported(n);
  }
  if (config_.mode == Mode::constant) {
    const bool gcc = config_.compatibility == ast::Compatibility::gcc;
    if (fp::is_nan(fp::classify(format, r.bits)) && !(gcc && (fp::is_nan(cx) || fp::is_nan(cy))))
      return fail(Reason::float_nan);
    // GCC folds to the first NaN operand, quieted, a signaling second one included.
    if (gcc && (fp::is_nan(cx) || fp::is_nan(cy))) r.bits = fp::quiet(format, fp::is_nan(cx) ? x : y);
    if (gcc && r.flags.overflow) return fail(Reason::float_overflow);
  }
  return set(f, n, soft(r.bits));
}

// [expr.rel], [expr.eq] for a value held in software: x87's invalid encodings are NaNs.
Machine::Flow Machine::soft_compare(Frame& f, NodeId n, const Shape& s, const Value& a, const Value& b) {
  const std::partial_ordering order = fp::compare(ast::fp_format(s.format), soft(a), soft(b));
  bool r;
  switch (ir::Pred(f.fn->imms_of(n)[0])) {
    using enum ir::Pred;
  case eq: r = order == 0; break;
  case ne: r = order != 0; break;
  case lt: r = order < 0; break;
  case le: r = order <= 0; break;
  case gt: r = order > 0; break;
  case ge: r = order >= 0; break;
  default: return fail(Reason::ill_formed);
  }
  return set(f, n, Value::integer(r));
}

// The conversions to and from a value held in software, with float_convert's rules: rounded to
// nearest to a floating type, and from an integer of any width; truncated to an integer of any
// width.
Machine::Flow Machine::soft_convert(Frame& f, NodeId n, const Shape& to, const Shape& from, const Value& a) {
  switch (f.fn->node(n).op) {
  case Op::fconv:
    if (to.kind != Kind::floating || from.kind != Kind::floating || a.kind != VKind::floating) return fail(Reason::ill_formed);
    return set(f, n, soft(fp::convert(ast::fp_format(to.format), ast::fp_format(from.format), soft(a)).bits));
  case Op::f2i: {
    if (to.kind != Kind::integer || from.kind != Kind::floating || a.kind != VKind::floating) return fail(Reason::ill_formed);
    const auto r = fp::to_integer(ast::fp_format(from.format), soft(a), to.width, to.is_signed);
    if (!r) return fail(Reason::float_to_integer);
    return set(f, n, of_wide(ast::bits_of(*r), to));
  }
  case Op::i2f:
    if (to.kind != Kind::floating || from.kind != Kind::integer || a.kind != VKind::integer) return fail(Reason::ill_formed);
    return set(f, n, soft(fp::from_integer(ast::fp_format(to.format), ast::fp_bits(wide_of(a, from)), from.is_signed).bits));
  default: return unsupported(n);
  }
}

// ------------------------------------------------------------------ pointers

// The array position of `p` seen as a pointer to `elem`: the path of the array it points into
// (or of the object itself, an array of one), its index and the array's bound ([expr.add]/1).
Machine::Flow Machine::pointer_index(const Value& p, QualType elem, u32& base_path, i64& index, u64& bound,
                                     bool& single) {
  if (p.kind != VKind::object) return fail(p.kind == VKind::null ? Reason::pointer_bounds : Reason::ill_formed);
  i64 delta = 0;
  if (const i64 bytes = p.displacement()) {
    const auto size = storage_extent(elem, objects_[p.ref].array_record).bytes;
    if (size == 0 || !std::in_range<i64>(size) || bytes % i64(size) != 0) return fail(Reason::pointer_type);
    delta = bytes / i64(size);
  }
  u32 path = u32(p.bits);
  if (path != 0 && paths_[path].step.step == ir::Step::elem && !p.past) {
    u32 parent = paths_[path].parent;
    bool past = false;
    Value arr{VKind::object, false, p.ref, parent};
    auto pl = resolve(arr, {}, past);
    if (!pl || past) return fail(Reason::ill_formed);
    const Shape& s = shape(pl->type);
    if (!similar(s.inner, elem)) return fail(Reason::pointer_type);
    base_path = parent;
    const auto displaced = signed_offset(ast::wide::add(ast::bits_of(delta), ast::bits_of(u64(paths_[path].step.index))));
    if (!displaced) return fail(Reason::pointer_bounds);
    index = *displaced;
    bound = s.bound;
    single = false;
    return Flow::next;
  }
  bool past = false;
  Value whole = p;
  whole.past = false;
  whole.hi = 0;
  InactiveVariant inactive;
  const auto place = resolve(whole, {}, past, &inactive);
  if (past || (!place && (!inactive.field || !inactive.terminal || inactive.field->bit_width)))
    return fail(Reason::ill_formed);
  const auto type = place ? place->type : inactive.field->type;
  // No storage layout is materialized for an inactive record. Do not
  // let a missing byte stride alias its one-past pointer to its start.
  if (!similar(type, elem) || (!place && !storage_extent(type, nullptr).bytes))
    return fail(Reason::pointer_type);
  base_path = path;
  index = p.past ? 1 : delta;
  bound = 1;
  single = true;
  return Flow::next;
}

Machine::Flow Machine::capture_bytes(const Value& length, const Value& data, QualType pointer_type) {
  const Shape& pointer = shape(pointer_type);
  const QualType element = pointer.inner;
  if (length.kind != VKind::integer || pointer.kind != Kind::pointer ||
      ast::builtin_of(*in_, element) != ast::Builtin::char_)
    return fail(Reason::ill_formed);
  const u64 count = length.bits;
  if (count == 0) {
    byte_capture_->bytes.emplace();
    return Flow::next;
  }
  u32 base_path = 0;
  i64 index = 0;
  u64 bound = 0;
  bool single = false;
  if (Flow f = pointer_index(data, element, base_path, index, bound, single); f != Flow::next) return f;
  if (index < 0 || u64(index) > bound || count > bound - u64(index)) return fail(Reason::pointer_bounds);
  if (count > config_.step_limit - steps_) return fail(Reason::step_limit, config_.step_limit);

  std::string bytes;
  bytes.reserve(count);
  const Value base{VKind::object, false, data.ref, base_path};
  for (u64 i = 0; i < count; ++i) {
    const u64 step = ir::encode({ir::Step::elem, u32(u64(index) + i)});
    Place place;
    if (Flow f = locate(base, std::span(&step, single ? 0 : 1), element, Use::read, false, place); f != Flow::next)
      return f;
    if (place.ncells != 1) return fail(Reason::ill_formed);
    Value byte;
    if (Flow f = read_cell(element, place.cell0, byte); f != Flow::next) return f;
    if (byte.kind != VKind::integer) return fail(Reason::ill_formed);
    bytes.push_back(static_cast<char>(byte.bits));
  }
  steps_ += count;
  since_poll_ = u32(std::min<u64>(std::numeric_limits<u32>::max(), u64(since_poll_) + count));
  byte_capture_->bytes = std::move(bytes);
  return Flow::next;
}

// [basic.fundamental]: the narrow character types, whose objects' values are their bytes.
Machine::Flow Machine::bytes_at(const Value& p, Bytes& out, bool allow_representation) {
  if (p.kind == VKind::null) return fail(Reason::null_access);
  if (p.kind != VKind::object) return fail(Reason::ill_formed);
  const u32 path = u32(p.bits);
  const Object& object = objects_[p.ref];
  bool past = false;
  const RecordStorage* record = nullptr;
  const auto whole_array = allow_representation ? resolve(p, {}, past) : std::nullopt;
  if (whole_array && !past && shape(whole_array->type).kind == Kind::array) {
    out = {p, whole_array->type, 0, 1, false};
    record = whole_array->record;
    while (shape(out.type).kind == Kind::array) {
      const u64 bound = shape(out.type).bound;
      if (!bound || out.bound > std::numeric_limits<u64>::max() / bound) return fail(Reason::byte_type);
      out.bound *= bound;
      out.type = shape(out.type).inner;
      out.strides.push_back(bound);
    }
    u64 stride = 1;
    for (u64& bound : out.strides | std::views::reverse) {
      const u64 next = stride * bound;
      bound = stride;
      stride = next;
    }
  } else if (path != 0 && paths_[path].step.step == ir::Step::elem && !p.past) {
    const Value array{VKind::object, false, p.ref, paths_[path].parent};
    const auto place = resolve(array, {}, past);
    if (!place || past || shape(place->type).kind != Kind::array) return fail(Reason::ill_formed);
    out = {array, shape(place->type).inner, paths_[path].step.index, shape(place->type).bound, false};
    record = place->record;
  } else {
    Value whole = p;
    whole.past = false;
    whole.hi = 0;
    const auto place = resolve(whole, {}, past);
    if (!place || past) return fail(Reason::ill_formed);
    out = {whole, place->type, p.past ? 1u : 0u, 1, true};
    record = place->record;
  }
  using enum ast::Builtin;
  const auto element = ast::builtin_of(*in_, out.type);
  const bool character = element && (*element == char_ || *element == signed_char || *element == unsigned_char ||
                                     *element == char8_t_);
  if (!character) {
    if (!allow_representation || !target_->little_endian_unsigned_integers) return fail(Reason::byte_type);
    const auto& scalar = shape(out.type);
    if (record && similar(record->type, out.type) && object.origin == Origin::global) {
      out.record = record;
      out.width = record->size;
    } else if (scalar.kind == Kind::integer || scalar.kind == Kind::floating ||
               (scalar.kind == Kind::pointer && object.origin == Origin::global)) {
      out.width = scalar.size;
    } else {
      return fail(Reason::byte_type);
    }
  }
  if (!out.width || out.bound > std::numeric_limits<u64>::max() / out.width) return fail(Reason::byte_type);
  const i64 displacement = p.displacement();
  if (displacement < 0 || u64(displacement) >= out.width || (displacement != 0 && out.index == out.bound))
    return fail(Reason::past_end_access);
  // GCC retains the enclosing record's address and an interior offset from memchr, but
  // a subsequent byte builtin cannot use that offset as the start of a new record read.
  if (out.record && displacement) return fail(Reason::byte_type);
  out.start = u64(displacement);
  return Flow::next;
}

std::vector<u64> Machine::byte_element_path(const Bytes& view, u64 index) {
  std::vector<u64> steps;
  steps.reserve(view.strides.size());
  for (u64 stride : view.strides) {
    steps.push_back(ir::encode({ir::Step::elem, u32(index / stride)}));
    index %= stride;
  }
  return steps;
}

// Byte `i` of `b`, as unsigned char, read under [expr.const]'s rules. A builtin's reads are
// indeterminately sequenced with its caller's evaluations, as a callee's are.
Machine::Flow Machine::read_byte(const Bytes& b, u64 i, u8& out) {
  if (i >= b.remaining()) return fail(Reason::past_end_access);
  if (steps_ >= config_.step_limit) return fail(Reason::step_limit, config_.step_limit);
  ++steps_;
  if (since_poll_ < std::numeric_limits<u32>::max()) ++since_poll_;
  const u64 byte = b.start + i;
  const u64 index = b.index + byte / b.width;
  const u64 step = ir::encode({ir::Step::elem, u32(index)});
  const auto nested = byte_element_path(b, index);
  const auto path = nested.empty() ? std::span(&step, b.single ? 0 : 1) : std::span<const u64>(nested);
  const u64 offset = byte % b.width;
  if (b.record) return read_record_byte(b.base, std::vector<u64>(path.begin(), path.end()), *b.record, offset, out);
  Place place;
  if (Flow f = locate(b.base, path, b.type, Use::callee_read, false, place);
      f != Flow::next)
    return f;
  return read_scalar_byte(place, offset, out);
}

Machine::Flow Machine::read_scalar_byte(const Place& place, u64 offset, u8& out) {
  if (place.ncells != 1 || offset >= 16) return fail(Reason::ill_formed);
  Value value;
  if (Flow f = read_cell(place.type, place.cell0, value); f != Flow::next) return f;
  if (value.kind == VKind::null) {
    out = 0;  // Both targets represent a null ordinary pointer with all zero bits.
    return Flow::next;
  }
  if (value.kind != VKind::integer && value.kind != VKind::floating) return fail(Reason::byte_type);
  out = u8((offset < 8 ? value.bits : value.hi) >> (8 * (offset % 8)));
  return Flow::next;
}

Machine::Flow Machine::read_record_byte(const Value& base, std::vector<u64> path, const RecordStorage& record,
                                       u64 offset, u8& out) {
  for (u32 i = 0; i < record.fields.size(); ++i) {
    const auto& entry = record.fields[i];
    const auto& field = entry.layout;
    if (offset < field.offset || offset - field.offset >= storage_extent(field.type, entry.nested).bytes) continue;
    offset -= field.offset;
    path.push_back(ir::encode({ir::Step::field, i}));
    QualType type = field.type;
    while (shape(type).kind == Kind::array) {
      type = shape(type).inner;
      const u64 stride = storage_extent(type, entry.nested).bytes;
      if (!stride) return fail(Reason::byte_type);
      path.push_back(ir::encode({ir::Step::elem, u32(offset / stride)}));
      offset %= stride;
    }
    if (entry.nested) return read_record_byte(base, std::move(path), *entry.nested, offset, out);
    Place place;
    if (Flow f = locate(base, path, type, Use::callee_read, false, place); f != Flow::next) return f;
    return read_scalar_byte(place, offset, out);
  }
  // A base's tail padding can hold a member, so look for the members first.
  for (const auto& entry : record.bases) {
    const auto& layout = entry.layout;
    if (offset < layout.offset || offset - layout.offset >= entry.nested->size || entry.nested->ncells == 0) continue;
    path.push_back(ir::encode({ir::Step::base, std::to_underlying(layout.entity)}));
    return read_record_byte(base, std::move(path), *entry.nested, offset - layout.offset, out);
  }
  Place place;
  if (Flow f = locate(base, path, record.type, Use::callee_read, false, place); f != Flow::next) return f;
  out = 0;  // GCC's constant representation of the supported global aggregates zeros padding.
  return Flow::next;
}

Value Machine::byte_pointer(const Bytes& b, u64 i) {
  const u64 byte = b.start + i;
  const u64 index = b.index + byte / b.width;
  const u32 base = u32(b.base.bits);
  u32 path = base;
  if (!b.strides.empty()) path = extend(base, byte_element_path(b, index));
  else if (!b.single) path = child(base, {ir::Step::elem, u32(index)});
  return Value{VKind::object, false, b.base.ref, path, byte % b.width};
}

// C's memchr: the bytes are read in order, and the search stops at the first match.
Machine::Flow Machine::find_byte(const Value& s, const Value& c, u64 n, Value& out) {
  if (c.kind != VKind::integer) return fail(Reason::ill_formed);
  out = Value::null();
  if (n == 0) return Flow::next;
  Bytes bytes;
  const bool read_full_range = config_.compatibility == ast::Compatibility::gcc;
  if (Flow f = bytes_at(s, bytes, read_full_range); f != Flow::next) return f;
  if (read_full_range && n > bytes.remaining()) return fail(Reason::past_end_access);
  for (u64 i = 0; i < n; ++i) {
    u8 byte = 0;
    if (Flow f = read_byte(bytes, i, byte); f != Flow::next) return f;
    if (out.kind == VKind::null && byte == u8(c.bits)) {
      out = byte_pointer(bytes, i);
      if (!read_full_range) return Flow::next;
    }
  }
  return Flow::next;
}

u64 Machine::complete_size(const Object& object) {
  return object.record ? object.record->size : storage_extent(object.type, object.array_record).bytes;
}

// The byte offset of an object pointer from the start of its complete object: its address,
// relative to the object.
i64 Machine::offset_of(const Value& p) {
  const Object& object = objects_[p.ref];
  const RecordStorage* record = object.record ? object.record : object.array_record;
  QualType cur = object.type;
  i64 off = 0;
  for (PathStep st : steps_of(u32(p.bits))) {
    if (st.step == ir::Step::vbase) return 0;  // `resolve` rejects the path
    if (st.step == ir::Step::base && record && !record->bases.empty()) {
      const auto base = std::ranges::find(record->bases, st.index,
                                          [](const auto& b) { return std::to_underlying(b.layout.entity); });
      if (base == record->bases.end()) return 0;  // `resolve` rejects the path
      off += i64(base->layout.offset);
      cur = base->layout.type;
      record = base->nested;
      continue;
    }
    if (st.step == ir::Step::base) {
      const auto& base = *object.record->primary_base;
      return i64(base.offset + (p.past ? base.size : 0)) + p.displacement();
    }
    if (st.step == ir::Step::field) {
      if (const auto* inactive = record->inactive_member(st.index)) {
        // A path accepted by ptr_member can end at an inactive variant.
        off += i64(inactive->offset);
        cur = inactive->type;
        record = nullptr;
        continue;
      }
      const auto& field = record->fields[st.index];
      off += i64(field.layout.offset);
      cur = field.layout.type;
      record = field.nested;
      continue;
    }
    const Shape& s = shape(cur);
    off += i64(st.index * storage_extent(s.inner, record).bytes);
    cur = s.inner;
  }
  if (p.past) off += i64(p.bits == 0 ? complete_size(object) : storage_extent(cur, record).bytes);
  return off + p.displacement();
}

// Whether two pointers into string literal objects could point to the same offset of one object
// ([intro.object]: potentially non-unique objects may overlap): the code units around the two
// positions agree wherever both literals have one ([expr.const]).
bool Machine::may_overlap(const Value& a, const Value& b) {
  const Object& oa = objects_[a.ref];
  const Object& ob = objects_[b.ref];
  const u64 es = shape(shape(oa.type).inner).size;
  if (es == 0 || shape(shape(ob.type).inner).size != es) return false;
  const i64 ia = offset_of(a) / i64(es), ib = offset_of(b) / i64(es);
  // Align the pointer positions. The nonnegative difference can span all 64 unsigned bits.
  const u64 start_a = ia > ib ? u64(ia) - u64(ib) : 0;
  const u64 start_b = ib > ia ? u64(ib) - u64(ia) : 0;
  if (start_a >= oa.ncells || start_b >= ob.ncells) return true;  // no shared code units
  const u64 count = std::min(oa.ncells - start_a, ob.ncells - start_b);
  for (u64 i = 0; i < count; ++i)
    if (cells_[oa.cell0 + start_a + i].v.bits != cells_[ob.cell0 + start_b + i].v.bits) return false;
  return true;
}

// [expr.eq], [expr.rel]: pointers into the same complete object compare by address ([expr.rel]/4:
// a later element or subobject compares greater). Pointers to different objects are unequal,
// unless one is past the end of its complete object, or both point into string literal objects
// that may overlap there: then the result is unspecified, and so is their order.
Machine::Flow Machine::compare_pointers(Frame& f, NodeId n, ir::Pred pred, const Value& a, const Value& b) {
  using enum ir::Pred;
  bool equality = pred == eq || pred == ne;
  auto result = [&](bool r) { return set(f, n, Value::integer(r)); };
  auto is_ptr = [](const Value& v) {
    return v.kind == VKind::null || v.kind == VKind::object || v.kind == VKind::function;
  };
  if (!is_ptr(a) || !is_ptr(b)) return fail(Reason::ill_formed);
  if (a.kind == VKind::object && b.kind == VKind::object && a.ref == b.ref) {
    auto c = offset_of(a) <=> offset_of(b);
    switch (pred) {
    case eq: return result(c == 0);
    case ne: return result(c != 0);
    case lt: return result(c < 0);
    case le: return result(c <= 0);
    case gt: return result(c > 0);
    case ge: return result(c >= 0);
    default: return fail(Reason::ill_formed);
    }
  }
  if (a.kind == VKind::object && b.kind == VKind::object &&
      (objects_[a.ref].unknown_reference || objects_[b.ref].unknown_reference))
    return fail(Reason::unspecified_comparison);
  if (!equality) {
    if (a.kind == VKind::null && b.kind == VKind::null) return result(pred == le || pred == ge);
    return fail(Reason::unspecified_comparison);
  }
  bool same = a.kind == b.kind && (a.kind == VKind::null || a.ref == b.ref);
  if (!same && a.kind == VKind::object && b.kind == VKind::object) {
    auto at_end = [&](const Value& p) {
      i64 size = i64(complete_size(objects_[p.ref]));
      return size != 0 && offset_of(p) == size;
    };
    if (at_end(a) || at_end(b)) return fail(Reason::unspecified_comparison);
    if (objects_[a.ref].origin == Origin::literal && objects_[b.ref].origin == Origin::literal &&
        may_overlap(a, b))
      return fail(Reason::unspecified_comparison);
  }
  return result(same == (pred == eq));
}

// ------------------------------------------------------------------ execution

Machine::Flow Machine::fail(Reason r, u64 arg, EntityId global) {
  failure_.reason = r;
  failure_.arg = arg;
  failure_.global = global;
  failure_.stack.clear();
  for (auto it = frames_.rbegin(); it != frames_.rend(); ++it) failure_.stack.push_back({it->entity, NodeId(it->node)});
  failed_ = true;
  return Flow::stop;
}

Machine::Flow Machine::jump(Frame& f, NodeId n, u32 succ) {
  const ir::Succ& s = f.fn->succs_of(n)[succ];
  auto args = f.fn->args_of(s);
  auto params = f.fn->params_of(s.target);
  if (params.size() != args.size()) return unsupported(n);  // an edge with implicit parameters
  std::vector<Value> vals;
  vals.reserve(args.size());
  for (ir::ValueId a : args) vals.push_back(reg(f, a));
  u32 i = 0;
  for (ir::ValueId p : params) reg(f, p) = vals[i++];
  f.node = f.fn->block(s.target).node0;
  return Flow::jumped;
}

Machine::Flow Machine::bind_parameter(Frame& f, ir::ValueId parameter, const Value& value) {
  const ir::Value& slot = f.fn->value(parameter);
  if (slot.index > 0 && slot.index == f.fn->result_param && value.kind == VKind::object &&
      value.ref < objects_.size() && objects_[value.ref].local_record_array())
    return fail(Reason::unsupported_constant);
  if (slot.index > 0 && slot.index <= 32 && (f.fn->byval_params & (u32{1} << (slot.index - 1)))) {
    if (slot.index == f.fn->result_param || slot.type.kind != ir::TyKind::cxx ||
        value.kind != VKind::object || value.past || value.bits != 0 || value.displacement() != 0 ||
        value.ref >= objects_.size())
      return fail(Reason::ill_formed);
    const Shape& address = shape(slot.type.type);
    if (address.kind != Kind::pointer || address.is_nullptr) return fail(Reason::ill_formed);
    const QualType type = in_->canonical(address.inner);
    Object& object = objects_[value.ref];
    if (object.origin != Origin::automatic || object.outside || !object.record)
      return fail(Reason::ill_formed);
    if (!object.storage) return fail(Reason::storage_ended);
    if (object.record_life != Life::alive) return fail(Reason::outside_lifetime);
    if (!in_->types.is<ast::TClass>(type) || ast::without_cv(type) != ast::without_cv(object.type))
      return fail(Reason::access_type);
    // The caller initialized the parameter object using the function type. Its cv-qualification
    // comes from the declared parameter of the selected definition ([dcl.fct], [expr.call]).
    object.type = type;
  }
  reg(f, parameter) = value;
  return Flow::next;
}

// Pushes the callee's frame; its entry block takes the state, then the arguments.
Machine::Flow Machine::enter(Frame& f, NodeId, const ir::Function* body, EntityId callee,
                             std::span<const ir::ValueId> args, std::optional<Value> adjusted_receiver,
                             EntityId lifetime_class) {
  if (frames_.size() >= config_.depth_limit) return fail(Reason::depth_limit, config_.depth_limit);
  if (body->blocks.empty() || body->block(ir::BlockId(0)).nparams != args.size() + 1) return fail(Reason::ill_formed);
  Frame callee_frame{body, callee, std::vector<Value>(body->values.size()), body->block(ir::BlockId(0)).node0};
  const auto parameters = body->params_of(ir::BlockId(0));
  for (std::size_t i = 0; i < args.size(); ++i) {
    const Value& value = i == 0 && adjusted_receiver ? *adjusted_receiver : reg(f, args[i]);
    if (Flow fl = bind_parameter(callee_frame, parameters[i + 1], value); fl != Flow::next) return fl;
  }
  if (lifetime_class != EntityId::none && !args.empty()) {
    const Value& receiver = reg(callee_frame, parameters[1]);
    if (receiver.kind == VKind::object && receiver.ref < objects_.size() &&
        objects_[receiver.ref].local_record_array())
      return fail(Reason::unsupported_constant);
    if (receiver.kind == VKind::object && !receiver.past && receiver.bits == 0 &&
        receiver.displacement() == 0 && receiver.ref < objects_.size()) {
      const Object& object = objects_[receiver.ref];
      if (object.origin == Origin::automatic && !object.outside && object.storage && object.record &&
          object.record_life != Life::after && in_->types.get<ast::TClass>(object.record->type).entity == lifetime_class)
        callee_frame.cv_inactive_object = receiver.ref;
    }
  }
  // The destruction thunk materializes a folded value, then calls the destructor.
  // The non-mutable lifetimes belong to this evaluation, while mutable ones do not.
  if (config_.compatibility != ast::Compatibility::gcc && callee != EntityId::none &&
      config_.constant_destructor == callee && frames_.size() == 1 && !args.empty()) {
    const Value receiver = callee_frame.regs[ir::raw(parameters[1])];
    if (receiver.kind == VKind::object && receiver.ref < objects_.size())
      objects_[receiver.ref].mutable_lifetimes_outside = true;
  }
  frames_.push_back(std::move(callee_frame));  // `f` dangles from here
  return Flow::called;
}

void Machine::start(const ir::Function& entry, EntityId name, std::span<const Value> args) {
  frames_.push_back({&entry, name, std::vector<Value>(entry.values.size()), 0});
  if (entry.blocks.empty()) {
    fail(Reason::ill_formed);
    return;
  }
  Frame& fr = frames_.back();
  fr.node = entry.block(ir::BlockId(0)).node0;
  const auto params = entry.params_of(ir::BlockId(0));
  const bool capture = entry.result_param && params.size() == args.size() + 2;
  if ((!capture && params.size() != args.size() + 1) || entry.result_param >= params.size()) {
    fail(Reason::ill_formed);
    return;
  }
  if (capture) {
    const Shape& result_address = shape(type_of(fr, params[entry.result_param]));
    if (result_address.kind != Kind::pointer || result_address.is_nullptr) {
      fail(Reason::ill_formed);
      return;
    }
    const auto* record = record_storage(result_address.inner);
    if (!record || !can_allocate(record->ncells)) {
      fail(Reason::unsupported_constant);
      return;
    }
    entry_result_ = make_object(result_address.inner, Origin::automatic, record);
  }
  for (u32 i = 1, arg = 0; i < params.size(); ++i) {
    const Value value = capture && i == entry.result_param ? Value{VKind::object, false, *entry_result_, 0}
                                                          : args[arg++];
    if (bind_parameter(fr, params[i], value) != Flow::next) return;
  }
}

Result Machine::describe(const Value& v, QualType t) {
  Result r;
  r.type = t;
  switch (v.kind) {
  case VKind::none:
  case VKind::integer: r.kind = Result::Kind::integer; r.bits = v.bits; r.hi = v.hi; break;
  case VKind::floating: r.kind = Result::Kind::floating; r.bits = v.bits; r.hi = v.hi; break;
  case VKind::null: r.kind = Result::Kind::null; break;
  case VKind::function: r.kind = Result::Kind::function; r.entity = EntityId(v.ref); break;
  case VKind::object: {
    const Object& ob = objects_[v.ref];
    r.kind = Result::Kind::address;
    r.base = ob.origin == Origin::global ? Base::global : ob.origin == Origin::literal ? Base::literal : Base::local;
    r.entity = ob.entity;
    r.literal = ob.literal;
    r.path = steps_of(u32(v.bits));
    r.past = v.past;
    r.offset = offset_of(v);
    r.gcc_nested_end = v.gcc_nested_end;
    bool past = false;
    if (!r.path.empty() && resolve(v, {}, past)) r.past = past;
    break;
  }
  }
  return r;
}

Machine::Flow Machine::capture_element(QualType t, u32 cell, Result& result, const RecordStorage* record) {
  const Shape& s = shape(t);
  if (record && similar(t, record->type)) {
    result.kind = Result::Kind::aggregate;
    result.type = t;
    // [dcl.init.aggr]/2: the bases' values, then the members'.
    const std::size_t bases = record->bases.size();
    result.elements.resize(bases + record->fields.size());
    for (std::size_t i = 0; i < bases; ++i) {
      const auto& base = record->bases[i];
      if (Flow fl = capture_element(base.layout.type, cell + base.cell, result.elements[i], base.nested);
          fl != Flow::next)
        return fl;
    }
    for (std::size_t i = 0; i < record->fields.size(); ++i) {
      const auto& field = record->fields[i];
      if (Flow fl = capture_element(field.layout.type, cell + field.cell, result.elements[bases + i], field.nested);
          fl != Flow::next)
        return fl;
    }
    return Flow::next;
  }
  if (s.kind != Kind::array) {
    Value value;
    if (Flow fl = read_cell(t, cell, value); fl != Flow::next) return fl;
    result = describe(value, t);
    return Flow::next;
  }
  result.kind = Result::Kind::aggregate;
  result.type = t;
  result.elements.resize(s.bound);
  const u32 stride = u32(storage_extent(s.inner, record).cells);
  for (Result& element : result.elements) {
    if (Flow fl = capture_element(s.inner, cell, element, record); fl != Flow::next) return fl;
    cell += stride;
  }
  return Flow::next;
}

Machine::Flow Machine::capture_result(u32 object) {
  const Object& ob = objects_[object];
  if (!ob.storage) return fail(Reason::storage_ended);
  if (ob.record_life == Life::after) return fail(Reason::outside_lifetime);
  if (ob.record->dynamic) return fail(Reason::unsupported_constant);
  Result result;
  const u32 cell = ob.cell0;
  // The implicit caller's result lifetime begins after the entry initializes its storage.
  set_lifetime({object, cell, ob.ncells, ob.type}, /*complete=*/true, Life::alive);
  if (Flow fl = capture_element(ob.type, cell, result, ob.record); fl != Flow::next) return fl;
  record_result_ = std::move(result);
  return Flow::next;
}

std::vector<Result> Machine::results() const {
  if (record_result_) return {*record_result_};
  Machine& m = *const_cast<Machine*>(this);
  std::vector<Result> out;
  for (std::size_t i = 0; i < results_.size(); ++i) out.push_back(m.describe(results_[i], result_types_[i]));
  return out;
}

}  // namespace ycxx::interp
