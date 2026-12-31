typedef struct { int phase; int limit; } Progress;
typedef Progress Snapshot;
typedef struct Journal {
    long long sequence;
    Snapshot state;
} Journal;
typedef Journal Entry;
typedef Entry Event;
typedef struct Journal Event;
typedef Event Entry;
struct Archive {
    char prefix;
    Event item;
    char trailer;
};
