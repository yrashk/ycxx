// The other side of conditional-signature-args.run.cpp, compiled by Clang: declarations only, so
// every call below names a specialization defined by the test's object.
using size_t = decltype(sizeof 0);
inline constexpr size_t dynamic_extent = size_t(-1);
template <class T, size_t E> struct sp { static constexpr size_t extent = E; };

template <class T, size_t E> sp<char, (E > 2 ? E : 2)> at_least(sp<T, E>);
template <class T, size_t E> sp<T, (E == dynamic_extent ? E : sizeof(T) * E)> bytes(sp<T, E>);
template <class T, size_t E> sp<T, (E != 0 ? alignof(T) : dynamic_extent)> aligned(sp<T, E>);
template <class T, size_t E> sp<T, (E < 4 && sizeof(T) > 1 ? 1 : 2)> both(sp<T, E>);

int peer() {
  if (at_least(sp<int, 1>{}).extent != 2 || at_least(sp<int, 9>{}).extent != 9) return 11;
  if (bytes(sp<int, 3>{}).extent != 12 || bytes(sp<int, dynamic_extent>{}).extent != dynamic_extent) return 12;
  if (aligned(sp<double, 1>{}).extent != alignof(double) || aligned(sp<double, 0>{}).extent != dynamic_extent) return 13;
  if (both(sp<short, 2>{}).extent != 1 || both(sp<char, 2>{}).extent != 2) return 14;
  return 0;
}
