struct Pair { int key; int value; };
extern const struct Pair *external;
int same(struct Pair *p);
int direct(void);
int copied(void);
int imported(void);
int identity(void);
