// CHECKS: sizeof-array-block-8 sizeof-array-block-16 sizeof-array-block-48 address-24
// CHECKS: sizeof-buffer address address-16 address-8 units-2-bytes-15
#include "../../coverage-checks.h"
// [dcl.align], [basic.align], [expr.sizeof]: member classes of class templates and local classes
// with alignment-specifiers, as automatic, static and array objects (#303).
// EXIT: 0
struct Block {
  void* p;
  long n;
};
struct alignas(16) Sixteen { char c; };

template <class E> struct ArrayBlock : Block {
  struct alignas(alignof(E) > alignof(Block) ? alignof(E) : alignof(Block)) Unit {
    unsigned char bytes[alignof(E) > alignof(Block) ? alignof(E) : alignof(Block)];
  };
  char tag;
  Unit units[3];
};

template <class... T> struct Buffer {
  char lead;
  alignas(T...) unsigned char bytes[3];
};

ArrayBlock<Sixteen> global_block;
static ArrayBlock<Sixteen>::Unit global_units[2];

unsigned long address(const void* p) { return reinterpret_cast<unsigned long>(p); }

int check_block(const ArrayBlock<Sixteen>& b) {
  if (address(&b) % 16 || address(&b.units[0]) % 16) return 1;
  if (address(&b.units[0]) - address(&b) != 32 || address(&b.units[1]) - address(&b.units[0]) != 16) return 2;
  return 0;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  checks.fail_if("sizeof-array-block-8", (sizeof(ArrayBlock<char>::Unit) != 8 || alignof(ArrayBlock<char>::Unit) != 8) ? true : false);
  checks.fail_if("sizeof-array-block-16", (sizeof(ArrayBlock<Sixteen>::Unit) != 16 || alignof(ArrayBlock<Sixteen>::Unit) != 16) ? true : false);
  checks.fail_if("sizeof-array-block-48", (sizeof(ArrayBlock<char>) != 48 || sizeof(ArrayBlock<Sixteen>) != 80) ? true : false);
  ArrayBlock<char> narrow{};
  checks.fail_if("address-24", (address(&narrow.units[0]) - address(&narrow) != 24 || address(&narrow.units[2]) - address(&narrow) != 40) ? true : false);
  checks.fail_if("sizeof-buffer", (sizeof(Buffer<char, double>) != 16 || __builtin_offsetof(Buffer<char, double>, bytes) != 8) ? true : false);

  ArrayBlock<Sixteen> automatic;
  char pad = 1;
  ArrayBlock<Sixteen>::Unit units[3];
  struct alignas(16) Local { char c; } locals[2];
  Buffer<short, double> buffer;
  if (int error = check_block(automatic)) return 20 + error;
  if (int error = check_block(global_block)) return 30 + error;
  checks.fail_if("address", (address(&units[1]) % 16 || address(&global_units[1]) % 16) ? true : false);
  checks.fail_if("address-16", (address(&locals[1]) % 16 || address(&locals[1]) - address(&locals[0]) != 16) ? true : false);
  checks.fail_if("address-8", (address(&buffer.bytes) % 8 || address(&buffer.bytes) - address(&buffer) != 8) ? true : false);
  units[2].bytes[15] = pad;
  automatic.units[2].bytes[15] = 2;
  locals[1].c = 3;
  buffer.bytes[2] = 4;
  const int final_status = units[2].bytes[15] + automatic.units[2].bytes[15] + locals[1].c + buffer.bytes[2] == 10 ? 0 : 50;
  checks.check("units-2-bytes-15", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
