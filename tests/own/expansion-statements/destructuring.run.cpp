// [stmt.expand]/6. The expanded references modify the original members.
// XFAIL: ycxx expansion statements are unsupported (#325).
struct Record { int integer; bool boolean; };
int main() {
  Record record{41, false};
  template for (auto& member : record) {
    if constexpr (__is_same(decltype(member), int&)) ++member;
    else member = true;
  }
  return record.integer != 42 || !record.boolean;
}
