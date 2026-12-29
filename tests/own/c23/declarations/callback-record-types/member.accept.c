// N3096 6.2.1, 6.2.3 and 6.7.6.3p11. The tag remains visible and incomplete.
typedef struct Note Note;
typedef int Report(struct Note value);
struct Hooks {
    int (*report)(int Note, struct Note value);
    int (*retry)(const Note);
    Report *fallback;
    int count;
};
