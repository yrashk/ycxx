// A non-static data member named as its class (allowed without a user-declared constructor,
// [class.mem.general]) hides the injected-class-name from a nested class ([basic.scope.hiding]).
// A constructor does not: it has no name (#1853).
struct A {
  int A;
  struct N {
    A* p;  //! error
  };
};
int main() {}
