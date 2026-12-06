enum Step { initial_step = 3 };
constexpr int following_step = initial_step + 2;

struct Counter {
  enum { stored_step = following_step + 2 };
  int value;
};

int main() {
  Counter counter{Counter::stored_step};
  constexpr int delta = following_step + 3;
  {
    enum {
      delta = delta + 2,
      next_delta = delta + 3,
    };
    if (next_delta != 13)
      return 1;
  }
  return counter.value == 7 && delta == 8 ? 0 : 2;
}
