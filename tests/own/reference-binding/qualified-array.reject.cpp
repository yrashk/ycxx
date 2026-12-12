// [dcl.init.ref]/5, [conv.qual]: keep the bounds, value category and intermediate const.
using Array = int*[3];
using MissingConst = const int*[3];
using QualifiedArray = const int* const[3];
using DifferentBound = const int* const[2];

void test() {
  Array array{};
  MissingConst&& missing_const = Array{};   //! error
  QualifiedArray&& wrong_category = array;   //! error
  DifferentBound&& wrong_bound = Array{};    //! error
  Array&& drops_qualifiers = QualifiedArray{}; //! error
}
