// [except.throw]/5: copy-initializing the exception object's type from a `const` lvalue of that
// type, in a context unrelated to it, must be well-formed even when the throw elides or moves the
// copy. In spec mode ycxx checks that, so a class that cannot be copied this way cannot be thrown.
// XFAIL: gcc GCC 16 checks only the initialization the throw performs; -fcompat=gcc follows it (docs/compatibility.toml, throw-copy-unrelated-context)
// XFAIL: clang Clang 23 checks only the initialization the throw performs; -fcompat=clang follows it (docs/compatibility.toml, throw-copy-unrelated-context)
struct Deleted {
  Deleted(int);
  Deleted(const Deleted&) = delete;
};

void deleted() {
  throw Deleted(1); //! error
}

class Private {
  Private(const Private&);

 public:
  Private(int);
  // A member's context is related to the class; the copy must still be public.
  static void raise() {
    throw Private(1); //! error
  }
};

void private_copy() {
  throw Private(1); //! error
}

struct Mutable {
  Mutable(int);
  Mutable(Mutable&);
};

void mutable_source() {
  throw Mutable(1); //! error
}

struct MoveOnly {
  MoveOnly(int);
  MoveOnly(MoveOnly&&);
};

void moved_local() {
  MoveOnly only(1);
  throw only; //! error
}
