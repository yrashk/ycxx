// [dcl.fct.def.coroutine]/5, /9-/13 and [except.ctor]/2: an exception before the coroutine's
// initial await resumes leaves the call. From the copies' and the promise's construction and
// get_return_object(), the ramp destroys what it has built, the newest first, and frees the
// frame. From the initial await, before await_resume (initial-await-resume-called is false),
// the replacement body's handler rethrows it; the returned object, the promise and the copies
// are destroyed in the reverse order of their construction and the frame is freed. GCC and
// Clang agree (#318).
// REQUIRES: linux
// PARITY: #1930
// STDOUT-CHECKS: no-exception*18 copy-first*5 copy-second*7 promise-constructor*9
// STDOUT-CHECKS: get-return-object*11 initial-suspend*14 initial-ready*15 initial-suspend-call*16
// STDOUT-CHECKS: kept-result*10 kept-initial-suspend*8
// STDOUT: -- 0
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: copy 2
// STDOUT: promise
// STDOUT: get_return_object
// STDOUT: R
// STDOUT: initial_suspend
// STDOUT: await_ready
// STDOUT: await_suspend
// STDOUT: returned
// STDOUT: await_resume
// STDOUT: body 1 2
// STDOUT: ~promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: ~R
// STDOUT: -- 1
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: free
// STDOUT: caught 1
// STDOUT: -- 2
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: caught 2
// STDOUT: -- 3
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: copy 2
// STDOUT: promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: caught 3
// STDOUT: -- 4
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: copy 2
// STDOUT: promise
// STDOUT: get_return_object
// STDOUT: ~promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: caught 4
// STDOUT: -- 5
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: copy 2
// STDOUT: promise
// STDOUT: get_return_object
// STDOUT: R
// STDOUT: initial_suspend
// STDOUT: ~R
// STDOUT: ~promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: caught 5
// STDOUT: -- 6
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: copy 2
// STDOUT: promise
// STDOUT: get_return_object
// STDOUT: R
// STDOUT: initial_suspend
// STDOUT: await_ready
// STDOUT: ~R
// STDOUT: ~promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: caught 6
// STDOUT: -- 7
// STDOUT: allocate
// STDOUT: copy 1
// STDOUT: copy 2
// STDOUT: promise
// STDOUT: get_return_object
// STDOUT: R
// STDOUT: initial_suspend
// STDOUT: await_ready
// STDOUT: await_suspend
// STDOUT: ~R
// STDOUT: ~promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: caught 7
// STDOUT: -- kept 0
// STDOUT: allocate
// STDOUT: kept
// STDOUT: initial_suspend
// STDOUT: converted
// STDOUT: ~kept
// STDOUT: returned
// STDOUT: ~promise
// STDOUT: free
// STDOUT: ~converted
// STDOUT: -- kept 8
// STDOUT: allocate
// STDOUT: kept
// STDOUT: initial_suspend
// STDOUT: ~kept
// STDOUT: ~promise
// STDOUT: free
// STDOUT: caught 8
#include <coroutine>
#include <cstdio>
#include <cstdlib>
#define P(...) std::printf(__VA_ARGS__)

struct Boom {
  int code;
};
int fail_at = 0;
void step(int k, const char* what) {
  P("%s\n", what);
  if (fail_at == k) throw Boom{k};
}

// The caller's arguments are silent; the frame's copies, moved from them, are traced.
struct Arg {
  int id;
  bool copy = false;
  explicit Arg(int i) : id(i) {}
  Arg(const Arg& o) : id(o.id) {}
  Arg(Arg&& o) : id(o.id), copy(true) { step(o.id, o.id == 1 ? "copy 1" : "copy 2"); }
  ~Arg() {
    if (copy) P("~copy %d\n", id);
  }
};

// The frame comes from the global allocation functions; they announce it while `tracing` is set.
bool tracing = false;
void* operator new(std::size_t n) {
  if (tracing) P("allocate\n");
  return std::malloc(n);
}
void operator delete(void* p) noexcept {
  if (tracing) P("free\n");
  std::free(p);
}
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }

struct R {
  std::coroutine_handle<> h;
  R(std::coroutine_handle<> h) : h(h) { P("R\n"); }
  ~R() { P("~R\n"); }
  struct promise_type {
    promise_type() { step(3, "promise"); }
    ~promise_type() { P("~promise\n"); }
    R get_return_object() {
      step(4, "get_return_object");
      return {std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    struct Initial {
      bool await_ready() { step(6, "await_ready"); return false; }
      void await_suspend(std::coroutine_handle<>) { step(7, "await_suspend"); }
      void await_resume() { P("await_resume\n"); }
    };
    Initial initial_suspend() {
      step(5, "initial_suspend");
      return {};
    }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { P("unhandled_exception\n"); }
  };
};

// get_return_object()'s result kept for its conversion to the return type (/7) is the newest
// object when the initial await throws.
struct Kept {
  std::coroutine_handle<> h;
  Kept(std::coroutine_handle<> h) : h(h) { P("kept\n"); }
  Kept(Kept&& o) : h(o.h) { P("kept moved\n"); }
  ~Kept() { P("~kept\n"); }
};
struct Converted {
  std::coroutine_handle<> h;
  Converted(Kept&& k) : h(k.h) { P("converted\n"); }
  ~Converted() { P("~converted\n"); }
  struct promise_type {
    ~promise_type() { P("~promise\n"); }
    Kept get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() {
      step(8, "initial_suspend");
      return {};
    }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Converted kept() { co_return; }

R co(Arg a, Arg b) {
  P("body %d %d\n", a.id, b.id);
  co_return;
}

int main() {
  tracing = true;
  const Arg one(1), two(2);
  for (int at = 0; at <= 7; ++at) {
    fail_at = at;
    P("-- %d\n", at);
    try {
      R r = co(one, two);
      P("returned\n");
      r.h.resume();
      r.h.destroy();
    } catch (const Boom& b) {
      P("caught %d\n", b.code);
    }
  }
  for (int at = 0; at <= 8; at += 8) {
    fail_at = at;
    P("-- kept %d\n", at);
    try {
      Converted c = kept();
      P("returned\n");
      c.h.destroy();
    } catch (const Boom& b) {
      P("caught %d\n", b.code);
    }
  }
}
