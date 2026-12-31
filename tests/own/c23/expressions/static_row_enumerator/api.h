enum Key { Below = -3, First = 24, Next };
struct Label { unsigned code; const char *name; };

int examine(struct Label *table, int key);
int labels(void);
