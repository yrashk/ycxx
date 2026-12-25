// N3096 6.2.3. Each structure has a separate member name space.
typedef int Count;

typedef struct {
    int Count;
    unsigned int index;
} First;

typedef struct {
    double Count;
    long index;
} Second;
