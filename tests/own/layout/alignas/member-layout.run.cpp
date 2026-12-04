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

int main() {
  if (sizeof(ArrayBlock<char>::Unit) != 8 || alignof(ArrayBlock<char>::Unit) != 8) return 10;
  if (sizeof(ArrayBlock<Sixteen>::Unit) != 16 || alignof(ArrayBlock<Sixteen>::Unit) != 16) return 11;
  if (sizeof(ArrayBlock<char>) != 48 || sizeof(ArrayBlock<Sixteen>) != 80) return 12;
  ArrayBlock<char> narrow{};
  if (address(&narrow.units[0]) - address(&narrow) != 24 || address(&narrow.units[2]) - address(&narrow) != 40) return 13;
  if (sizeof(Buffer<char, double>) != 16 || __builtin_offsetof(Buffer<char, double>, bytes) != 8) return 14;

  ArrayBlock<Sixteen> automatic;
  char pad = 1;
  ArrayBlock<Sixteen>::Unit units[3];
  struct alignas(16) Local { char c; } locals[2];
  Buffer<short, double> buffer;
  if (int error = check_block(automatic)) return 20 + error;
  if (int error = check_block(global_block)) return 30 + error;
  if (address(&units[1]) % 16 || address(&global_units[1]) % 16) return 40;
  if (address(&locals[1]) % 16 || address(&locals[1]) - address(&locals[0]) != 16) return 41;
  if (address(&buffer.bytes) % 8 || address(&buffer.bytes) - address(&buffer) != 8) return 42;
  units[2].bytes[15] = pad;
  automatic.units[2].bytes[15] = 2;
  locals[1].c = 3;
  buffer.bytes[2] = 4;
  return units[2].bytes[15] + automatic.units[2].bytes[15] + locals[1].c + buffer.bytes[2] == 10 ? 0 : 50;
}
