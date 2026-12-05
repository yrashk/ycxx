// [expr.const.core]: transient allocations must be released and only accessed in their lifetime.
constexpr int leak() {
  int* data = new int(42);
  return *data;
}
static_assert(leak() == 42); //! error

constexpr int read_after_delete() {
  int* data = new int(42);
  delete data;
  return *data; //! error[gcc]
}
static_assert(read_after_delete() == 42); //! error

constexpr int delete_local() {
  int data = 42;
  delete &data; //! error[gcc]
  return 42;
}
static_assert(delete_local() == 42); //! error
