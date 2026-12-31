// What the front end needs to know of a target: sizes and alignments of the fundamental types,
// the signedness of `char`, the underlying types of the character types and of `size_t`, and the
// floating-point formats ([basic.fundamental], [basic.extended.fp]). One constant table per
// target; AArch64 Darwin is the first (DECISIONS §1.3).
export module ycxx.ast.target;

import std;
import ycxx.ast.handles;
import ycxx.ast.types;

export namespace ycxx::ast {

// The value sets of the floating-point types, for their conversion ranks ([conv.rank]).
enum class FloatFormat : u8 { none, binary16, bfloat16, binary32, binary64, x87_extended, binary128 };

// Precision and exponent bits: one format's values are a subset of another's when both are no
// larger.
struct FloatShape {
  u8 precision;
  u8 exponent;
};

constexpr FloatShape shape_of(FloatFormat f) {
  switch (f) {
    case FloatFormat::none: return {0, 0};
    case FloatFormat::binary16: return {11, 5};
    case FloatFormat::bfloat16: return {8, 8};
    case FloatFormat::binary32: return {24, 8};
    case FloatFormat::binary64: return {53, 11};
    case FloatFormat::x87_extended: return {64, 15};
    case FloatFormat::binary128: return {113, 15};
  }
  std::unreachable();
}

// A fundamental type's layout. Size 0: the type has no objects (`void`, the markers) or the target
// lacks it.
struct BuiltinLayout {
  u8 size = 0;
  u8 align = 0;
  FloatFormat format = FloatFormat::none;
};

// What `__builtin_va_list` names (docs/EXTENSIONS.md): `char*` in Apple's arm64 ABI; `void*` on
// WebAssembly; the System V x86-64 ABI's `__va_list_tag[1]`; AAPCS64's `__va_list` record (AAPCS64
// appendix "Variable argument lists").
enum class VaList : u8 { char_pointer, void_pointer, sysv_x86_64, aapcs64 };

// The rules for which classes pass indirectly (docs/compatibility.toml).
enum class CallTriviality : u8 { itanium, apple, gcc };

enum class Compatibility : u8 { spec, gcc, clang };

// Clang 23 does not offer the optional binary32 and binary64 extended types.
constexpr bool supports_extended_float(Builtin b, Compatibility mode) {
  return mode != Compatibility::clang && (b == Builtin::float32 || b == Builtin::float64);
}

enum class Architecture : u8 { aarch64, x86_64, wasm32, wasm64 };
enum class OperatingSystem : u8 { darwin, linux_, none, wasi };
enum class ObjectFormat : u8 { macho, elf, wasm };

// The C/OS runtime environment selected by a target triple (#3676):
// - `gnu`: Linux with glibc (`*-linux-gnu[.M.m[.p]]`)
// - `ycxx`: Linux static zero-libc target (`*-linux-ycxx`)
// - `darwin`: Apple Darwin / macOS (`arm64-apple-darwin`, `arm64-apple-macos<ver>`)
// - `wasip1`: WASI Preview 1 (`wasm{32,64}-wasip1`)
// - `none`: bare freestanding (`wasm{32,64}-unknown-unknown`)
enum class TargetEnvironment : u8 { none, gnu, ycxx, darwin, wasip1 };

// Optional minimum OS or C-library version parsed from `--target` (#3676).
// Zeroed means unspecified (use the target's default baseline).
struct TargetVersion {
  u16 major = 0;
  u16 minor = 0;
  u16 patch = 0;

  constexpr bool empty() const noexcept { return major == 0 && minor == 0 && patch == 0; }
  constexpr auto operator<=>(const TargetVersion&) const = default;

  std::string format() const {
    if (empty()) return {};
    if (patch != 0) return std::format("{}.{}.{}", major, minor, patch);
    return std::format("{}.{}", major, minor);
  }

  // Apple's `__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__` encoding for macOS 11+: MMmmpp.
  constexpr u32 darwin_min_required_macro() const noexcept {
    return static_cast<u32>(major) * 10000u + static_cast<u32>(minor) * 100u + static_cast<u32>(patch);
  }
};

// Native operations the compiler implements for a target. Their source and ABI
// preconditions are checked by each operation's own analysis.
enum class NativeOperation : std::uint64_t {
  derived_virtual_destructor = std::uint64_t{1} << 0,
  source_location_descriptor = std::uint64_t{1} << 5,
  gnu_atomic32 = std::uint64_t{1} << 6,  // GNU atomics on naturally aligned 4-byte integers
  gnu_atomic64 = std::uint64_t{1} << 7,  // and on 8-byte ones
  gnu_atomic8 = std::uint64_t{1} << 8,   // on 1-byte ones
  gnu_atomic16 = std::uint64_t{1} << 9,  // and on 2-byte ones
  peer_typed_dynamic_cast = std::uint64_t{1} << 1,
  hosted_trivial_class_throw = std::uint64_t{1} << 4,
  namespace_hidden_asm = std::uint64_t{1} << 2,
  breakpoint_statement_asm = std::uint64_t{1} << 3,
};

enum class BreakpointInstruction : u8 { x86_int3 };

struct Target {
  std::string_view triple;
  Architecture architecture;
  OperatingSystem operating_system;
  ObjectFormat object_format;
  std::array<BuiltinLayout, builtin_count> layout;
  u8 pointer_size;
  u8 pointer_align;
  bool char_signed;
  Builtin wchar_underlying;
  Builtin char16_underlying;  // uint_least16_t
  Builtin char32_underlying;  // uint_least32_t
  Builtin size_type;
  Builtin ptrdiff_type;
  std::array<Builtin, 4> exact_width_int_types;  // int8_t, int16_t, int32_t, int64_t
  Builtin intmax_type;
  Builtin intptr_type;
  Builtin wint_type;
  Builtin sig_atomic_type;
  std::string_view multiarch;  // the C library directory within usr/include (Linux) or include (WASI), when there is one
  VaList va_list;
  CallTriviality call_triviality;  // the default
  bool apple_calls;                 // whether `-fclass-call-abi=apple` is offered
  std::uint64_t native_operations = 0;
  // Whether all code for the target is position independent, whatever the options say: `__PIC__`
  // and `__pic__` are then always 2, as Clang has them on arm64 Darwin.
  bool always_pic = false;
  // Standard unsigned integers have eight-bit bytes, pure binary values and no padding.
  bool little_endian_unsigned_integers = false;
  // Whether ycxx generates code for the target. A target without it is analysed (syntax checks,
  // preprocessing, the driver's queries) but not compiled to objects or linked (#1991, #2549).
  bool code_generation = true;
  // Whether an unnamed bit-field's declared type raises the alignment of its record ([class.bit]),
  // as on aarch64-linux-gnu. Elsewhere only one wider than its type does (`Placed::wide_bit_width`),
  // except under -fcompat=gcc on arm64 Darwin (`unnamed_bit_field_placed`).
  bool unnamed_bit_field_alignment = false;
  // Default alignment for `operator new` ([expr.new], `__STDCPP_DEFAULT_NEW_ALIGNMENT__`).
  u8 default_new_alignment = 16;
  // Whether the target supports multiple threads (`__STDCPP_THREADS__`).
  bool threads = true;
  // Whether math functions do not set `errno` (`__NO_MATH_ERRNO__`).
  bool no_math_errno = false;
  // Whether pointer-to-member-function representation places the virtual flag in `adj & 1`
  // with the `this` adjustment in `adj >> 1` (WebAssembly / ARM C++ ABI).
  bool pmf_virtual_bit_in_adj = false;

  constexpr BuiltinLayout operator[](Builtin b) const { return layout[std::to_underlying(b)]; }
  constexpr bool has(Builtin b) const { return (*this)[b].size != 0; }
  constexpr bool is_wasm() const { return object_format == ObjectFormat::wasm; }
  constexpr bool returns_this_from_cdtor() const { return is_wasm(); }
  constexpr bool supports(NativeOperation operation) const {
    return (native_operations & std::to_underlying(operation)) != 0;
  }

