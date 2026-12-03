// Namespace-scope destruction needs the hosted runtime's atexit (#1991, slice 3).
struct Destroyed {
  ~Destroyed() {}
};
Destroyed object;
int main() { return 0; }
