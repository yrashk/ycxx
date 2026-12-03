// ycxx's handlers ([except.handle]) for ycxx's exceptions, through ycxx frames: catch (int) takes
// the value, catch (...) anything; neither runs without an exception.
int frames(int);
extern int destroyed;

int catch_int(int x) {
  try {
    return frames(x);
  } catch (int v) {
    return v;
  }
}

int catch_all(int x) {
  try {
    return frames(x);
  } catch (...) {
    return 9;
  }
}

int main() {
  if (catch_int(0) != 100 || destroyed != 21) return 1;
  destroyed = 0;
  if (catch_int(7) != 7 || destroyed != 21) return 2;
  destroyed = 0;
  if (catch_all(3) != 9 || destroyed != 21) return 3;
  return 0;
}
