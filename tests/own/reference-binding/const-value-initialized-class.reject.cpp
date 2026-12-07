// [expr.type] retains the cv-qualifiers of the class prvalue produced by the cast.
struct Plain {};
using ConstPlain = const Plain;

void bind() {
  const Plain&& compatible = ConstPlain();
  Plain&& drops_qualification = ConstPlain(); //! error
}
