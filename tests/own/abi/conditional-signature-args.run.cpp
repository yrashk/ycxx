// #209: function templates whose signatures hold a value-dependent conditional template argument
// with dependent alternatives, mangled `X qu <condition> <then> <else> E` (Itanium C++ ABI
// §5.1.6): a template parameter, a named variable `L_Z <encoding> E`, `sizeof(T)` (`st <type>`)
// and arithmetic. The Clang peer only declares the templates, so its calls link against the
// specializations this object defines. Only forms where Clang and GCC agree, since the GCC oracle
// links this test with the Clang peer too: GCC inverts the condition of `as_bytes` in `<span>`
// (`gcc-conditional-argument-inversion` in docs/compatibility.toml), which
// tests/daemon/compatibility.py checks per mode.
// PEER: conditional-signature-args-peer.cpp
// EXIT: 0
using size_t = decltype(sizeof 0);
inline constexpr size_t dynamic_extent = size_t(-1);
template <class T, size_t E> struct sp { static constexpr size_t extent = E; };

template <class T, size_t E> sp<char, (E > 2 ? E : 2)> at_least(sp<T, E>) { return {}; }
template <class T, size_t E> sp<T, (E == dynamic_extent ? E : sizeof(T) * E)> bytes(sp<T, E>) { return {}; }
template <class T, size_t E> sp<T, (E != 0 ? alignof(T) : dynamic_extent)> aligned(sp<T, E>) { return {}; }
template <class T, size_t E> sp<T, (E < 4 && sizeof(T) > 1 ? 1 : 2)> both(sp<T, E>) { return {}; }

int peer();

int main() {
  if (at_least(sp<int, 1>{}).extent != 2 || at_least(sp<int, 9>{}).extent != 9) return 1;
  if (bytes(sp<int, 3>{}).extent != 12 || bytes(sp<int, dynamic_extent>{}).extent != dynamic_extent) return 2;
  if (aligned(sp<double, 1>{}).extent != alignof(double) || aligned(sp<double, 0>{}).extent != dynamic_extent) return 3;
  if (both(sp<short, 2>{}).extent != 1 || both(sp<char, 2>{}).extent != 2) return 4;
  return peer();
}
