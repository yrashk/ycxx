// A call whose exception would need a cleanup no landing pad expresses is refused at the call, as
// on x86-64 Linux: a local whose destructor may throw while the exception unwinds (#2162).
void may_throw();
struct Guard {
  int* count;
  ~Guard() noexcept(false) { ++*count; }
};
void checked(int* count) {
  Guard guard{count};
  may_throw();
}
