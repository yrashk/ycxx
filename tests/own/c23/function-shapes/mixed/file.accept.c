// N3096 6.7.6.3. Three independently derived declarator types.
int read_value(void), *locate(), (*slot)();
extern int (*slot)(void);
int *locate(void);
int read_value();
