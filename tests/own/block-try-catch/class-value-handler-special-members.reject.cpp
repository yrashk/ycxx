// A value handler initializes and destroys its parameter ([except.handle], [class.dtor]).
struct Noncopyable {
  virtual void anchor();
  Noncopyable(const Noncopyable&) = delete;
};

class PrivateDestructor {
  ~PrivateDestructor();
};

void raise();

void by_reference() {
  try {
    raise();
  } catch (const Noncopyable&) {
  } catch (const PrivateDestructor&) {
  }
}

void deleted_copy() {
  try {
    raise();
  } catch (Noncopyable value) { //! error
  }
}

void inaccessible_destructor() {
  try {
    raise();
  } catch (PrivateDestructor value) { //! error
  }
}
