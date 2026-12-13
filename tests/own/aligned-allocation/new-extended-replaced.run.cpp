// CHECKS: allocated released global-scope ordinary-unchanged
#include "../coverage-checks.h"
// [expr.new]/19, [expr.delete]/10, /11, [new.delete.single]: a new-expression for a class with
// new-extended alignment calls `operator new(std::size_t, std::align_val_t)` with the size and
// the alignment, and a delete-expression releases it with the sized aligned
// `operator delete(void*, std::size_t, std::align_val_t)`. A default-aligned class keeps the
// ordinary functions. The replacements record what they received (#2149).
#include <cstdlib>
#include <new>

static std::size_t allocated_size, allocated_alignment, released_size, released_alignment;
static void* released_storage;
static int ordinary_allocations;

void* operator new(std::size_t size, std::align_val_t alignment) {
  allocated_size = size;
  allocated_alignment = static_cast<std::size_t>(alignment);
  return std::aligned_alloc(static_cast<std::size_t>(alignment), size);
}
void operator delete(void* p, std::size_t size, std::align_val_t alignment) noexcept {
  released_storage = p;
  released_size = size;
  released_alignment = static_cast<std::size_t>(alignment);
  std::free(p);
}
void* operator new(std::size_t size) {
  ++ordinary_allocations;
  return std::malloc(size);
}
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

struct alignas(64) Line {
  int value;
  Line(int v) : value(v) {}
};
struct alignas(16) Default { int value; };

int main() {
  ycxx_test::Checks<4> checks;
  Line* line = new Line(4);
  checks.check("allocated", allocated_size == 64 && allocated_alignment == 64 &&
                            reinterpret_cast<unsigned long>(line) % 64 == 0 && line->value == 4);
  void* storage = line;
  delete line;
  checks.check("released", released_storage == storage && released_size == 64 && released_alignment == 64);

  allocated_size = released_size = 0;
  Line* scoped = ::new Line(5);
  storage = scoped;
  ::delete scoped;
  checks.check("global-scope", allocated_size == 64 && released_storage == storage && released_alignment == 64);

  allocated_size = 0;
  const int before = ordinary_allocations;
  Default* ordinary = new Default{6};
  const bool kept = ordinary_allocations == before + 1 && allocated_size == 0 && ordinary->value == 6;
  delete ordinary;
  checks.check("ordinary-unchanged", kept);
  checks.report();
  return checks.passed() ? 0 : 1;
}
