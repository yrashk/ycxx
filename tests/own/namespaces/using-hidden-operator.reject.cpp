namespace operators {
struct Number {
  friend int operator+(Number, Number) { return 42; }
};
}

namespace api { using operators::operator+; } //! error
