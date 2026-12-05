// #2453: lookup of a member operator in two bases is ambiguous ([class.member.lookup]/6,
// [over.match.oper]/3.1), and a private base's operator is inaccessible.
struct L {
  int operator+(int) const { return 1; }
};
struct R {
  int operator+(int) const { return 2; }
};
struct Both : L, R {};
struct Hidden : private L {};

int both(Both b) { return b + 1; } //! error
int hidden(Hidden h) { return h + 1; } //! error