  // Whether GNU atomics access a naturally aligned integer of `bytes` natively.
  constexpr bool gnu_atomic_width(std::uint64_t bytes) const {
    switch (bytes) {
      case 1: return supports(NativeOperation::gnu_atomic8);
      case 2: return supports(NativeOperation::gnu_atomic16);
      case 4: return supports(NativeOperation::gnu_atomic32);
      case 8: return supports(NativeOperation::gnu_atomic64);
      default: return false;
    }
  }

  constexpr std::optional<BreakpointInstruction> breakpoint_statement_asm(std::span<const std::uint32_t> units) const {
    if (!supports(NativeOperation::breakpoint_statement_asm) || architecture != Architecture::x86_64)
      return std::nullopt;
    constexpr std::uint32_t int3[] = {'i', 'n', 't', '3', 0};
    if (std::ranges::equal(units, int3)) return BreakpointInstruction::x86_int3;
    return std::nullopt;
  }
};

// A coroutine frame's header ([dcl.fct.def.coroutine], #318), shared with GCC and Clang on every
// target, as both behave as black boxes: the resume function's address in the first pointer,
// the destroy function's in the second, each a `void(void*)` called with the frame's address;
// the promise follows at the header's size rounded up to its alignment. A frame whose resume
// pointer is null is suspended at its final suspend point (`coroutine_handle::done`).
struct CoroutineFrameHeader {
  std::uint64_t resume_offset = 0;
  std::uint64_t destroy_offset = 0;
  std::uint64_t size = 0;
};
constexpr CoroutineFrameHeader coroutine_frame_header(const Target& t) {
  return {0, t.pointer_size, 2u * t.pointer_size};
}
// The promise's offset from the frame for a promise aligned to `alignment`, a power of two.
constexpr std::uint64_t coroutine_promise_offset(const Target& t, std::uint64_t alignment) {
  const std::uint64_t header = coroutine_frame_header(t).size;
  if (alignment <= 1) return header;
  return (header + alignment - 1) / alignment * alignment;
}

// Itanium C++ ABI §2.3: a data member pointer is a ptrdiff_t; on all supported targets
// a member function pointer is a pointer-sized word and a ptrdiff_t adjustment.
constexpr BuiltinLayout member_pointer_layout(const Target& t, bool function) {
  BuiltinLayout offset = t[t.ptrdiff_type];
  if (!function) return offset;
  return {u8(t.pointer_size + offset.size), std::max(t.pointer_align, offset.align)};
}

// `_BitInt(N)` storage size and alignment (1..128 bits): widths 65..128 occupy 16 bytes with
// 8-byte alignment (distinct from `__int128`'s 16-byte alignment).
constexpr BuiltinLayout bitint_layout(const Target&, u16 width) {
  const u8 bytes = width <= 8 ? 1 : width <= 16 ? 2 : width <= 32 ? 4 : width <= 64 ? 8 : 16;
  const u8 align = bytes > 8 ? 8 : bytes;
  return {bytes, align};
}

constexpr std::uint64_t ptrdiff_max_bytes(const Target& target) {
  const int bits = int(target[target.ptrdiff_type].size) * 8 - 1;
  return (std::uint64_t{1} << bits) - 1;
}

constexpr std::uint64_t max_array_bytes(const Target& target, Compatibility mode) {
  const std::uint64_t ptrdiff_max = ptrdiff_max_bytes(target);
  if (mode == Compatibility::clang) return std::min(ptrdiff_max, (std::uint64_t{1} << 61) - 1);
  return ptrdiff_max;
}

constexpr std::uint64_t max_record_bytes(const Target& target, Compatibility mode) {
  const std::uint64_t ptrdiff_max = ptrdiff_max_bytes(target);
  if (mode == Compatibility::clang) return std::min(ptrdiff_max, (std::uint64_t{1} << 60) - 1);
  return ptrdiff_max;
}

constexpr std::uint64_t max_new_array_bytes(const Target& target, Compatibility mode) {
  const std::uint64_t ptrdiff_max = ptrdiff_max_bytes(target);
  if (mode == Compatibility::clang) return std::min(ptrdiff_max, (std::uint64_t{1} << 61) - 1);
  if (mode == Compatibility::gcc) {
    const std::uint64_t size_bytes = target[target.size_type].size;
    return size_bytes > 1 && ptrdiff_max >= size_bytes - 1 ? ptrdiff_max - (size_bytes - 1) : ptrdiff_max;
  }
  return ptrdiff_max;
}

constexpr bool checked_add_u64(std::uint64_t a, std::uint64_t b, std::uint64_t& out) {
  if (b > std::numeric_limits<std::uint64_t>::max() - a) return false;
  out = a + b;
  return true;
}

constexpr bool checked_mul_u64(std::uint64_t a, std::uint64_t b, std::uint64_t& out) {
  if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) return false;
  out = a * b;
  return true;
}

constexpr bool checked_align_up_u64(std::uint64_t value, std::uint64_t align, std::uint64_t& out) {
  if (align <= 1) {
    out = value;
    return true;
  }
  const std::uint64_t rem = value % align;
  if (rem == 0) {
    out = value;
    return true;
  }
  return checked_add_u64(value, align - rem, out);
}

constexpr bool array_size_fits(std::uint64_t elem_size, std::uint64_t count, std::uint64_t limit) {
  std::uint64_t total = 0;
  return checked_mul_u64(elem_size, count, total) && total <= limit;
}

// A class's layout (Itanium C++ ABI §2.4, [class.mem], [class.derived]). The one rule sema
// (`sizeof`, #194) and the back end (`layout`) both
// read, from what each component's own layout says of it (`Placed`):
// - the virtual table pointer of a polymorphic root with no primary base, at offset 0;
// - the non-virtual direct bases, in declaration order, then the non-static data members;
// - an empty base at offset 0, or else where a non-empty one would go;
// - a non-empty component at the class's data size so far (`dsize`, which leaves out the tail
//   padding of a base or class that is not POD for layout), rounded up to its alignment;
// - in each case moved on by its alignment while it would put two subobjects of one empty class
//   type at one offset ([intro.object]/9);
// - in a union, every member at offset 0 ([class.union]/2);
// - the size rounded up to a non-zero multiple of the alignment.
// "POD for layout" is determined by the unit's ABI rule (docs/compatibility.toml).
struct EmptyPlacement {
  std::uint32_t entity = 0;
  std::uint64_t base = 0;
  std::uint64_t max_offset = 0;
  std::vector<std::pair<std::uint64_t, std::uint64_t>> dims;  // (stride, count), strictly decreasing stride

  constexpr bool contains(std::uint64_t offset) const {
    if (offset < base || offset > max_offset) return false;
    std::uint64_t rem = offset - base;
    for (const auto& [stride, count] : dims) {
      if (stride == 0) continue;
      const std::uint64_t q = rem / stride;
      if (q >= count) return false;
      rem -= q * stride;
    }
    return rem == 0;
  }

  constexpr bool overlaps(const EmptyPlacement& other, std::uint64_t shift_self) const {
    if (entity != other.entity) return false;
    std::uint64_t self_base = 0;
    std::uint64_t self_max = 0;
    if (!checked_add_u64(base, shift_self, self_base) || !checked_add_u64(max_offset, shift_self, self_max))
      return false;
    if (self_max < other.base || other.max_offset < self_base) return false;
    if (dims.empty()) return other.contains(self_base);
    if (other.dims.empty()) return contains(other.base - shift_self);
    auto visit = [&](this const auto& self_fn, std::size_t idx, std::uint64_t acc) -> bool {
      if (idx == dims.size()) return other.contains(acc);
      const auto [stride, count] = dims[idx];
      std::uint64_t sub_span = 0;
      for (std::size_t j = idx + 1; j < dims.size(); ++j) sub_span += dims[j].first * (dims[j].second - 1);
      for (std::uint64_t i = 0; i < count; ++i) {
        const std::uint64_t cur = acc + i * stride;
        if (cur > other.max_offset) break;
        if (cur + sub_span < other.base) continue;
        if (self_fn(idx + 1, cur)) return true;
      }
      return false;
    };
    return visit(0, self_base);
  }
};

