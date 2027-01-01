// N3096 6.9.2. A later initialized definition supplies the object.
typedef struct Pair { int first; int second; } Pair;
Pair staged;
extern struct Pair staged;
struct Pair staged = {17, 29};
