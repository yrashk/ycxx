// N3096 6.2.1p4,7 and 6.7.2.3p4,12-13. The first member introduces a file-scope tag.
typedef struct {
    struct Task *queue[3];
    struct Task *current;
} Scheduler;
struct Task { int priority; };
struct Entry { struct Task task; };
