// STDOUT-CHECKS: allocation-arguments allocated-frame-identity sized-deallocation
// The frame's allocation by the promise ([dcl.fct.def.coroutine]/9-12): the promise's operator new
// gets the size, then the coroutine's arguments (the originals, not the frame's copies); a sized
// operator delete gets the same size back. The frame's address is what operator new returned, and
// the promise is 16 bytes into it (#318).
// XFAIL: ycxx class-specific allocation functions (#293)
// STDOUT: new(n, 3, 'x')
// STDOUT: frame is the allocation 1, promise at 16
// STDOUT: delete(p, n) same size 1
#include <coroutine>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

std::size_t allocated = 0;
void* allocation = nullptr;

struct Sized {
  struct promise_type {
    int v = 0;
    static void* operator new(std::size_t n, int k, char c) {
      std::printf("new(n, %d, '%c')\n", k, c);
      allocated = n;
      return allocation = std::malloc(n);
    }
    static void operator delete(void* p, std::size_t n) {
      std::printf("delete(p, n) same size %d\n", int(n == allocated));
      std::free(p);
    }
    Sized get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(int x) { v = x; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

Sized sized(int k, char c) { co_return k + c; }

int main() {
  Sized s = sized(3, 'x');
  std::printf("frame is the allocation %d, promise at %td\n", int(s.h.address() == allocation),
              reinterpret_cast<char*>(&s.h.promise()) - static_cast<char*>(s.h.address()));
  s.h.resume();
  s.h.destroy();
}
