// CHECKS: ordinary-member class-template-member explicit-specialization multidimensional-member
#include "../coverage-checks.h"

struct Ordinary { static int values[]; };
int* before_definition() { return Ordinary::values; }
int Ordinary::values[4] = {7, 2};
static_assert(sizeof(Ordinary::values) == 4 * sizeof(int));

template<class T> struct Packet { static int values[]; };
template<class T> int Packet<T>::values[sizeof(T) + 2] = {3};
template<> int Packet<int>::values[] = {11};
static_assert(sizeof(Packet<char>::values) == 3 * sizeof(int));
static_assert(sizeof(Packet<int>::values) == sizeof(int));
template<class T> unsigned member_bytes() { return sizeof(Packet<T>::values); }

using Word = const int;
struct Grid { static Word rows[][2], plain[]; };
const int Grid::rows[3][2] = {{7}, {2}};
const int Grid::plain[] = {5, 6};
static_assert(sizeof(Grid::rows) == 3 * 2 * sizeof(int));
static_assert(sizeof(Grid::plain) == 2 * sizeof(int));

int main() {
  ycxx_test::Checks<4> checks;
  checks.check("ordinary-member", before_definition()[0] == 7 && Ordinary::values[3] == 0);
  checks.check("class-template-member", member_bytes<char>() == 3 * sizeof(int) &&
                                        Packet<char>::values[0] == 3 && Packet<char>::values[2] == 0);
  checks.check("explicit-specialization", Packet<int>::values[0] == 11);
  checks.check("multidimensional-member", Grid::rows[0][0] == 7 && Grid::rows[1][0] == 2 && Grid::plain[1] == 6);
  checks.report();
  return checks.passed() ? 0 : 1;
}
