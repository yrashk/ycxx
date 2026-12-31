// [conv.func]. The decayed pointer retains both parameters.
using Action = int (*)(int);
int combine(int, int);
Action slot = combine; //! error
