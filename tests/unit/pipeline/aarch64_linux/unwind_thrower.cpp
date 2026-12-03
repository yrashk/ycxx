// An int thrown out of a ycxx function ([expr.throw]): __cxa_allocate_exception and __cxa_throw,
// with nothing to destroy in this frame.
int thrower(int x) {
  if (x > 0) throw x;
  return 0;
}
