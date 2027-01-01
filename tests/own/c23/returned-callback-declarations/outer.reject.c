// N3096 6.2.7 and 6.7.6.3. Only the outer parameter list changes.
typedef int (*Action)(int);
int (*pick(int))(int);
Action pick(void);
//! error@4:8
