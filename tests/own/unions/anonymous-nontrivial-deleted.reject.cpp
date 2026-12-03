// #2135: [class.default.ctor]/2 and [class.dtor]/7 before P3074, as GCC and Clang implement. A
// variant member with a nontrivial default constructor or destructor deletes the implicit one of
// its anonymous union, and with it that of the enclosing class. P3074 is #203.
struct Tracked {
  Tracked() {}
  ~Tracked() {}
};

struct Implicit {
  union {
    Tracked held;
  };
};

struct WrittenConstructor {
  union {
    Tracked held;
  };
  WrittenConstructor() {}
};

struct WrittenDestructor {
  union {
    Tracked held;
  };
  ~WrittenDestructor() {}
};

void use() {
  Implicit both; //! error
  WrittenConstructor destructor; //! error
  WrittenDestructor constructor; //! error
}
