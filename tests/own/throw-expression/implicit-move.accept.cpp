// [expr.prim.id.unqual]/4: `throw` moves an implicitly movable local unless the block scope of a
// try-block intervenes between its declaration and the throw. `Picky` cannot be copied from a
// non-const lvalue, so each throw below compiles only if its operand is moved.
struct Picky {
  Picky(int);
  Picky(const Picky&);
  Picky(Picky&) = delete;
  Picky(Picky&&);
};

void local() {
  Picky picky(1);
  throw picky;
}

void parameter(Picky picky) { throw picky; }

void rvalue_reference(Picky&& picky) { throw picky; }

void declared_in_try() {
  try {
    Picky picky(1);
    throw picky;
  } catch (...) {
  }
}

void handler_of_nested_try() {
  try {
    Picky outer(1);
    try {
      throw 0;
    } catch (...) {
      throw outer;  // a handler is not in its own try-block's compound-statement
    }
  } catch (...) {
  }
}

void lambda_in_try() {
  try {
    [] {
      Picky picky(1);
      throw picky;  // no try-block in the lambda's body
    }();
  } catch (...) {
  }
}
