// STDOUT-CHECKS: noop-initial-state noop-resume-and-destroy erased-handle-identity noop-promise-address null-and-address-conversion
// std::noop_coroutine() and the null and erased handles of libycxx's <coroutine>, compiled by the
// compiler under test: resuming or destroying the no-op coroutine calls its frame's functions,
// which do nothing, and it is never done ([coroutine.noop], [coroutine.handle], #318).
// STDOUT: noop: true 1, done 0 0
// STDOUT: resumed and destroyed, still done 0
// STDOUT: erased same address 1, equal 1
// STDOUT: promise at 16
// STDOUT: null 0, from_address equal 1
#include <coroutine>
#include <cstdio>

static_assert(!std::coroutine_handle<>::from_address(nullptr));  // address() and from_address are constexpr
static_assert(std::coroutine_handle<>{}.address() == nullptr);

int main() {
  std::noop_coroutine_handle n = std::noop_coroutine();
  std::coroutine_handle<> h = n;
  std::printf("noop: true %d, done %d %d\n", int(bool(n)), int(n.done()), int(h.done()));
  n.resume();
  n();
  n.destroy();
  h.resume();
  h();
  h.destroy();
  std::printf("resumed and destroyed, still done %d\n", int(h.done()));
  std::printf("erased same address %d, equal %d\n", int(h.address() == n.address()), int(h == std::noop_coroutine()));
  std::printf("promise at %d\n",
              int(reinterpret_cast<char*>(&n.promise()) - static_cast<char*>(n.address())));
  std::coroutine_handle<> z;
  std::printf("null %d, from_address equal %d\n", int(bool(z)),
              int(std::coroutine_handle<>::from_address(n.address()) == h));
  return 0;
}
