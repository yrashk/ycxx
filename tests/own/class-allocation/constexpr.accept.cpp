// [class.free], [dcl.constexpr]: a class's allocation and deallocation functions may be declared
// constexpr like any other static member function.
using Size = decltype(sizeof(0));

struct S {
  constexpr static void* operator new(Size) noexcept { return nullptr; }
  constexpr static void operator delete(void*) noexcept {}
  int v;
};

S* make() { return new S; }
void release(S* p) { delete p; }
