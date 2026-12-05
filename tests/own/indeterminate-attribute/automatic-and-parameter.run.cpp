// [dcl.attr.indet]/1-2. An initialized automatic variable and a parameter on
// the first declaration permit the attribute.
int read(int value [[indeterminate]]);

int read(int value) {
  int copy [[indeterminate]] = value;
  return copy;
}

int main() { return read(42) != 42; }