struct Placed {
  std::uint64_t size = 0;   // sizeof
  std::uint64_t align = 1;  // alignof
  std::uint64_t nvsize = 0;  // as a base: without tail padding unless POD for layout
  std::uint64_t nvalign = 1;
  bool empty = false;  // an empty class ([class.prop], Itanium §1.1)
  // Its subobjects of empty class type, by class entity and strided offset, itself included.
  std::vector<EmptyPlacement> empties;
  u8 bit_width = 0;  // bits that represent the field's value
  bool potentially_overlapping = false;
  u8 wide_bit_width = 0;  // storage extent for a field wider than its declared type
  u8 wide_bit_alignment = 0;
  bool overflow = false;
  // An unnamed bit-field ([class.bit]/2): not a member, so it gets no offset, but it takes its
  // bits, or with width zero moves the next field to its type's next allocation unit.
  bool unnamed_bit_field = false;
  bool unnamed_alignment = false;  // its type's alignment counts for the record's (`Target`)
  // A class with virtual bases (Itanium §2.4): `empties` and `nvsize` describe it as a base, whose
  // virtual bases the most derived class places. As a complete object, a member or an array
  // element, it also has its virtual bases' empty subobjects, and its data ends at
  // `complete_dsize`, which a potentially-overlapping member keeps clear (#2542).
  bool virtual_bases = false;
  std::vector<EmptyPlacement> virtual_empties{};
  std::uint64_t complete_dsize = 0;
};

constexpr u8 over_width_bit_field_alignment(const Target& target, Compatibility mode, u8 width) {
  u8 alignment = 1;
  // Itanium §2.4 selects the largest integral POD allocation unit that fits the width.
  using enum Builtin;
  for (const auto type : {unsigned_char, unsigned_short, unsigned_int, unsigned_long_long, unsigned_int128}) {
    if (type == unsigned_int128 && mode == Compatibility::clang &&
        (target.operating_system == OperatingSystem::linux_ || target.object_format == ObjectFormat::wasm))
      continue;
    const auto layout = target[type];
    if (layout.size && layout.size * 8 <= width) alignment = std::max(alignment, layout.align);
  }
  return alignment;
}
// An unnamed bit-field of a type placed as `type` ([class.bit]/2), `width` bits wide (zero for
// `T : 0`), or `wide` bits when that is more than its type has.
constexpr Placed unnamed_bit_field_placed(Placed type, const Target& target, Compatibility mode, u8 width, u8 wide) {
  type.bit_width = width;
  type.wide_bit_width = wide;
  if (wide) type.wide_bit_alignment = over_width_bit_field_alignment(target, mode, wide);
  type.unnamed_bit_field = true;
  // GCC 16 applies the AAPCS64 rule on arm64 Darwin too; Clang, Darwin's compiler, does not.
  type.unnamed_alignment = target.unnamed_bit_field_alignment ||
                           (mode == Compatibility::gcc && target.architecture == Architecture::aarch64);
  return type;
}
// A scalar, pointer or reference member's.
constexpr Placed scalar_placed(std::uint64_t size, std::uint64_t align) { return {size, align, size, align, false, {}}; }
constexpr Placed array_placed(const Placed& e, std::uint64_t n,
                              std::uint64_t max_bytes = (std::uint64_t{1} << 63) - 1) {
  Placed out{0, e.align, 0, e.align, false, {}};
  std::uint64_t total = 0;
  if (e.overflow || !checked_mul_u64(e.size, n, total) || total > max_bytes) {
    out.overflow = true;
    return out;
  }
  out.size = out.nvsize = total;
  if (n == 0 || (e.empties.empty() && e.virtual_empties.empty())) return out;
  std::vector<EmptyPlacement> element = e.empties;
  element.insert(element.end(), e.virtual_empties.begin(), e.virtual_empties.end());
  out.empties.reserve(element.size());
  for (EmptyPlacement ep : element) {
    if (n > 1) {
      const std::uint64_t span = (n - 1) * e.size;
      if (!checked_add_u64(ep.max_offset, span, ep.max_offset)) {
        out.overflow = true;
        out.empties.clear();
        return out;
      }
      std::uint64_t inner_span = 0;
      if (!ep.dims.empty() && checked_mul_u64(ep.dims.front().first, ep.dims.front().second, inner_span) &&
          inner_span == e.size) {
        std::uint64_t merged = 0;
        if (checked_mul_u64(ep.dims.front().second, n, merged)) ep.dims.front().second = merged;
        else ep.dims.insert(ep.dims.begin(), {e.size, n});
      } else {
        ep.dims.insert(ep.dims.begin(), {e.size, n});
      }
    }
    out.empties.push_back(std::move(ep));
  }
  return out;
}
// A bit-field's storage within the bytes beginning at its member offset (little endian).
struct BitField {
  u8 shift = 0;
  u8 width = 0;
  constexpr explicit operator bool() const { return width != 0; }
  constexpr u32 bytes() const { return (u32(shift) + width + 7) / 8; }
  constexpr u64 mask() const { return width == 64 ? ~u64{0} : ((u64{1} << width) - 1) << shift; }
};

struct RecordLayout {
  std::uint64_t size = 1;
  std::uint64_t align = 1;
  std::uint64_t dsize = 0;
  std::uint64_t nvsize = 0;
  std::vector<std::uint64_t> base_offsets;  // the direct bases', in declaration order
  std::vector<std::uint64_t> virtual_base_offsets;  // the virtual bases', in the order given
  std::vector<std::uint64_t> offsets;       // the members', in declaration order
  std::vector<BitField> bit_fields;         // parallel to offsets, empty width for ordinary members
  Placed placed;                            // what it says of the class as a component
  bool overflow = false;
};

struct VirtualBasePlacement {
  std::uint32_t base;
  std::uint64_t offset;
  bool operator==(const VirtualBasePlacement&) const = default;
};

