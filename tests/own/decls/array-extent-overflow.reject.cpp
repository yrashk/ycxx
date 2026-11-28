using Row = unsigned char[1ULL << 32];

struct S {
  Row data[1ULL << 32];  //! error
};
static_assert(sizeof(S) == 1);

int huge_int[1ULL << 61];  //! error
unsigned char huge_2d[1ULL << 32][1ULL << 32];  //! error
using Grid = Row[1ULL << 32];  //! error

void param_overflow(Row (*p)[1ULL << 32]) {}  //! error

void local_overflow() {
  Row local[1ULL << 32];  //! error
}
