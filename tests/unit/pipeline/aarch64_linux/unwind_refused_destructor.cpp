// The same for a local whose destructor may throw while the exception unwinds.
void may_throw();
struct Guard {
  int* count;
  ~Guard() noexcept(false) { ++*count; }
};
void checked(int* count) {
  Guard guard{count};
  may_throw();
}
