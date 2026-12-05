// [except.throw]/5: the exception object's destructor is potentially invoked, so it must be
// accessible where the object is thrown ([class.dtor]).
class Sealed {
  ~Sealed();

 public:
  explicit Sealed(int);
};

void raise() {
  throw Sealed(1); //! error
}
