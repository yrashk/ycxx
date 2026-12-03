// A namespace-scope `.hidden` directive from a constant expression (#1991, as on x86-64 Linux):
// it hides a definition and an undefined reference, and leaves the other symbols as they were.
struct Directive {
  const char* text;
  unsigned long length;
  constexpr const char* data() const { return text; }
  constexpr unsigned long size() const { return length; }
};
asm((Directive{".hidden hidden_value\n", sizeof(".hidden hidden_value\n") - 1}));
asm((Directive{".hidden imported_value", sizeof(".hidden imported_value") - 1}));
extern "C" {
int hidden_value = 17;
int visible_value = 19;
extern int imported_value;
}
int main() { return hidden_value + visible_value == 36 ? 0 : 1; }
int read_imported() { return imported_value; }
