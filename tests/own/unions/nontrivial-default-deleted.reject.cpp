// #2135: [class.default.ctor]/2 before P3074, as GCC and Clang implement. A union with no default
// member initializer whose variant member has a nontrivial or missing default constructor has a
// deleted implicit one, and so has a class with a member of that union type. Spec mode follows
// P3074 for named unions. An ordinary class still needs a usable constructor for its members.
// GCC also reports each reason as an error on the member or class that causes it.
struct Tracked {
  Tracked() {}
  ~Tracked() {}
};
struct NoDefault {
  NoDefault(int) {}
};

union Written {
  Tracked held; //! error[gcc]
  ~Written() {}
};
union Missing { //! error[gcc]
  NoDefault held;
  int other;
};
union Initialized {
  int other = 0;
  Tracked held;
  ~Initialized() {}
};
struct Owner { //! error[gcc]
  Written storage;
  ~Owner() {}
};
struct MustInitialize {
  MustInitialize() = delete;
};
struct NonUnion { //! error[gcc]
  MustInitialize required;
};

void use() {
  Written w; //! error[gcc] //! error[clang]
  Missing m; //! error[gcc] //! error[clang]
  Missing braced{1};
  Initialized i;
  Owner o; //! error[gcc] //! error[clang]
  NonUnion blocked; //! error
}
