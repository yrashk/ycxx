// N3096 6.2.3 and 6.7. A function name cannot also denote an object in this scope.
struct Task;
int current(void);
extern struct Task current; //! error:20
