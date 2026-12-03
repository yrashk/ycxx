// A ycxx client of unwind_library.cpp: its library's cleanup needs the C++ runtime's personality
// routine.
int through(int (*)(int), int);
extern int destroyed;
static int doubled(int v) { return v * 2; }
int main() { return through(doubled, 5) == 11 && destroyed == 1 ? 0 : 1; }
