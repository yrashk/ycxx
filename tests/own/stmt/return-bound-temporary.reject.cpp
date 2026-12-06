// [stmt.return]/6. A returned reference cannot bind to a temporary expression.
const int& literal() {
  return 7;  //! error
}

const double& converted() {
  static int value = 19;
  return value;  //! error
}

auto&& deduced() {
  return 11;  //! error
}

const int& braced() {
  return {13};  //! error
}

struct Record { int member; };
const int& subobject() {
  return Record{17}.member;  //! error
}
