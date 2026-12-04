// [over.ics.list]/7, [over.ics.rank]: user-defined conversion sequences to different classes are
// indistinguishable, whether a class takes the list by an initializer-list constructor or by
// another constructor (#231).
#include <initializer_list>
#include <vector>

struct Two {
  Two(int, int) {}
};
struct Ints {
  Ints(std::initializer_list<int>) {}
};
struct Doubles {
  Doubles(std::initializer_list<double>) {}
};

int vector_or_pair(std::vector<int>);
int vector_or_pair(Two);
int ints_or_doubles(Ints);
int ints_or_doubles(Doubles);

int both() { return vector_or_pair({1, 2}); } //! error
int lists() { return ints_or_doubles({1, 2}); } //! error
