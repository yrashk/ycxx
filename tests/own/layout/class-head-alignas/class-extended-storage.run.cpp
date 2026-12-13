// [dcl.align], [basic.align] Objects of static storage duration whose class alignment is above
// 16 bytes: each object, each array element and an over-aligned member sits at an address that
// is a multiple of its alignment (#2149).
struct alignas(32) Pair { long value; };
struct alignas(64) Line { double value; };
struct alignas(128) Wide { char value; };
struct Holder {
  char lead;
  Line line;
};

char before = 1;
Pair pair{5};
char between = 2;
Line lines[3] = {{1.0}, {2.0}, {3.0}};
Wide wide;
Holder holders[2];

unsigned long address(const void* p) { return reinterpret_cast<unsigned long>(p); }

int main() {
  static Pair local_static{7};
  struct alignas(64) Local { int value; };
  static Local block_static{9};
  if (address(&pair) % 32 != 0 || pair.value != 5) return 1;
  for (const Line& line : lines)
    if (address(&line) % 64 != 0) return 2;
  if (address(&lines[1]) - address(&lines[0]) != 64 || lines[2].value != 3.0) return 3;
  if (address(&wide) % 128 != 0) return 4;
  if (address(&holders[1].line) % 64 != 0 || address(&holders[1]) - address(&holders[0]) != 128) return 5;
  if (address(&local_static) % 32 != 0 || local_static.value != 7) return 6;
  if (address(&block_static) % 64 != 0 || block_static.value != 9) return 7;
  return before + between == 3 ? 0 : 8;
}
