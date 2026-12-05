// [dcl.stc], [stmt.dcl]. Block TLS implies static when no other specifier
// is named. Constant and dynamic initialization both persist across calls.
int calls;

int next() { return ++calls; }

int increment() {
  thread_local int implicit = 40;
  static thread_local int explicit_static = next();
  return ++implicit + explicit_static++;
}

int main() {
  if (calls != 0 || increment() != 42) return 1;
  if (calls != 1 || increment() != 44) return 2;
  return calls != 1;
}
