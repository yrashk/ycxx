// #2146: [class.copy.ctor]/10 and [class.copy.assign]/7. A variant member with a nontrivial copy
// constructor or copy assignment deletes the union's, and an anonymous union's deleted operation
// deletes that of the enclosing class that does not write its own.
// GCC also reports each reason as an error on the variant member that causes it.
struct Text {
  Text() {}
  Text(const Text&) {}
  Text& operator=(const Text&) { return *this; }
  ~Text() {}
};

union Named {
  Text value; //! error[gcc]
  Named() {}
  ~Named() {}
};

struct Holder {
  union {
    Text value; //! error[gcc]
  };
  Holder() {}
  ~Holder() {}
};

void use(Named& n, const Named& m, Holder& h, const Holder& g) {
  Named copy(m); //! error
  Holder held(g); //! error
  n = m; //! error
  h = g; //! error
}
