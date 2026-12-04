// [temp.dep.constexpr]/3, [expr.alignof], [expr.sizeof], [temp.arg.nontype], #2156: `alignof(T)`
// and `sizeof(T)` as template arguments in declarations: a concept-id in a concept's definition
// (libycxx's core/ptrtag.hpp), a default template argument, an alias and a function signature.
using size_t = decltype(sizeof(0));

template <class T, size_t A>
concept Aligned = A >= 4;
template <class T>
concept Pointee = requires { alignof(T); } && Aligned<T, alignof(T)>;

template <class T, size_t N = sizeof(T)>
struct Bytes {
  static constexpr size_t value = N;
};
template <class T>
using Alignment = Bytes<T, alignof(T)>;

template <class T>
size_t measured(Bytes<T, sizeof(T)>*) { return sizeof(T); }
template <class T>
size_t measured(Bytes<T, alignof(T) + 1>*) { return 0; }

static_assert(Pointee<int>);
static_assert(!Pointee<char>);
static_assert(!Pointee<void>);
static_assert(Bytes<long>::value == sizeof(long));
static_assert(Alignment<double>::value == alignof(double));

struct Wide {
  alignas(16) char c;
};
static_assert(Pointee<Wide> && Alignment<Wide>::value == 16);

int main() {
  if (measured(static_cast<Bytes<short>*>(nullptr)) != sizeof(short)) return 1;
  if (measured<char>(static_cast<Bytes<char, 2>*>(nullptr)) != 0) return 2;
  return Bytes<char[3]>::value == 3 ? 0 : 3;
}
