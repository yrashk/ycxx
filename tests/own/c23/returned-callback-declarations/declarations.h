typedef int (*Action)(int);
int (*pick(void))(int);
Action pick(void);
Action choose(int);
int (*choose(int index))(int value);
int (*choose(int))(int);
int (*lookup(int key))(int key);
Action lookup(int);
