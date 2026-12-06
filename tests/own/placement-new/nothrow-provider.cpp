// Replaces the nothrow allocation functions, `_ZnwmRKSt9nothrow_t` and `_ZnamRKSt9nothrow_t`, to
// observe what the test's nothrow new-expressions pass them, and refuses a request on demand
// ([new.delete.single], [new.delete.array], [expr.new]).
using Size = decltype(sizeof(0));
namespace std {
struct nothrow_t {
  explicit nothrow_t() = default;
};
extern const nothrow_t nothrow;
}  // namespace std

namespace {
constexpr int slots = 4;
alignas(16) unsigned char pool[slots][64];
int used, failure;
bool refuse;
Size scalar_bytes, array_bytes;

void observe(bool correct, int code) {
  if (!correct && failure == 0) failure = code;
}

void* provide(Size bytes, const std::nothrow_t& tag, int code) {
  observe(&tag == &std::nothrow, code);
  if (refuse) {
    refuse = false;
    return nullptr;
  }
  if (used == slots || bytes > sizeof pool[0]) __builtin_trap();
  // Fill the storage, so an initialization that is skipped, or a zeroing that is not, shows.
  for (Size i = 0; i < sizeof pool[0]; ++i) pool[used][i] = 0xa5;
  return pool[used++];
}
}  // namespace

void* operator new(Size bytes, const std::nothrow_t& tag) noexcept {
  scalar_bytes += bytes;
  return provide(bytes, tag, 1);
}
void* operator new[](Size bytes, const std::nothrow_t& tag) noexcept {
  array_bytes += bytes;
  return provide(bytes, tag, 2);
}

extern "C" void refuse_next_allocation() { refuse = true; }
extern "C" bool from_pool(const void* p) {
  for (int i = 0; i < used; ++i)
    if (p == pool[i]) return true;
  return false;
}
extern "C" int nothrow_provider_status(Size scalar, Size array) {
  if (failure) return failure;
  if (scalar_bytes != scalar) return 3;
  if (array_bytes != array) return 4;
  return used == 3 ? 0 : 5;
}
