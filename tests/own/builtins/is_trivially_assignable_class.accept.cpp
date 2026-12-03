// [meta.unary.prop]: __is_trivially_assignable(T, U) for a class T is true when the assignment
// is well-formed and calls only trivial operations: the class's trivial copy or move assignment
// operator ([class.copy.assign]). std::tuple's defaulted assignments read it for each element.
struct Plain {
  int x;
};
struct Provided {
  Provided& operator=(const Provided&) { return *this; }
};
struct Defaulted {
  Defaulted& operator=(const Defaulted&) = default;
  Defaulted& operator=(Defaulted&&) = default;
};
struct HasProvided {
  Provided member;
};
struct MoveProvided {
  MoveProvided& operator=(const MoveProvided&) = default;
  MoveProvided& operator=(MoveProvided&&) { return *this; }
};
struct Deleted {
  Deleted& operator=(const Deleted&) = delete;
};
struct FromInt {
  FromInt& operator=(int) { return *this; }
};

static_assert(__is_trivially_assignable(Plain&, const Plain&));
static_assert(__is_trivially_assignable(Plain&, Plain&&));
static_assert(__is_trivially_assignable(Plain&, Plain));
static_assert(!__is_trivially_assignable(const Plain&, const Plain&));
static_assert(!__is_trivially_assignable(Provided&, const Provided&));
static_assert(__is_trivially_assignable(Defaulted&, const Defaulted&));
static_assert(__is_trivially_assignable(Defaulted&, Defaulted&&));
static_assert(!__is_trivially_assignable(HasProvided&, const HasProvided&));
static_assert(__is_trivially_assignable(MoveProvided&, const MoveProvided&));
static_assert(!__is_trivially_assignable(MoveProvided&, MoveProvided&&));
static_assert(!__is_trivially_assignable(Deleted&, const Deleted&));
static_assert(!__is_trivially_assignable(FromInt&, int));
static_assert(!__is_trivially_assignable(Plain&, int));

int main() {}
