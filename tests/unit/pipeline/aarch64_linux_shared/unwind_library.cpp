// Exceptions through a ycxx shared object: its frames, with a destructor to run, between GCC's
// throw and handler, and its own throw caught in GCC's code.
struct Counter {
  int* count;
  ~Counter() { ++*count; }
};
int destroyed = 0;
int through(int (*callback)(int), int value) {
  Counter counter{&destroyed};
  return callback(value) + 1;
}
int thrower(int value) {
  if (value > 0) throw value;
  return value;
}
