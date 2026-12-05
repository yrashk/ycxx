// [except.throw]/3: an exception object of abstract class type makes the program ill-formed.
struct Shape {
  virtual int area() const = 0;
};

void rethrow_copy(Shape& shape) {
  throw shape; //! error
}
