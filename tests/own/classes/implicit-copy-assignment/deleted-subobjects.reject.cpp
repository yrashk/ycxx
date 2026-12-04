// XFAIL: gcc GCC also reports the deletion chain at the class definitions.
// An implicit copy or move assignment whose base or member assignment cannot be selected is
// deleted ([class.copy.assign]/10, #360).
struct User {
  int v = 0;
  User& operator=(const User&) { return *this; }
};
class Private {
  Private& operator=(const Private&) = default;
public:
  Private() = default;
};
struct MoveOnly {
  MoveOnly() = default;
  MoveOnly(MoveOnly&&) = default;
  MoveOnly& operator=(MoveOnly&&) { return *this; }
};
struct DerivesPrivate : Private {};
struct HoldsMoveOnly { MoveOnly m; };
union Variant {
  User u;
  int i;
  Variant() : i(0) {}
};
int main() {
  DerivesPrivate a, b;
  a = b;  //! error
  HoldsMoveOnly c, d;
  c = d;  //! error
  Variant e, f;
  e = f;  //! error
}
