// [temp.param]/13, [temp.arg.nontype]/4: symbols that name a value of a class declared in a
// hidden namespace. GCC 16.2 and Clang 23.1 make the parameter object, the function template
// specialization and the static data member hidden; ycxx refuses them in native output.
// XFAIL: ycxx hidden symbols for class values of attributed classes (#317)
// EXIT: 0
namespace [[gnu::visibility("hidden")]] lib {
struct Value { long num; long den; bool ok; };
}

template <lib::Value V> const lib::Value* address() { return &V; }
template <lib::Value V> struct Counter { static inline int count = 0; };

int main() {
  const lib::Value* first = address<lib::Value{1, 2, true}>();
  const lib::Value* second = address<lib::Value{1, 2, true}>();
  ++Counter<lib::Value{3, 4, true}>::count;
  return first == second && first->den == 2 && Counter<lib::Value{3, 4, true}>::count == 1 ? 0 : 1;
}
