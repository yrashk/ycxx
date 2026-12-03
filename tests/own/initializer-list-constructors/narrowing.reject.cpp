// [over.match.list]/1.1, [dcl.init.list]/3.7: an initializer-list constructor chosen in the first
// phase stays chosen when an element narrows; the program is ill-formed, and the elements are not
// tried as other constructors' arguments (#329).
#include <initializer_list>

using Size = decltype(sizeof 0);

struct Bag {
  Bag(Size, double) {}
  Bag(std::initializer_list<int>) {}
};

struct Strict {
  explicit Strict(std::initializer_list<int>) {}
};

int main() {
  Bag narrowed{2, 1.5}; //! error
  Strict copied = {1, 2}; //! error
  (void)narrowed;
  (void)copied;
  return 0;
}
