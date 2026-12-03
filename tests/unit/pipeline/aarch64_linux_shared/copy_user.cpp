// Built by GCC without position independence: it addresses provider.cpp's counter directly, so
// the executable has a copy of it, which the library's code reaches through its GOT.
extern int counter;
void bump();
int read_counter();
int check_copy() {
  bump();
  if (counter != 6) return 1;
  counter = 20;
  return read_counter() == 20 ? 0 : 2;
}
