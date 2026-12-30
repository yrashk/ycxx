struct Pair { int left; int right; };
typedef struct Pair Pair;
typedef Pair Entry;

int inspect(const struct Pair *source, const Pair *saved, struct Pair *copy);
int inspect_rows(const struct Pair *fixed, const Pair *inferred);
int exercise(int seed);
