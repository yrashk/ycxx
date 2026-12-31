// N3220 6.7.4.1, 6.7.7.4 and 6.7.9. Adjustment preserves element CV through aliases.
struct Sample { int index; };
typedef struct Sample Reading;
typedef const Reading Frozen;
int inspect(const struct Sample *);
int inspect(Frozen samples[2]);
int inspect(const Reading []);
void observe(volatile Reading samples[1]);
void observe(volatile struct Sample *);