constexpr RecordLayout record_layout(std::span<const Placed> bases, std::span<const Placed> fields, bool union_, bool pod,
                                     std::uint32_t self, const Target* polymorphic_root = nullptr, u8 explicit_alignment = 0,
                                     std::uint64_t max_bytes = (std::uint64_t{1} << 63) - 1,
                                     std::span<const Placed> virtual_bases = {},
                                     std::span<const std::optional<VirtualBasePlacement>> embedded_virtuals = {}) {
  RecordLayout out;
  auto fail = [&]() -> RecordLayout {
    out.overflow = true;
    out.placed.overflow = true;
    return out;
  };
  std::uint64_t size = polymorphic_root ? polymorphic_root->pointer_size : 0;
  std::uint64_t align = polymorphic_root ? polymorphic_root->pointer_align : 1;
  std::uint64_t dsize = size;
  std::uint64_t overlapping_extent = 0;
  std::vector<EmptyPlacement> empties;
  // The empty subobjects `d` brings: a member's include its virtual bases'.
  auto brought = [](const Placed& d, bool base) {
    std::vector<std::span<const EmptyPlacement>> out{d.empties};
    if (!base) out.push_back(d.virtual_empties);
    return out;
  };
  auto conflicts = [&](const Placed& d, bool base, std::uint64_t at) {
    for (std::span<const EmptyPlacement> list : brought(d, base))
      for (const EmptyPlacement& ep : list)
        for (const EmptyPlacement& existing : empties)
          if (ep.overlaps(existing, at)) return true;
    return false;
  };
  auto place = [&](const Placed& d, bool base, std::uint64_t& placed_at) -> bool {
    if (d.overflow) return false;
    std::uint64_t a = base ? d.nvalign : d.align;
    const bool overlapping = base || d.potentially_overlapping;
    const bool empty = overlapping && d.empty;
    std::uint64_t at = 0;
    if (!empty || conflicts(d, base, 0)) {
      if (!checked_align_up_u64(dsize, a, at) || at > max_bytes) return false;
      while (conflicts(d, base, at)) {
        if (!checked_add_u64(at, a, at) || at > max_bytes) return false;
      }
    }
    for (std::span<const EmptyPlacement> list : brought(d, base))
      for (EmptyPlacement ep : list) {
        if (!checked_add_u64(ep.base, at, ep.base) || !checked_add_u64(ep.max_offset, at, ep.max_offset)) return false;
        empties.push_back(std::move(ep));
      }
    align = std::max(align, a);
    if (empty) {
      std::uint64_t end = 0;
      if (!checked_add_u64(at, d.size, end) || end > max_bytes) return false;
      size = std::max(size, end);
    } else {
      // A potentially-overlapping member of a class with virtual bases keeps them (#2542).
      std::uint64_t n = base ? d.nvsize : !d.potentially_overlapping ? d.size
                                         : d.virtual_bases ? d.complete_dsize : d.nvsize;
      std::uint64_t end = 0;
      if (!checked_add_u64(at, n, end) || end > max_bytes) return false;
      size = std::max(size, end);
      dsize = end;
    }
    if (d.potentially_overlapping) {
      std::uint64_t end = 0;
      if (!checked_add_u64(at, d.size, end) || end > max_bytes) return false;
      overlapping_extent = std::max(overlapping_extent, end);
    }
    placed_at = at;
    return true;
  };
  for (const Placed& b : bases) {
    std::uint64_t at = 0;
    if (!place(b, true, at)) return fail();
    out.base_offsets.push_back(at);
  }
  std::uint64_t next_byte = dsize;
  u8 next_rem = 0;
  for (const Placed& f : fields) {
    if (f.overflow) return fail();
    if (f.bit_width != 0 || f.unnamed_bit_field) {
      // Itanium §2.4 and the target C psABI: keep a bit-field in one aligned allocation unit of
      // its declared type. An ordinary member can start at the first whole byte after it.
      const auto field_alignment = f.wide_bit_width ? std::uint64_t(f.wide_bit_alignment) : f.align;
      const bool aligns_record = !f.unnamed_bit_field || f.unnamed_alignment || f.wide_bit_width;
      if (union_) {
        // [class.union], N3096 §6.7.2.1. Each arm starts at bit zero.
        // Only named fields consume an ordinal in the member tables.
        if (!f.unnamed_bit_field) {
          out.offsets.push_back(0);
          out.bit_fields.push_back({0, f.bit_width});
        }
        const std::uint64_t bits = f.wide_bit_width ? f.wide_bit_width : f.bit_width;
        const std::uint64_t bytes = (bits + 7) / 8;
        if (bytes > max_bytes) return fail();
        dsize = std::max(dsize, bytes);
        size = std::max(size, bytes);
        if (aligns_record) align = std::max(align, field_alignment);
        continue;
      }
      if (f.bit_width == 0) {  // `T : 0` starts a new allocation unit of T ([class.bit]/2)
        if (next_rem != 0) {
          if (!checked_add_u64(next_byte, 1, next_byte)) return fail();
          next_rem = 0;
        }
        if (!checked_align_up_u64(next_byte, field_alignment, next_byte) || next_byte > max_bytes) return fail();
        dsize = std::max(dsize, next_byte);
        size = std::max(size, dsize);
        if (aligns_record) align = std::max(align, field_alignment);
        continue;
      }
      const std::uint64_t unit_bit = (next_byte % field_alignment) * 8 + next_rem;
      if (f.wide_bit_width || unit_bit + f.bit_width > f.size * 8) {
        if (next_rem != 0) {
          if (!checked_add_u64(next_byte, 1, next_byte)) return fail();
          next_rem = 0;
        }
        if (!checked_align_up_u64(next_byte, field_alignment, next_byte) || next_byte > max_bytes) return fail();
      }
      if (!f.unnamed_bit_field) {
        out.offsets.push_back(next_byte);
        out.bit_fields.push_back({next_rem, f.bit_width});
      }
      const std::uint64_t total_bits = std::uint64_t(next_rem) + (f.wide_bit_width ? f.wide_bit_width : f.bit_width);
      if (!checked_add_u64(next_byte, total_bits / 8, next_byte)) return fail();
      next_rem = u8(total_bits % 8);
      if (!checked_add_u64(next_byte, next_rem ? 1 : 0, dsize) || dsize > max_bytes) return fail();
      size = std::max(size, dsize);
      if (aligns_record) align = std::max(align, field_alignment);
      continue;
    }
    out.bit_fields.push_back({});
    if (union_) {
      if (f.size > max_bytes) return fail();
      out.offsets.push_back(0);
      for (std::span<const EmptyPlacement> list : brought(f, false))
        for (const EmptyPlacement& ep : list) empties.push_back(ep);
      size = std::max(size, f.size);
      dsize = std::max(dsize, f.size);
      align = std::max(align, f.align);
      continue;
    }
    std::uint64_t at = 0;
    if (!place(f, false, at)) return fail();
    out.offsets.push_back(at);
    next_byte = dsize;
    next_rem = 0;
  }
  const bool empty = !polymorphic_root && std::ranges::all_of(bases, &Placed::empty) &&
      std::ranges::all_of(fields, [](const Placed& field) {
        // Itanium §1.1: a zero-width unnamed bit-field leaves a class empty.
        return (field.potentially_overlapping && field.empty) || (field.unnamed_bit_field && field.bit_width == 0);
      });
  std::uint64_t nvsize = size;
  const std::uint64_t nvalign = std::max(align, std::uint64_t(explicit_alignment));
  // Itanium §2.4: the virtual bases follow, in inheritance graph order, by the rules for bases.
  // Their empty subobjects belong to the class as a complete object only (#2542).
  const std::size_t nonvirtual_empties = empties.size();
  for (std::size_t i = 0; i < virtual_bases.size(); ++i) {
    std::uint64_t at = 0;
    if (!embedded_virtuals.empty() && embedded_virtuals[i]) {
      const auto [base, offset] = *embedded_virtuals[i];
      if (!checked_add_u64(out.base_offsets[base], offset, at) || at > max_bytes) return fail();
    } else if (!place(virtual_bases[i], true, at)) {
      return fail();
    }
    out.virtual_base_offsets.push_back(at);
  }
  std::vector<EmptyPlacement> virtual_empties(std::make_move_iterator(empties.begin() + std::ptrdiff_t(nonvirtual_empties)),
                                              std::make_move_iterator(empties.end()));
  empties.resize(nonvirtual_empties);
  const std::uint64_t complete_dsize = dsize;
  // Itanium §2.4 finalization preserves the extent of each complete member type.
  size = std::max(size, overlapping_extent);
  align = std::max(align, std::uint64_t(explicit_alignment));
  out.align = align;
  std::uint64_t final_size = align;
  if (size != 0 && (!checked_align_up_u64(size, align, final_size) || final_size > max_bytes)) return fail();
  if (final_size > max_bytes) return fail();
  out.size = final_size;
  out.dsize = pod ? out.size : dsize;
  out.nvsize = pod ? out.size : nvsize;
  if (empty) out.dsize = out.nvsize = 0;  // nothing a copy writes, nothing a member cannot share
  out.placed = {out.size, out.align, out.nvsize, virtual_bases.empty() ? out.align : nvalign, empty, std::move(empties)};
  if (empty) out.placed.empties.insert(out.placed.empties.begin(), EmptyPlacement{self, 0, 0, {}});
  if (!virtual_bases.empty()) {
    out.placed.virtual_bases = true;
    out.placed.virtual_empties = std::move(virtual_empties);
    out.placed.complete_dsize = complete_dsize;
  }
  return out;
}

