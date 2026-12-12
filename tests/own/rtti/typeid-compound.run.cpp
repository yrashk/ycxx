// CHECKS: function function-pointer noexcept-pointer qualified-pointer pointer-chain enum
// CHECKS: local-enum array member-pointer pbase-fields member-fields distinct constant-address
// CHECKS: template closure
#include "../coverage-checks.h"
// [expr.typeid]/4, /5, [type.info]: typeid of enumeration, array, function, pointer and pointer to
// data member types. Their descriptors are the Itanium C++ ABI's (§2.9.5): `__enum_type_info`,
// `__array_type_info`, `__function_type_info`, and `__pointer_type_info` and
// `__pointer_to_member_type_info`, whose `__flags` hold the pointee's qualifiers and
// `__noexcept_mask`, and whose `__pointee` (and `__context`) name the other descriptors.
#include <typeinfo>

struct Plain { int value; };
enum Color { red };
enum class Small : char { one };
namespace {
enum Hidden { hidden };
}

using Callback = int (*)(int, int);
constexpr const std::type_info* callback_info = &typeid(Callback);
static_assert(typeid(int(int)) == typeid(int(int)));
static_assert(&typeid(Plain*) == &typeid(Plain* const));

static bool same(const char* a, const char* b) {
  while (*a && *a == *b) {
    ++a;
    ++b;
  }
  return *a == *b;
}

// §2.9.5: the fields of a `__pbase_type_info` after `std::type_info`'s.
struct PointerFields {
  const void* table;
  const char* name;
  unsigned flags;
  const std::type_info* pointee;
  const std::type_info* context;  // a pointer to member's only
};
static const PointerFields& fields(const std::type_info& info) {
  return *reinterpret_cast<const PointerFields*>(&info);
}

int add(int a, int b) { return a + b; }
void quiet() noexcept {}
template <class T> const std::type_info& pointer_to() { return typeid(T*); }

using Coverage = ycxx_test::Checks<15>;

static int exercise(Coverage& checks) {
  checks.check("function", same(typeid(int(int, int)).name(), "FiiiE") && typeid(add) == typeid(int(int, int)) &&
                               same(typeid(void() noexcept).name(), "DoFvvE") &&
                               typeid(void()) != typeid(void() noexcept) && same(typeid(int(&)(int)).name(), "FiiE") &&
                               same(typeid(void(int, ...)).name(), "FvizE"));
  checks.check("function-pointer", same(typeid(Callback).name(), "PFiiiE") && typeid(&add) == typeid(Callback) &&
                                       *fields(typeid(Callback)).pointee == typeid(int(int, int)));
  checks.check("noexcept-pointer", same(typeid(&quiet).name(), "PDoFvvE") &&
                                       fields(typeid(&quiet)).flags == 0x40 &&
                                       *fields(typeid(&quiet)).pointee == typeid(void()));
  checks.check("qualified-pointer", same(typeid(volatile int*).name(), "PVi") &&
                                        same(typeid(const volatile char*).name(), "PVKc") &&
                                        same(typeid(const Plain*).name(), "PK5Plain") &&
                                        typeid(volatile int*) != typeid(int*));
  checks.check("pointer-chain", same(typeid(int**).name(), "PPi") && same(typeid(const int* const*).name(), "PKPKi") &&
                                    *fields(typeid(int**)).pointee == typeid(int*) &&
                                    *fields(typeid(Plain**)).pointee == typeid(Plain*) &&
                                    *fields(typeid(Plain*)).pointee == typeid(Plain) &&
                                    same(typeid(void (**)()).name(), "PPFvvE"));
  checks.check("enum", same(typeid(Color).name(), "5Color") && same(typeid(Small).name(), "5Small") &&
                           typeid(red) == typeid(Color) && typeid(Color*) != typeid(Small*) &&
                           *fields(typeid(Color*)).pointee == typeid(Color));
  checks.check("local-enum", typeid(hidden) == typeid(Hidden) && typeid(Hidden) != typeid(Color) &&
                                 *fields(typeid(const Hidden*)).pointee == typeid(Hidden));
  int numbers[3] = {};
  checks.check("array", same(typeid(int[3]).name(), "A3_i") && typeid(numbers) == typeid(int[3]) &&
                            same(typeid(int[]).name(), "A_i") && same(typeid(Plain[2][4]).name(), "A2_A4_5Plain") &&
                            same(typeid(int(*)[3]).name(), "PA3_i") && typeid(int[3]) != typeid(int[4]));
  checks.check("member-pointer", same(typeid(int Plain::*).name(), "M5Plaini") &&
                                     typeid(&Plain::value) == typeid(int Plain::*) &&
                                     same(typeid(const int Plain::*).name(), "M5PlainKi") &&
                                     same(typeid(Callback Plain::*).name(), "M5PlainPFiiiE"));
  const PointerFields& qualified = fields(typeid(const volatile int*));
  checks.check("pbase-fields", qualified.flags == 3 && *qualified.pointee == typeid(int) &&
                                   fields(typeid(const int* const*)).flags == 1 &&
                                   fields(typeid(int(*)[3])).flags == 0 &&
                                   *fields(typeid(int(*)[3])).pointee == typeid(int[3]));
  const PointerFields& member = fields(typeid(const int Plain::*));
  checks.check("member-fields", member.flags == 1 && *member.pointee == typeid(int) && *member.context == typeid(Plain) &&
                                    *fields(typeid(Callback Plain::*)).pointee == typeid(Callback));
  checks.check("distinct", typeid(int*) != typeid(int[1]) && typeid(int(int)) != typeid(int (*)(int)) &&
                               typeid(Color) != typeid(int) && typeid(Small) != typeid(char));
  checks.check("constant-address", callback_info == &typeid(int (*)(int, int)));
  checks.check("template", &pointer_to<Color>() == &typeid(Color*) && &pointer_to<int(int, int)>() == callback_info &&
                               &pointer_to<int[3]>() == &typeid(int(*)[3]));
  auto closure = [](int value) { return value; };
  checks.check("closure", pointer_to<decltype(closure)>() == typeid(decltype(closure)*) &&
                              *fields(typeid(decltype(closure)*)).pointee == typeid(closure));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
