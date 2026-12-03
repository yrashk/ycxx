// #2135: [class.default.ctor]/2 before P3074, as GCC and Clang implement. A union with no default
// member initializer whose variant member has a nontrivial or missing default constructor has a
// deleted implicit one, and so has a class with a member of that union type. P3074 is #203.
struct Tracked {
  Tracked() {}
  ~Tracked() {}
};
struct NoDefault {
  NoDefault(int) {}
};

union Written {
  Tracked held;
  ~Written() {}
};
union Missing {
  NoDefault held;
  int other;
};
union Initialized {
  int other = 0;
  Tracked held;
  ~Initialized() {}
};
struct Owner {
  Written storage;
  ~Owner() {}
};

void use() {
  Written w; //! error
  Missing m; //! error
  Missing braced{1};
  Initialized i;
  Owner o; //! error
}
