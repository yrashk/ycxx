// N3220 6.7.7.4p9,13-14. Both nested parameter lists specify no arguments.
typedef void (*Hook)(void);
int schedule(int, Hook);
int schedule(int, void (*)());
int schedule(int priority, void (*const)(void));
