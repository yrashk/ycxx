// [stmt.return]/6. The return binds to the reference produced by the call.
struct Input { int value; };
int retained = 29;

const int& keep(const Input&) {
  return retained;
}

const int& result() {
  return keep(Input{7});
}

static_assert(__is_convertible(int, const int&));

int main() { return &result() != &retained || result() != 29; }
