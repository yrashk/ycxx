// [dcl.init.aggr]/6: omission may use a non-explicit default constructor.
struct ImplicitDefault {
  int value;
  constexpr ImplicitDefault() noexcept : value(7) {}
};

struct ConditionalDefault {
  int value;
  template<class T = char>
  explicit(sizeof(T) > 1) ConditionalDefault() noexcept : value(8) {}
};

struct ExplicitDefault {
  int value;
  explicit ExplicitDefault() noexcept : value(9) {}
};

struct ImplicitRecord {
  int first;
  ImplicitDefault second;
};

struct ConditionalRecord {
  int first;
  ConditionalDefault second;
};

struct ExplicitRecord {
  int first;
  ExplicitDefault second;
};

struct ArrayRecord {
  int first;
  ImplicitDefault second[2];
};

struct ReferenceRecord {
  int& member;
};

int main() {
  ImplicitRecord implicit{1};
  ConditionalRecord conditional{1};
  ExplicitRecord explicit_member{1, ExplicitDefault{}};
  ArrayRecord array{1};
  int referent = 10;
  ReferenceRecord bound{referent};
  if (implicit.second.value != 7) return 1;
  if (conditional.second.value != 8) return 2;
  if (explicit_member.second.value != 9) return 3;
  if (array.second[0].value != 7 || array.second[1].value != 7) return 4;
  return &bound.member == &referent ? 0 : 5;
}
