// [class.union.anon]/2 requires static only in namespaces with external linkage.
// XFAIL: gcc GCC requires static on an anonymous union in an unnamed namespace.
namespace {
union { int value; };
}

int main() {
  value = 3;
  return value - 3;
}
