// [dcl.attr.grammar]: a using-prefix qualifies attribute names, and attribute arguments
// may contain qualified names and balanced brackets.
[[using vendor: mark(vendor::value, [[]]), debug]]
void use();

int values[3];
void f() {
  int index = 2;
  values[([index] { return index; }())] = 1;
  int(p [[vendor::attr]]);
  (void)sizeof(p);
}
