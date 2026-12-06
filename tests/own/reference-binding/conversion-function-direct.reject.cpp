// [over.match.ref] excludes explicit functions for copy-initialization and limits their results
// to types convertible by a qualification conversion in direct-initialization.
struct Explicit { explicit operator int&(); };
void take(int&);
void copy(Explicit source) {
  int& ref = source; //! error
  take(source); //! error
}

struct Base {};
struct Derived : Base {};
struct ExplicitDerived { explicit operator Derived&(); };
void derived(ExplicitDerived source) {
  Base& ref(source); //! error
}
