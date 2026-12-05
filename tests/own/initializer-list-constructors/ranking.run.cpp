// [over.match.list]/1.1, [over.ics.list]/5: of several initializer-list constructors, the one
// whose elements convert best wins. A single element of the class itself still takes the
// initializer-list constructor, not the copy constructor ([dcl.init.list]/3, example 4) (#329).
#include <initializer_list>
struct S {
  int which = 0;
  S(std::initializer_list<double>) : which(1) {}
  S(std::initializer_list<int>) : which(2) {}
  S(std::initializer_list<S>) : which(3) {}
  S() : which(4) {}
};
int main() {
  S s1 = {1.0, 2.0, 3.0};
  S s2 = {1, 2, 3};
  S s3{s2};
  S s4 = {};
  return s1.which * 1000 + s2.which * 100 + s3.which * 10 + s4.which == 1234 ? 0 : 1;
}
