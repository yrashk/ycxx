// [dcl.enum], [basic.scope.block], [class.local]: named and scoped block enumerations followed by
// declarators, other declarations and statements; in a member function and a lambda body.
struct Box {
  int member() {
    enum class K : long { a = 4 };
    return static_cast<int>(K::a);
  }
};
int lambda() {
  auto f = [] { enum class In { x = 2 }; return static_cast<int>(In::x); };
  return f();
}
int main() {
  enum E { a = 1 };
  enum F { b = 2 } f = b, g = F(3);
  enum class G : short { c = 4 } *p = nullptr;
  enum struct H { d = 5 };
  enum class I : int { e = 6 } arr[2] = {I::e, I::e};
  enum F f2 = b;
  G gv = G::c;
  struct After { int v = 7; } after;
  enum J { j = 8 }; enum K { k = j + 1 };
  int sum = +a + +f + +g + static_cast<int>(gv) + static_cast<int>(H::d) + static_cast<int>(arr[1]) + +f2 + after.v + +k;
  sum += Box().member() + lambda();
  return (p == nullptr && sum == 1 + 2 + 3 + 4 + 5 + 6 + 2 + 7 + 9 + 4 + 2) ? 0 : 1;
}
