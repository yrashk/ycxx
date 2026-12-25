struct Row { int key; int id; };
typedef int (*Check)(const struct Row *, const struct Row *);
struct Policy { int guard; Check check; };
