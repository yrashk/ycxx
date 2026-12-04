// [expr.prim.lambda.capture], [class.copy.ctor], [expr.const]: the copied record retains
// its values and pointer provenance in the closure's subobject (#1694).
constexpr int data[] = {3, 7};
struct Record { int value; const int* pointer; };

constexpr int copied_record() {
  constexpr Record r{5, data + 1};
  return [r] { return r.value + *r.pointer; }();
}
static_assert(copied_record() == 12);

constexpr int capture_without_read() {
  constexpr Record r{5, data};
  return [r] { return 19; }();
}
static_assert(capture_without_read() == 19);
