// [class.union.anon]/1 and [expr.prim.id.general]/3
int main() {
  union { int count; long total; };
  if (static_cast<void*>(&count) != static_cast<void*>(&total)) return 1;

  count = 12;
  int* outer_count = &count;
  {
    union { int count; };
    count = 7;
    if (&count == outer_count || count != 7 || *outer_count != 12) return 2;
  }

  total = 35;
  return total != 35;
}
