// [expr.new]/28, [expr.delete]/10, /11: when the constructor of a class with new-extended
// alignment exits by an exception, the new-expression releases the storage through an aligned
// usual deallocation function, passing the alignment its allocation received. Whether that
// function takes the size is unspecified ([expr.delete]/10). GCC 16.2 and Clang 23 call the
// unsized `operator delete(void*, std::align_val_t)` here and the sized one for a
// delete-expression, and ycxx does the same in every mode (#2149).
// REQUIRES: linux
// PARITY: #1930
#include <cstdlib>
#include <new>

static void* allocated_storage;
static void* released_storage;
static std::size_t released_size, released_alignment;
static int sized_releases, unsized_releases;

void* operator new(std::size_t size, std::align_val_t alignment) {
  allocated_storage = std::aligned_alloc(static_cast<std::size_t>(alignment), size);
  return allocated_storage;
}
void operator delete(void* p, std::size_t size, std::align_val_t alignment) noexcept {
  ++sized_releases;
  released_storage = p;
  released_size = size;
  released_alignment = static_cast<std::size_t>(alignment);
  std::free(p);
}
void operator delete(void* p, std::align_val_t alignment) noexcept {
  ++unsized_releases;
  released_storage = p;
  released_size = 0;
  released_alignment = static_cast<std::size_t>(alignment);
  std::free(p);
}

struct Failure {
  int code;
};
struct alignas(128) Block {
  char bytes[130];
  explicit Block(int code) {
    if (code) throw Failure{code};
  }
};

int main() {
  try {
    new Block(3);
    return 1;
  } catch (const Failure& f) {
    if (f.code != 3) return 2;
  }
  if (!allocated_storage || released_storage != allocated_storage) return 3;
  if (unsized_releases != 1 || sized_releases != 0 || released_alignment != 128) return 4;
  Block* block = new Block(0);
  delete block;
  if (released_storage != block || sized_releases != 1 || unsized_releases != 1) return 5;
  return released_size == 256 && released_alignment == 128 ? 0 : 6;
}