// Itanium §2.4 for a class with virtual bases. `bases` are its direct bases in declaration order;
// `nonvirtual` the nonvirtual ones' indices in allocation order, the primary base first;
// `virtuals` its virtual bases in inheritance graph order, and `direct_virtual` the index there of
// each virtual direct base (-1 for a nonvirtual one). The result's `base_offsets` are in
// declaration order: a virtual base's is its offset in a complete object of the class.
constexpr RecordLayout virtual_base_record_layout(std::span<const Placed> bases, std::span<const std::uint32_t> nonvirtual,
                                                  std::span<const Placed> virtuals, std::span<const std::int32_t> direct_virtual,
                                                  std::span<const Placed> fields, std::uint32_t self, const Target* vptr,
                                                  u8 explicit_alignment, std::uint64_t max_bytes,
                                                  std::optional<std::uint32_t> virtual_primary = std::nullopt,
                                                  std::span<const std::optional<VirtualBasePlacement>> embedded_virtuals = {}) {
  std::vector<Placed> ordered;
  if (virtual_primary) ordered.push_back(virtuals[*virtual_primary]);
  for (std::uint32_t i : nonvirtual) ordered.push_back(bases[i]);
  std::vector<std::optional<VirtualBasePlacement>> placements;
  const std::size_t first_nonvirtual = virtual_primary.has_value();
  if (virtual_primary || !embedded_virtuals.empty()) {
    placements.resize(virtuals.size());
    for (std::size_t i = 0; i < embedded_virtuals.size(); ++i) {
      if (!embedded_virtuals[i]) continue;
      const auto [base, offset] = *embedded_virtuals[i];
      const auto position = std::ranges::find(nonvirtual, base) - nonvirtual.begin();
      placements[i] = VirtualBasePlacement{std::uint32_t(first_nonvirtual + std::size_t(position)), offset};
    }
    if (virtual_primary) placements[*virtual_primary] = VirtualBasePlacement{0, 0};
  }
  RecordLayout r = record_layout(ordered, fields, false, false, self, vptr, explicit_alignment, max_bytes, virtuals, placements);
  if (r.overflow) return r;
  std::vector<std::uint64_t> offsets(bases.size(), 0);
  for (std::size_t k = 0; k < nonvirtual.size(); ++k) offsets[nonvirtual[k]] = r.base_offsets[first_nonvirtual + k];
  for (std::size_t i = 0; i < bases.size(); ++i)
    if (direct_virtual[i] >= 0) offsets[i] = r.virtual_base_offsets[std::size_t(direct_virtual[i])];
  r.base_offsets = std::move(offsets);
  return r;
}

namespace detail {

struct LayoutEntry {
  Builtin b;
  BuiltinLayout l;
};

consteval std::array<BuiltinLayout, builtin_count> layouts(std::initializer_list<LayoutEntry> es) {
  std::array<BuiltinLayout, builtin_count> r{};
  for (auto e : es) r[std::to_underlying(e.b)] = e.l;
  return r;
}

// The types whose layout is the same on every target ycxx plans for (LP64).
consteval std::array<BuiltinLayout, builtin_count> lp64(std::initializer_list<LayoutEntry> rest) {
  using enum Builtin;
  constexpr auto binary16 = FloatFormat::binary16, binary32 = FloatFormat::binary32,
                 binary64 = FloatFormat::binary64, brain16 = FloatFormat::bfloat16;
  auto r = layouts({
      {nullptr_t, {8, 8}},
      {bool_, {1, 1}},
      {char_, {1, 1}}, {signed_char, {1, 1}}, {unsigned_char, {1, 1}},
      {wchar_t_, {4, 4}}, {char8_t_, {1, 1}}, {char16_t_, {2, 2}}, {char32_t_, {4, 4}},
      {short_, {2, 2}}, {unsigned_short, {2, 2}}, {int_, {4, 4}}, {unsigned_int, {4, 4}},
      {long_, {8, 8}}, {unsigned_long, {8, 8}}, {long_long, {8, 8}}, {unsigned_long_long, {8, 8}},
      // AAPCS64 §5.1 (quad-word integers) and the System V AMD64 psABI §3.1.2 (__int128).
      {int128, {16, 16}}, {unsigned_int128, {16, 16}},
      {float_, {4, 4, binary32}}, {double_, {8, 8, binary64}},
      {float16, {2, 2, binary16}}, {float32, {4, 4, binary32}}, {float64, {8, 8, binary64}},
      {bfloat16, {2, 2, brain16}},
      {meta_info, {8, 8}},
  });
  for (auto e : rest) r[std::to_underlying(e.b)] = e.l;
  return r;
}

// WebAssembly builtin layout for word width `word` (4 for wasm32 ILP32, 8 for wasm64 LP64).
// `_Float16` and `__bf16` are omitted because WebAssembly does not support them.
consteval std::array<BuiltinLayout, builtin_count> wasm(u8 word) {
  using enum Builtin;
  constexpr auto binary32 = FloatFormat::binary32, binary64 = FloatFormat::binary64,
                 binary128 = FloatFormat::binary128;
  return layouts({
      {nullptr_t, {word, word}},
      {bool_, {1, 1}},
      {char_, {1, 1}}, {signed_char, {1, 1}}, {unsigned_char, {1, 1}},
      {wchar_t_, {4, 4}}, {char8_t_, {1, 1}}, {char16_t_, {2, 2}}, {char32_t_, {4, 4}},
      {short_, {2, 2}}, {unsigned_short, {2, 2}}, {int_, {4, 4}}, {unsigned_int, {4, 4}},
      {long_, {word, word}}, {unsigned_long, {word, word}},
      {long_long, {8, 8}}, {unsigned_long_long, {8, 8}},
      {int128, {16, 16}}, {unsigned_int128, {16, 16}},
      {float_, {4, 4, binary32}}, {double_, {8, 8, binary64}},
      {long_double, {16, 16, binary128}},
      {float32, {4, 4, binary32}}, {float64, {8, 8, binary64}},
      {float128, {16, 16, binary128}},
      {meta_info, {word, word}},
  });
}

}  // namespace detail

// arm64-apple-darwin: `char` is signed and `long double` is `double` (Apple's ARM64 ABI); no
// binary128.
inline constexpr Target aarch64_darwin{
    .triple = "arm64-apple-darwin",
    .architecture = Architecture::aarch64,
    .operating_system = OperatingSystem::darwin,
    .object_format = ObjectFormat::macho,
    .layout = detail::lp64({{Builtin::long_double, {8, 8, FloatFormat::binary64}}}),
    .pointer_size = 8,
    .pointer_align = 8,
    .char_signed = true,
    .wchar_underlying = Builtin::int_,
    .char16_underlying = Builtin::unsigned_short,
    .char32_underlying = Builtin::unsigned_int,
    .size_type = Builtin::unsigned_long,
    .ptrdiff_type = Builtin::long_,
    .exact_width_int_types = {Builtin::signed_char, Builtin::short_, Builtin::int_, Builtin::long_long},
    .intmax_type = Builtin::long_,
    .intptr_type = Builtin::long_,
    .wint_type = Builtin::int_,
    .sig_atomic_type = Builtin::int_,
    .multiarch = {},
    .va_list = VaList::char_pointer,
    .call_triviality = CallTriviality::itanium,
    .apple_calls = true,
    .native_operations = std::to_underlying(NativeOperation::source_location_descriptor) |
                         std::to_underlying(NativeOperation::gnu_atomic8) |
                         std::to_underlying(NativeOperation::gnu_atomic16) |
                         std::to_underlying(NativeOperation::gnu_atomic32) |
                         std::to_underlying(NativeOperation::gnu_atomic64),
    .always_pic = true,
    .little_endian_unsigned_integers = true,
    .no_math_errno = true,
};

