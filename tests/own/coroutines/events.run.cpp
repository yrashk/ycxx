// STDOUT-CHECKS: frame-construction*14 first-suspension*7 return-and-final-suspension*10 completed-frame-destruction*2 suspended-frame-destruction*24
// The order of a coroutine's events ([dcl.fct.def.coroutine]/5-13): the parameters are moved into
// the frame, the promise is constructed from those copies (/5), get_return_object
// runs before initial_suspend, and its result converts to the return type when the ramp returns.
// Leaving the body destroys its locals before final_suspend; destroy() at the final or at a
// middle suspension destroys what is alive there, then the promise, then the parameter copies,
// and frees the frame. GCC and Clang print the same events (#318). promise-allocation.run.cpp
// covers the promise's operator new.
#include <coroutine>
#include <cstdio>
#define P(...) std::printf(__VA_ARGS__)
struct Arg { int id; Arg(int i) : id(i) { P("Arg%d()\n", id); } Arg(const Arg& o) : id(o.id + 10) { P("Arg%d(copy)\n", id); }
  Arg(Arg&& o) : id(o.id + 20) { P("Arg%d(move)\n", id); } ~Arg() { P("~Arg%d\n", id); } };
struct Local { int id; Local(int i) : id(i) { P("Local%d()\n", id); } ~Local() { P("~Local%d\n", id); } };
struct Ret;
struct Gro { std::coroutine_handle<> h; Gro(std::coroutine_handle<> h) : h(h) { P("Gro()\n"); } ~Gro() noexcept { P("~Gro\n"); } };
struct Ret { std::coroutine_handle<> h; Ret(Gro g) : h(g.h) { P("Ret(Gro)\n"); } };
struct Aw { const char* n; bool ready; bool await_ready() noexcept { P("%s.ready\n", n); return ready; }
  void await_suspend(std::coroutine_handle<>) noexcept { P("%s.suspend\n", n); } void await_resume() noexcept { P("%s.resume\n", n); } };
struct Promise {
  Promise(Arg& a, int) { P("promise(Arg&%d,int)\n", a.id); }
  ~Promise() { P("~promise\n"); }
  Gro get_return_object() { P("get_return_object\n"); return {std::coroutine_handle<Promise>::from_promise(*this)}; }
  Aw initial_suspend() { P("initial_suspend\n"); return {"init", false}; }
  Aw final_suspend() noexcept { P("final_suspend\n"); return {"final", false}; }
  void return_void() { P("return_void\n"); }
  void unhandled_exception() { P("unhandled_exception\n"); }
};
namespace std {
template <> struct coroutine_traits<Ret, Arg, int> { using promise_type = Promise; };
}  // namespace std
Ret co(Arg a, int k) {
  Local l1(1);
  P("body a=%d k=%d\n", a.id, k);
  { Local l2(2); co_await Aw{"mid", false}; }
  Local l3(3);
  co_return;
}
int main() {
  P("--- run to completion\n");
  { Ret r = co(Arg(1), 2); P("ramp returned\n"); r.h.resume(); P("after resume 1\n"); r.h.resume(); P("after resume 2 done=%d\n", r.h.done()); r.h.destroy(); }
  P("--- destroy at mid\n");
  { Ret r = co(Arg(1), 2); r.h.resume(); P("destroying\n"); r.h.destroy(); }
}
