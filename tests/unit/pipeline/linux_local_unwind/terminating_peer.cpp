// Throws through the noexcept `guarded` toward a handler it never reaches.
extern "C" void may_throw(int at) {
  if (at) throw at;
}
extern "C" int guarded(int at) noexcept;

int main() {
  if (guarded(0) != 0) return 1;
  try {
    guarded(7);
  } catch (int) {
    return 2;
  }
  return 3;
}