// x86_64-linux-gnu (System V): `long double` is the x87 80-bit format in 16 bytes.
inline constexpr Target x86_64_linux{
    .triple = "x86_64-pc-linux-gnu",
    .architecture = Architecture::x86_64,
    .operating_system = OperatingSystem::linux_,
    .object_format = ObjectFormat::elf,
    .layout = detail::lp64({{Builtin::long_double, {16, 16, FloatFormat::x87_extended}},
                            {Builtin::float128, {16, 16, FloatFormat::binary128}}}),
    .pointer_size = 8,
    .pointer_align = 8,
    .char_signed = true,
    .wchar_underlying = Builtin::int_,
    .char16_underlying = Builtin::unsigned_short,
    .char32_underlying = Builtin::unsigned_int,
    .size_type = Builtin::unsigned_long,
    .ptrdiff_type = Builtin::long_,
    .exact_width_int_types = {Builtin::signed_char, Builtin::short_, Builtin::int_, Builtin::long_},
    .intmax_type = Builtin::long_,
    .intptr_type = Builtin::long_,
    .wint_type = Builtin::unsigned_int,
    .sig_atomic_type = Builtin::int_,
    .multiarch = "x86_64-linux-gnu",
    .va_list = VaList::sysv_x86_64,
    .call_triviality = CallTriviality::itanium,
    .apple_calls = false,
    .native_operations = std::to_underlying(NativeOperation::derived_virtual_destructor) |
                         std::to_underlying(NativeOperation::hosted_trivial_class_throw) |
                         std::to_underlying(NativeOperation::peer_typed_dynamic_cast) |
                         std::to_underlying(NativeOperation::namespace_hidden_asm) |
                         std::to_underlying(NativeOperation::breakpoint_statement_asm) |
                         std::to_underlying(NativeOperation::source_location_descriptor) |
                         std::to_underlying(NativeOperation::gnu_atomic8) |
                         std::to_underlying(NativeOperation::gnu_atomic16) |
                         std::to_underlying(NativeOperation::gnu_atomic32) |
                         std::to_underlying(NativeOperation::gnu_atomic64),
    .little_endian_unsigned_integers = true,
};

// aarch64-linux-gnu (AAPCS64 with the Linux conventions): `char` is unsigned, `wchar_t` and `wint_t`
// are `unsigned int`, `long double` is binary128 in 16 bytes, and `va_list` is AAPCS64's record.
// Checked against GCC's aarch64-linux-gnu predefined macros and layouts. GNU atomics on the widths
// AArch64 accesses natively, as on arm64 Darwin (#2004). Code generation covers freestanding static
// executables (`-nostdlib`) and hosted ones, with exceptions, and the namespace-scope `.hidden`
// directive as on x86-64 Linux (#1991).
inline constexpr Target aarch64_linux{
    .triple = "aarch64-unknown-linux-gnu",
    .architecture = Architecture::aarch64,
    .operating_system = OperatingSystem::linux_,
    .object_format = ObjectFormat::elf,
    .layout = detail::lp64({{Builtin::long_double, {16, 16, FloatFormat::binary128}}}),
    .pointer_size = 8,
    .pointer_align = 8,
    .char_signed = false,
    .wchar_underlying = Builtin::unsigned_int,
    .char16_underlying = Builtin::unsigned_short,
    .char32_underlying = Builtin::unsigned_int,
    .size_type = Builtin::unsigned_long,
    .ptrdiff_type = Builtin::long_,
    .exact_width_int_types = {Builtin::signed_char, Builtin::short_, Builtin::int_, Builtin::long_},
    .intmax_type = Builtin::long_,
    .intptr_type = Builtin::long_,
    .wint_type = Builtin::unsigned_int,
    .sig_atomic_type = Builtin::int_,
    .multiarch = "aarch64-linux-gnu",
    .va_list = VaList::aapcs64,
    .call_triviality = CallTriviality::itanium,
    .apple_calls = false,
    .native_operations = std::to_underlying(NativeOperation::namespace_hidden_asm) |
                         std::to_underlying(NativeOperation::source_location_descriptor) |
                         std::to_underlying(NativeOperation::gnu_atomic8) |
                         std::to_underlying(NativeOperation::gnu_atomic16) |
                         std::to_underlying(NativeOperation::gnu_atomic32) |
                         std::to_underlying(NativeOperation::gnu_atomic64),
    .little_endian_unsigned_integers = true,
    .unnamed_bit_field_alignment = true,
};

// WebAssembly targets (docs/design/wasm-target.md, #2548, #2549): ILP32 on wasm32, LP64
// (Memory64) on wasm64, signed `char`/`wchar_t`/`wint_t`, binary128 `long double`, `va_list` as
// `void*`, and `long long` for `int64_t`/`intmax_t` on both widths. Single-threaded GNU atomics
// are always lock-free.
inline constexpr Target wasm32_unknown{
    .triple = "wasm32-unknown-unknown",
    .architecture = Architecture::wasm32,
    .operating_system = OperatingSystem::none,
    .object_format = ObjectFormat::wasm,
    .layout = detail::wasm(4),
    .pointer_size = 4,
    .pointer_align = 4,
    .char_signed = true,
    .wchar_underlying = Builtin::int_,
    .char16_underlying = Builtin::unsigned_short,
    .char32_underlying = Builtin::unsigned_int,
    .size_type = Builtin::unsigned_long,
    .ptrdiff_type = Builtin::long_,
    .exact_width_int_types = {Builtin::signed_char, Builtin::short_, Builtin::int_, Builtin::long_long},
    .intmax_type = Builtin::long_long,
    .intptr_type = Builtin::long_,
    .wint_type = Builtin::int_,
    .sig_atomic_type = Builtin::long_,
    .multiarch = {},
    .va_list = VaList::void_pointer,
    .call_triviality = CallTriviality::itanium,
    .apple_calls = false,
    .native_operations = std::to_underlying(NativeOperation::source_location_descriptor) |
                         std::to_underlying(NativeOperation::gnu_atomic8) |
                         std::to_underlying(NativeOperation::gnu_atomic16) |
                         std::to_underlying(NativeOperation::gnu_atomic32) |
                         std::to_underlying(NativeOperation::gnu_atomic64),
    .always_pic = false,
    .little_endian_unsigned_integers = true,
    .code_generation = true,
    .unnamed_bit_field_alignment = false,
    .default_new_alignment = 16,
    .threads = false,
    .no_math_errno = true,
    .pmf_virtual_bit_in_adj = true,
};

inline constexpr Target wasm32_wasip1{
    .triple = "wasm32-wasip1",
    .architecture = Architecture::wasm32,
    .operating_system = OperatingSystem::wasi,
    .object_format = ObjectFormat::wasm,
    .layout = detail::wasm(4),
    .pointer_size = 4,
    .pointer_align = 4,
    .char_signed = true,
    .wchar_underlying = Builtin::int_,
    .char16_underlying = Builtin::unsigned_short,
    .char32_underlying = Builtin::unsigned_int,
    .size_type = Builtin::unsigned_long,
    .ptrdiff_type = Builtin::long_,
    .exact_width_int_types = {Builtin::signed_char, Builtin::short_, Builtin::int_, Builtin::long_long},
    .intmax_type = Builtin::long_long,
    .intptr_type = Builtin::long_,
    .wint_type = Builtin::int_,
    .sig_atomic_type = Builtin::long_,
    .multiarch = "wasm32-wasip1",
    .va_list = VaList::void_pointer,
    .call_triviality = CallTriviality::itanium,
    .apple_calls = false,
    .native_operations = std::to_underlying(NativeOperation::source_location_descriptor) |
                         std::to_underlying(NativeOperation::gnu_atomic8) |
                         std::to_underlying(NativeOperation::gnu_atomic16) |
                         std::to_underlying(NativeOperation::gnu_atomic32) |
                         std::to_underlying(NativeOperation::gnu_atomic64),
    .always_pic = false,
    .little_endian_unsigned_integers = true,
    .code_generation = true,
    .unnamed_bit_field_alignment = false,
    .default_new_alignment = 16,
    .threads = false,
    .no_math_errno = true,
    .pmf_virtual_bit_in_adj = true,
};

