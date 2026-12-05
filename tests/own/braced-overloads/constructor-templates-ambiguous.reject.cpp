// [over.ics.list]/7, [over.ics.rank]: a list that std::vector<int>'s iterator-pair constructor
// template takes and std::string's constructors take is converted by two user-defined sequences
// to different classes, which are indistinguishable (#231).
#include <string>
#include <vector>

int f(std::vector<int>);
int f(std::string);
template <class A, class B> struct Pair {
  template <class U, class V> Pair(U&&, V&&) {}
};
struct Two {
  Two(int, int) {}
};
int g(Pair<int, int>);
int g(Two);

int strings() { return f({"a", "b"}); } //! error
int pairs() { return g({1, 2}); } //! error
