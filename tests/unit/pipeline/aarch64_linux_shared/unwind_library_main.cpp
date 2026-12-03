extern int destroyed;
int through(int (*)(int), int);
int thrower(int);
static int peer_throws(int value) { throw value * 2; }
int main() {
  try {
    through(peer_throws, 5);
    return 1;
  } catch (int e) {
    if (e != 10) return 2;
  }
  if (destroyed != 1) return 3;
  try {
    thrower(7);
    return 4;
  } catch (int e) {
    if (e != 7) return 5;
  }
  try {
    through(thrower, 3);
    return 6;
  } catch (int e) {
    if (e != 3) return 7;
  }
  return destroyed == 2 ? 0 : 8;
}
