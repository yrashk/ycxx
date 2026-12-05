// [temp.constr.order]: same-operator folds over equivalent packs can subsume.
// XFAIL: gcc GCC 16 treats the same-operator overload set as ambiguous (fold-expanded-constraint-subsumption in docs/compatibility.toml).
template<class T> concept Small = sizeof(T) >= 2;
template<class T> concept Wide = Small<T> && sizeof(T) >= 4;

template<class... Ts> requires (Small<Ts> && ...)
constexpr int rank(Ts...) { return 1; }
template<class... Ts> requires (Wide<Ts> && ...)
constexpr int rank(Ts...) { return 2; }

static_assert(rank(1, short(2)) == 1);
static_assert(rank(1, 2) == 2);
static_assert(rank() == 2);

int main() { return rank(1, 2) == 2 ? 0 : 1; }
