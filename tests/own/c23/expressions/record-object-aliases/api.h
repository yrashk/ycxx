typedef struct Pair { int first; int second; } Pair;
extern Pair shared;
extern struct Pair reverse;
extern Pair pending;
extern Pair absent;

typedef struct Future Future;
extern Future deferred;
struct Future { int first; int second; };

typedef struct { int first; int second; } Anonymous;
extern Anonymous plain;
