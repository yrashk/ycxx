// CHECKS: calls-1 bytes-0 value-0x01020305 reinterpret-cast-bytes qualified level
// CHECKS: reinterpret-cast-null-null first reinterpret-cast-first callable reinterpret-cast-int
// CHECKS: reinterpret-cast-value reinterpret-cast calls-1-2 value-negative-1 low xvalue
// CHECKS: destroyed-0 destroyed-1
#include "../coverage-checks.h"
// #199, [expr.reinterpret.cast]/2,6,7,8,11: object and function pointer conversions, the
// identity conversions and glvalue conversions keep the address and the object, and evaluate
// the operand once. The byte views assume a little-endian target, which every ycxx target is.
// EXIT: 0
int answer(int x) { return x + 40; }

int* counted(int* p, int& calls) {
  ++calls;
  return p;
}

int& counted_ref(int& r, int& calls) {
  ++calls;
  return r;
}

struct Pair { int first; int second; };
enum Color { red = 3 };

int destroyed = 0;
struct Holder {
  int value = 5;
  ~Holder() { ++destroyed; }
};

using Coverage = ycxx_test::Checks<19>;

static int exercise(Coverage& checks) {
  int value = 0x01020304;
  int calls = 0;
  char* bytes = reinterpret_cast<char*>(counted(&value, calls));
  checks.fail_if("calls-1", (calls != 1 || static_cast<void*>(bytes) != &value) ? true : false);
  checks.fail_if("bytes-0", (bytes[0] != 4 || bytes[3] != 1) ? true : false);
  bytes[0] = 5;
  checks.fail_if("value-0x01020305", (value != 0x01020305) ? true : false);
  // [expr.reinterpret.cast]/7: converting back yields the original pointer value.
  checks.fail_if("reinterpret-cast-bytes", (reinterpret_cast<int*>(bytes) != &value) ? true : false);

  const volatile int* qualified = reinterpret_cast<const volatile int*>(bytes);
  checks.fail_if("qualified", (qualified != &value) ? true : false);
  const char* const* level = reinterpret_cast<const char* const*>(&bytes);
  checks.fail_if("level", (*level != bytes) ? true : false);

  int* null = nullptr;
  checks.fail_if("reinterpret-cast-null-null", (reinterpret_cast<double*>(null) != nullptr) ? true : false);

  Pair pair{3, 4};
  int* first = reinterpret_cast<int*>(&pair);
  checks.fail_if("first", (first != &pair.first || *first != 3) ? true : false);
  checks.fail_if("reinterpret-cast-first", (reinterpret_cast<Pair*>(first) != &pair) ? true : false);

  // /6: a function pointer converted back calls the original function.
  using Opaque = void (*)();
  Opaque opaque = reinterpret_cast<Opaque>(&answer);
  int (*callable)(int) = reinterpret_cast<int (*)(int)>(opaque);
  checks.fail_if("callable", (callable(2) != 42) ? true : false);
  // /8: conditionally supported, and supported on every ycxx target.
  void* code = reinterpret_cast<void*>(&answer);
  checks.fail_if("reinterpret-cast-int", (reinterpret_cast<int (*)(int)>(code)(1) != 41) ? true : false);

  // /2: a value of integral, enumeration or pointer type converts to its own type.
  checks.fail_if("reinterpret-cast-value", (reinterpret_cast<int>(value) != value || reinterpret_cast<Color>(red) != red) ? true : false);
  checks.fail_if("reinterpret-cast", (reinterpret_cast<int*>(&value) != &value) ? true : false);

  // /11: a glvalue names the same object through another type.
  calls = 0;
  unsigned& as_unsigned = reinterpret_cast<unsigned&>(counted_ref(value, calls));
  checks.fail_if("calls-1-2", (calls != 1 || &as_unsigned != reinterpret_cast<unsigned*>(&value)) ? true : false);
  as_unsigned = 0xffffffffu;
  checks.fail_if("value-negative-1", (value != -1) ? true : false);
  const char& low = reinterpret_cast<const char&>(pair.second);
  checks.fail_if("low", (low != 4) ? true : false);
  unsigned&& xvalue = reinterpret_cast<unsigned&&>(value);
  checks.fail_if("xvalue", (&xvalue != &as_unsigned) ? true : false);

  // [class.temporary]/6: the cast of a glvalue subobject of a temporary extends its lifetime.
  {
    unsigned&& extended = reinterpret_cast<unsigned&&>(Holder().value);
    checks.fail_if("destroyed-0", (destroyed != 0 || extended != 5u) ? true : false);
  }
  checks.fail_if("destroyed-1", (destroyed != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
