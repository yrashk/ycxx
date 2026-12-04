// [expr.prim.id.unqual]/4: `throw` copies, not moves, a local when the block scope of a try-block
// intervenes between its declaration and the throw, and a static local. `Picky` cannot be copied
// from a non-const lvalue. [except.throw]/5: the exception object's destructor is potentially
// invoked, so it must not be deleted ([dcl.fct.def.delete]).
struct Picky {
  Picky(int);
  Picky(const Picky&);
  Picky(Picky&) = delete;
  Picky(Picky&&);
};

void parameter_in_try(Picky picky) {
  try {
    throw picky; //! error
  } catch (...) {
  }
}

void outside_try() {
  Picky picky(1);
  try {
    throw picky; //! error
  } catch (...) {
  }
}

void static_local() {
  static Picky picky(1);
  throw picky; //! error
}

struct Undestroyable {
  Undestroyable(int);
  ~Undestroyable() = delete;
};

void deleted_destructor() {
  throw Undestroyable(1); //! error
}
