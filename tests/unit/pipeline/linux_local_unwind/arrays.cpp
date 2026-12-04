// Arrays of a class with a destructor, partly built when an element's constructor throws
// (#2162): the elements already built are destroyed, the last first ([except.ctor]/3,
// [dcl.init.aggr]/8). The peer defines `Element`'s members and counts them. Each scenario's
// `outer` gives its frame a landing pad: x86-64 Linux describes no frame without one (#1931).
struct Element {
  int id;
  Element();
  Element(int);
  Element(const Element&);
  ~Element();
};

struct Holder {
  Element items[3];
};

// Default-initialized: each element's default constructor ([dcl.init.general]/7.2).
extern "C" void array_default() {
  Element outer(9);
  Element items[3];
  (void)items;
}

// Value-initialized from empty braces.
extern "C" void array_value() {
  Element outer(9);
  Element items[3]{};
  (void)items;
}

// The first element from its initializer, the rest default-initialized ([dcl.init.aggr]/5).
extern "C" void array_partial() {
  Element outer(9);
  Element items[3]{Element(5)};
  (void)items;
}

// A class member array, built by the implicit default constructor.
extern "C" void array_member() {
  Element outer(9);
  Holder holder;
  (void)holder;
}

// A copy of a class member array, built by the implicit copy constructor element by element.
extern "C" void array_copy() {
  Element outer(9);
  Holder holder;
  Holder copy = holder;
  (void)copy;
}
