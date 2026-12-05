// Namespace-scope objects, an array's elements and a block-scope static are destroyed once main
// returns, in the reverse order of their construction ([basic.start.term]; #400, #655). The
// program exits with main's result, so the destructor that runs last reports: it traps when every
// destructor ran after main in that order, and otherwise returns, leaving main's 3.
int trail[8];
int count = 0;
bool returned = false;

struct Noted {
  int id;
  Noted(int i) : id(i) {}
  ~Noted();
};

Noted first(1);
Noted pair[2] = {2, 3};
Noted& local() {
  static Noted kept(4);  // constructed during main, after `last`
  return kept;
}
Noted last(5);
constexpr int expected[] = {4, 5, 3, 2, 1};

Noted::~Noted() {
  trail[count++] = returned ? id : -id;
  if (id != 1) return;
  for (int i = 0; i < 5; ++i)
    if (trail[i] != expected[i]) return;
  if (count == 5) __builtin_trap();
}

int main() {
  if (local().id != 4 || &local() != &local() || count != 0) return 1;
  returned = true;
  return 3;
}
