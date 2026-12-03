// The enumerators a class-scope using-enum-declaration introduces have its access
// ([namespace.udecl]/16, [enum.udecl], #1816).
enum class id { a, b };
class C {
  using enum id;
public:
  static id first() { return a; }
};
struct D {
private:
  using enum id;
};
id x = C::first();
id y = C::a; //! error
id z = D::b; //! error
