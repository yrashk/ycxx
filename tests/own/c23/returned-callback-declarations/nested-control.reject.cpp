// [over.load]. The result type alone cannot distinguish overloads.
typedef int (*Action)(int);
Action pick(void);
int (*pick(void))(int, int); //! error
