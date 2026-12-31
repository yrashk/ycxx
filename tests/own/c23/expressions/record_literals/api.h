struct Pair { int first; int last; };

int inspect(struct Pair *left, struct Pair *right);
void mark(struct Pair *value);
int descend(void);
int revisit(int n);
int read_last(void);
