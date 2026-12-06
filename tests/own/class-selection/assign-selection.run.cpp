// #740 [expr.ass]/9, [expr.cond]/7, [class.temporary]/2: a class prvalue selected by a
// conditional or a comma expression is the source of a trivial copy assignment.
// EXIT: 0
struct It {
  const char* p;
};
struct Cap {
  It first{}, second{};
  bool matched = false;
};

int destructions;
struct Guard {
  const char* p;
  explicit Guard(const char* q) noexcept : p(q) {}
  ~Guard() noexcept { ++destructions; }
};

int main(int argc, char**) {
  const char* s = "abc";
  const bool t = argc == 1;
  Cap out[2];
  out[1] = t ? Cap{{s}, {s + 2}, true} : Cap{{s}, {s}, false};
  if (!out[1].matched || out[1].second.p - out[1].first.p != 2) return 1;
  out[0] = !t ? Cap{{s}, {s + 2}, true} : Cap{{s + 1}, {s + 1}, false};
  if (out[0].matched || out[0].first.p != s + 1) return 2;

  // Parenthesized, nested, and with an lvalue arm.
  Cap kept{{s}, {s + 3}, true};
  out[0] = (t ? (!t ? Cap{} : kept) : Cap{});
  if (!out[0].matched || out[0].second.p != s + 3) return 3;

  // A comma expression's right operand; the left one is evaluated first.
  int k = 0;
  out[1] = (++k, Cap{{s + k}, {s + k}, false});
  if (k != 1 || out[1].matched || out[1].first.p != s + 1) return 4;

  // An arm's own temporaries end with the full-expression.
  out[1] = t ? Cap{{Guard(s + 2).p}, {s + 3}, true} : Cap{};
  if (destructions != 1 || out[1].first.p != s + 2) return 5;
  out[1] = !t ? Cap{{Guard(s).p}, {s}, true} : Cap{};
  if (destructions != 1 || out[1].matched) return 6;
  return 0;
}
