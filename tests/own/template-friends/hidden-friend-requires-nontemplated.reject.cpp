// [dcl.decl.general]/4: only a templated function can have a trailing requires-clause; a friend of
// an ordinary class is not templated.
struct S {
  friend bool operator==(S, S) requires true { return true; } //! error
};
int main() { return 0; }