inline constexpr Target wasm64_unknown{
    .triple = "wasm64-unknown-unknown",
    .architecture = Architecture::wasm64,
    .operating_system = OperatingSystem::none,
    .object_format = ObjectFormat::wasm,
    .layout = detail::wasm(8),
    .pointer_size = 8,
    .pointer_align = 8,
    .char_signed = true,
    .wchar_underlying = Builtin::int_,
    .char16_underlying = Builtin::unsigned_short,
    .char32_underlying = Builtin::unsigned_int,
    .size_type = Builtin::unsigned_long,
    .ptrdiff_type = Builtin::long_,
    .exact_width_int_types = {Builtin::signed_char, Builtin::short_, Builtin::int_, Builtin::long_long},
    .intmax_type = Builtin::long_long,
    .intptr_type = Builtin::long_,
    .wint_type = Builtin::int_,
    .sig_atomic_type = Builtin::long_,
    .multiarch = {},
    .va_list = VaList::void_pointer,
    .call_triviality = CallTriviality::itanium,
    .apple_calls = false,
    .native_operations = std::to_underlying(NativeOperation::source_location_descriptor) |
                         std::to_underlying(NativeOperation::gnu_atomic8) |
                         std::to_underlying(NativeOperation::gnu_atomic16) |
                         std::to_underlying(NativeOperation::gnu_atomic32) |
                         std::to_underlying(NativeOperation::gnu_atomic64),
    .always_pic = false,
    .little_endian_unsigned_integers = true,
    .code_generation = true,
    .unnamed_bit_field_alignment = false,
    .default_new_alignment = 16,
    .threads = false,
    .no_math_errno = true,
    .pmf_virtual_bit_in_adj = true,
};

inline constexpr Target wasm64_wasip1{
    .triple = "wasm64-wasip1",
    .architecture = Architecture::wasm64,
    .operating_system = OperatingSystem::wasi,
    .object_format = ObjectFormat::wasm,
    .layout = detail::wasm(8),
    .pointer_size = 8,
    .pointer_align = 8,
    .char_signed = true,
    .wchar_underlying = Builtin::int_,
    .char16_underlying = Builtin::unsigned_short,
    .char32_underlying = Builtin::unsigned_int,
    .size_type = Builtin::unsigned_long,
    .ptrdiff_type = Builtin::long_,
    .exact_width_int_types = {Builtin::signed_char, Builtin::short_, Builtin::int_, Builtin::long_long},
    .intmax_type = Builtin::long_long,
    .intptr_type = Builtin::long_,
    .wint_type = Builtin::int_,
    .sig_atomic_type = Builtin::long_,
    .multiarch = "wasm64-wasip1",
    .va_list = VaList::void_pointer,
    .call_triviality = CallTriviality::itanium,
    .apple_calls = false,
    .native_operations = std::to_underlying(NativeOperation::source_location_descriptor) |
                         std::to_underlying(NativeOperation::gnu_atomic8) |
                         std::to_underlying(NativeOperation::gnu_atomic16) |
                         std::to_underlying(NativeOperation::gnu_atomic32) |
                         std::to_underlying(NativeOperation::gnu_atomic64),
    .always_pic = false,
    .little_endian_unsigned_integers = true,
    .code_generation = true,
    .unnamed_bit_field_alignment = false,
    .default_new_alignment = 16,
    .threads = false,
    .no_math_errno = true,
    .pmf_virtual_bit_in_adj = true,
};

inline constexpr std::array<const Target*, 7> supported_targets = {
    &x86_64_linux,
    &aarch64_linux,
    &aarch64_darwin,
    &wasm32_unknown,
    &wasm32_wasip1,
    &wasm64_unknown,
    &wasm64_wasip1,
};

inline constexpr std::array<std::string_view, 9> supported_target_triples = {
    x86_64_linux.triple,
    "x86_64-unknown-linux-ycxx",
    aarch64_linux.triple,
    "aarch64-unknown-linux-ycxx",
    aarch64_darwin.triple,
    wasm32_unknown.triple,
    wasm32_wasip1.triple,
    wasm64_unknown.triple,
    wasm64_wasip1.triple,
};

constexpr TargetEnvironment default_environment(const Target& t) noexcept {
  switch (t.operating_system) {
    case OperatingSystem::linux_: return TargetEnvironment::gnu;
    case OperatingSystem::darwin: return TargetEnvironment::darwin;
    case OperatingSystem::wasi: return TargetEnvironment::wasip1;
    case OperatingSystem::none: return TargetEnvironment::none;
  }
  std::unreachable();
}

struct TargetSpec {
  const Target* target = nullptr;
  TargetEnvironment environment = TargetEnvironment::none;
  TargetVersion version{};
  bool deprecated_triple = false;

  constexpr bool operator==(const TargetSpec&) const = default;
};

enum class TargetParseErrorKind : u8 { unknown_target, invalid_version, version_not_supported };

struct TargetParseError {
  TargetParseErrorKind kind = TargetParseErrorKind::unknown_target;
  std::string message;
  std::string help;
};

inline std::string format_supported_targets() {
  std::string out;
  for (std::size_t i = 0; i < supported_target_triples.size(); ++i) {
    if (i > 0) out += (i + 1 == supported_target_triples.size()) ? " or " : ", ";
    out.push_back('\'');
    out += supported_target_triples[i];
    out.push_back('\'');
  }
  return out;
}

inline std::string format_target_spec(const TargetSpec& spec) {
  if (!spec.target) return {};
  if (spec.target->operating_system == OperatingSystem::linux_) {
    if (spec.environment == TargetEnvironment::ycxx) {
      return spec.target->architecture == Architecture::x86_64 ? "x86_64-unknown-linux-ycxx"
                                                               : "aarch64-unknown-linux-ycxx";
    }
    if (!spec.version.empty()) return std::format("{}.{}", spec.target->triple, spec.version.format());
    return std::string(spec.target->triple);
  }
  if (spec.target->operating_system == OperatingSystem::darwin) {
    if (!spec.version.empty()) return std::format("arm64-apple-macos{}", spec.version.format());
    return std::string(spec.target->triple);
  }
  return std::string(spec.target->triple);
}

constexpr bool is_deprecated_target_triple(std::string_view triple) noexcept {
  return triple == "wasm32-wasi" || triple == "wasm32-unknown-wasi" ||
         triple == "wasm64-wasi" || triple == "wasm64-unknown-wasi";
}

namespace detail {

constexpr std::optional<u16> parse_u16_digits(std::string_view s) noexcept {
  if (s.empty()) return std::nullopt;
  std::uint32_t v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return std::nullopt;
    v = v * 10u + static_cast<std::uint32_t>(c - '0');
    if (v > 65535u) return std::nullopt;
  }
  return static_cast<u16>(v);
}

// Parse `MAJOR[.MINOR[.PATCH]]`. When `require_minor` is true, at least two components are required.
constexpr std::optional<TargetVersion> parse_dotted_version(std::string_view s, bool require_minor) noexcept {
  if (s.empty()) return std::nullopt;
  const std::size_t dot1 = s.find('.');
  if (dot1 == std::string_view::npos) {
    if (require_minor) return std::nullopt;
    auto maj = parse_u16_digits(s);
    if (!maj) return std::nullopt;
    return TargetVersion{*maj, 0, 0};
  }
  auto maj = parse_u16_digits(s.substr(0, dot1));
  if (!maj) return std::nullopt;
  const std::string_view rest1 = s.substr(dot1 + 1);
  const std::size_t dot2 = rest1.find('.');
  if (dot2 == std::string_view::npos) {
    auto min = parse_u16_digits(rest1);
    if (!min) return std::nullopt;
    return TargetVersion{*maj, *min, 0};
  }
  auto min = parse_u16_digits(rest1.substr(0, dot2));
  auto pat = parse_u16_digits(rest1.substr(dot2 + 1));
  if (!min || !pat) return std::nullopt;
  return TargetVersion{*maj, *min, *pat};
}

}  // namespace detail

