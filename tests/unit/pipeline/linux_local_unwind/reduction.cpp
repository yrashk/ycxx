// The reduction from #1929, linked and run by ycxx alone.
extern void may_throw(int);
void may_throw(int) {}
struct Guard { int* count; ~Guard() noexcept { ++*count; } };
int main() { int c = 0; { Guard g{&c}; may_throw(1); } return c - 1; }
