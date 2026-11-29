// #1762: a constructor's dependent condition is evaluated when overload resolution selects it
// ([except.spec]/13); one that is invalid for the specialization is an error there.
struct Missing {};
template<class T> struct Maker {
  Maker(int) noexcept(T::ready) {}  //! error
};
int main() { Maker<Missing> made(1); }
