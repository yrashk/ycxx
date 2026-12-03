// Dynamic initialization before main, in order ([basic.start.dynamic]), through .init_array.
int calls = 0;
int next() { return ++calls; }

int first = next();
int second = next();

struct Counter {
  int value;
  Counter() : value(next() * 10) {}
};
Counter counter;

int main(int argc, char** argv) {
  if (first != 1 || second != 2 || counter.value != 30) return 1;
  if (argc < 1 || argv[0] == nullptr || argv[argc] != nullptr) return 2;
  return 0;
}
