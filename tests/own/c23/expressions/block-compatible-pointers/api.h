struct Pair { int x; int y; };
typedef struct Pair Outer;
int initialize(struct Pair *source, int n);
int assign(struct Pair *source, int n);
int read_only(const struct Pair *source);
