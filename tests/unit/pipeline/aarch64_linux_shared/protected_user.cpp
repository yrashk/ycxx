// Built by GCC without position independence: it addresses protected_library.cpp's data directly.
extern int protected_value;
int read_protected();
int main() {
  protected_value = 7;
  return read_protected() == 7 ? 0 : 1;
}
