// [temp.inst], [temp.res]: substituting a function template parameter type that names a member
// type inherited from a base class of a class template specialization (the shape of
// std::iter_value_t<_Ip>& in libycxx's heap sift helpers).
template <class T>
struct BaseTraits {
  using value_type = T;
};

template <class T>
struct DerivedTraits : BaseTraits<T> {};

template <class T>
struct DerivedTraits<T*> : BaseTraits<T> {};

template <class It>
using elem_t = typename DerivedTraits<It>::value_type;

template <class It>
constexpr void swap_with_elem(It ptr, elem_t<It>& value) {
  elem_t<It> old = *ptr;
  *ptr = value;
  value = old;
}

constexpr int test_const() {
  int arr[3] = {10, 20, 30};
  int v = 99;
  swap_with_elem(arr + 1, v);
  return arr[1] == 99 && v == 20 ? 0 : 1;
}
static_assert(test_const() == 0);

int main() {
  int arr[3] = {1, 2, 3};
  int v = 42;
  swap_with_elem(arr, v);
  if (arr[0] != 42 || v != 1) return 1;
  return 0;
}
