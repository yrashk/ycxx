#include "../../resources/linux/include/omp.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace {

void* allocate(size_t alignment, size_t bytes, omp_allocator_handle_t allocator, bool clear) noexcept {
  if (allocator != omp_null_allocator && allocator != omp_default_mem_alloc) return nullptr;
  if (bytes == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0) return nullptr;
  if (alignment <= alignof(max_align_t)) return clear ? calloc(1, bytes) : malloc(bytes);

  void* memory = nullptr;
  if (posix_memalign(&memory, alignment, bytes) != 0) return nullptr;
  if (clear) memset(memory, 0, bytes);
  return memory;
}

void* allocate_zeroed(size_t alignment, size_t count, size_t size, omp_allocator_handle_t allocator) noexcept {
  if (size == 0 || count > SIZE_MAX / size) return nullptr;
  return allocate(alignment, count * size, allocator, true);
}

}  // namespace

extern "C" void* omp_alloc(size_t size, omp_allocator_handle_t allocator) noexcept {
  return allocate(alignof(max_align_t), size, allocator, false);
}

extern "C" void* omp_calloc(size_t count, size_t size, omp_allocator_handle_t allocator) noexcept {
  return allocate_zeroed(alignof(max_align_t), count, size, allocator);
}

extern "C" void* omp_aligned_alloc(size_t alignment, size_t size, omp_allocator_handle_t allocator) noexcept {
  return allocate(alignment, size, allocator, false);
}

extern "C" void* omp_aligned_calloc(size_t alignment, size_t count, size_t size,
                                    omp_allocator_handle_t allocator) noexcept {
  return allocate_zeroed(alignment, count, size, allocator);
}

extern "C" void omp_free(void* ptr, omp_allocator_handle_t) noexcept {
  free(ptr);
}
