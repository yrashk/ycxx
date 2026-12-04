// A block-scope static initialized by code, once, under its guard ([stmt.dcl]/3; #655).
int calls = 0;
int value(int v) {
  ++calls;
  return v;
}
int remember(int v) {
  static int first = value(v);
  return first;
}
int main() { return remember(17) + remember(99) == 34 && calls == 1 ? 0 : 1; }