inline std::expected<TargetSpec, TargetParseError> parse_target(std::string_view triple) {
  auto unknown = [&]() -> std::unexpected<TargetParseError> {
    return std::unexpected(TargetParseError{
        TargetParseErrorKind::unknown_target,
        std::format("unsupported target '{}'", triple),
        std::format("use {} (or run '--print-targets')", format_supported_targets()),
    });
  };
  auto bad_ver = [&](std::string msg, std::string help) -> std::unexpected<TargetParseError> {
    return std::unexpected(TargetParseError{TargetParseErrorKind::invalid_version, std::move(msg), std::move(help)});
  };
  auto no_ver = [&](std::string_view base) -> std::unexpected<TargetParseError> {
    return std::unexpected(TargetParseError{
        TargetParseErrorKind::version_not_supported,
        std::format("target '{}' does not support a version suffix", triple),
        std::format("use '{}' without a version suffix", base),
    });
  };

  // Linux zero-libc static environments (`*-linux-ycxx`).
  for (std::string_view prefix : {"x86_64-unknown-linux-ycxx", "x86_64-pc-linux-ycxx", "x86_64-linux-ycxx"}) {
    if (triple == prefix) return TargetSpec{&x86_64_linux, TargetEnvironment::ycxx, {}, false};
    if (triple.starts_with(prefix) && triple[prefix.size()] == '.') return no_ver("x86_64-unknown-linux-ycxx");
  }
  for (std::string_view prefix : {"aarch64-unknown-linux-ycxx", "aarch64-linux-ycxx"}) {
    if (triple == prefix) return TargetSpec{&aarch64_linux, TargetEnvironment::ycxx, {}, false};
    if (triple.starts_with(prefix) && triple[prefix.size()] == '.') return no_ver("aarch64-unknown-linux-ycxx");
  }

  // Linux glibc targets with optional `.MAJOR.MINOR[.PATCH]` version suffix.
  auto check_linux_gnu = [&](std::initializer_list<std::string_view> prefixes,
                             const Target& target) -> std::optional<std::expected<TargetSpec, TargetParseError>> {
    for (std::string_view prefix : prefixes) {
      if (triple == prefix) return TargetSpec{&target, TargetEnvironment::gnu, {}, false};
      if (triple.starts_with(prefix) && triple[prefix.size()] == '.') {
        const std::string_view ver_str = triple.substr(prefix.size() + 1);
        auto ver = detail::parse_dotted_version(ver_str, true);
        if (!ver || ver->major < 2) {
          return bad_ver(std::format("invalid glibc version '{}' in target '{}'", ver_str, triple),
                         std::format("use a glibc version such as '{}.2.28' or '{}.2.34'", prefix, prefix));
        }
        return TargetSpec{&target, TargetEnvironment::gnu, *ver, false};
      }
    }
    return std::nullopt;
  };
  if (auto r = check_linux_gnu({"x86_64-pc-linux-gnu", "x86_64-unknown-linux-gnu", "x86_64-linux-gnu"}, x86_64_linux))
    return *r;
  if (auto r = check_linux_gnu({"aarch64-unknown-linux-gnu", "aarch64-linux-gnu"}, aarch64_linux)) return *r;

  // Apple arm64 Darwin / macOS targets with optional version suffix.
  for (std::string_view prefix : {"arm64-apple-macosx", "aarch64-apple-macosx", "arm64-apple-macos",
                                  "aarch64-apple-macos"}) {
    if (triple == prefix) return TargetSpec{&aarch64_darwin, TargetEnvironment::darwin, {}, false};
    if (triple.starts_with(prefix)) {
      const std::string_view ver_str = triple.substr(prefix.size());
      auto ver = detail::parse_dotted_version(ver_str, false);
      if (!ver || ver->major < 11 || ver->minor > 99 || ver->patch > 99) {
        return bad_ver(std::format("invalid macOS version '{}' in target '{}'", ver_str, triple),
                       "use a macOS 11+ version for arm64 Darwin, such as 'arm64-apple-macos13.0' or 'arm64-apple-macos14'");
      }
      return TargetSpec{&aarch64_darwin, TargetEnvironment::darwin, *ver, false};
    }
  }
  for (std::string_view prefix : {"arm64-apple-darwin", "aarch64-apple-darwin"}) {
    if (triple == prefix) return TargetSpec{&aarch64_darwin, TargetEnvironment::darwin, {}, false};
    if (triple.starts_with(prefix)) {
      const std::string_view ver_str = triple.substr(prefix.size());
      auto ver = detail::parse_dotted_version(ver_str, false);
      if (!ver || ver->major < 20 || ver->minor > 99 || ver->patch > 99) {
        return bad_ver(std::format("invalid Darwin version '{}' in target '{}'", ver_str, triple),
                       "use Darwin 20+ for arm64 (for example 'arm64-apple-darwin23' for macOS 14.0)");
      }
      return TargetSpec{&aarch64_darwin, TargetEnvironment::darwin,
                        TargetVersion{static_cast<u16>(ver->major - 9u), ver->minor, ver->patch}, false};
    }
  }

  // WebAssembly targets (freestanding and WASI Preview 1).
  if (triple == "wasm32" || triple == "wasm32-unknown-unknown")
    return TargetSpec{&wasm32_unknown, TargetEnvironment::none, {}, false};
  if (triple == "wasm32-wasip1" || triple == "wasm32-unknown-wasip1" || triple == "wasm32-wasi" ||
      triple == "wasm32-unknown-wasi")
    return TargetSpec{&wasm32_wasip1, TargetEnvironment::wasip1, {}, is_deprecated_target_triple(triple)};
  if (triple == "wasm64" || triple == "wasm64-unknown-unknown")
    return TargetSpec{&wasm64_unknown, TargetEnvironment::none, {}, false};
  if (triple == "wasm64-wasip1" || triple == "wasm64-unknown-wasip1" || triple == "wasm64-wasi" ||
      triple == "wasm64-unknown-wasi")
    return TargetSpec{&wasm64_wasip1, TargetEnvironment::wasip1, {}, is_deprecated_target_triple(triple)};

  for (std::string_view base : {"wasm32-unknown-unknown", "wasm32-wasip1", "wasm64-unknown-unknown", "wasm64-wasip1"}) {
    if (triple.starts_with(base) && triple[base.size()] == '.') return no_ver(base);
  }
  return unknown();
}

constexpr const Target* target_for_triple(std::string_view triple) {
  for (const Target* target : supported_targets) {
    if (triple == target->triple || (!target->multiarch.empty() && triple == target->multiarch)) return target;
  }
  if (triple == "x86_64-unknown-linux-gnu" || triple == "x86_64-unknown-linux-ycxx" ||
      triple == "x86_64-pc-linux-ycxx" || triple == "x86_64-linux-ycxx")
    return &x86_64_linux;
  if (triple == "aarch64-unknown-linux-ycxx" || triple == "aarch64-linux-ycxx") return &aarch64_linux;
  if (triple == "aarch64-apple-darwin" || triple == "arm64-apple-macos" || triple == "aarch64-apple-macos" ||
      triple == "arm64-apple-macosx" || triple == "aarch64-apple-macosx")
    return &aarch64_darwin;
  if (triple == "wasm32") return &wasm32_unknown;
  if (triple == "wasm32-wasi" || triple == "wasm32-unknown-wasip1" || triple == "wasm32-unknown-wasi")
    return &wasm32_wasip1;
  if (triple == "wasm64") return &wasm64_unknown;
  if (triple == "wasm64-wasi" || triple == "wasm64-unknown-wasip1" || triple == "wasm64-unknown-wasi")
    return &wasm64_wasip1;
  return nullptr;
}

}  // namespace ycxx::ast
