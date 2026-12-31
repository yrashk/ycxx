struct Opaque;
struct State { int guard; int count; };
typedef struct State State;
struct Session { int serial; struct Opaque *payload; };

int inspect(const State *);
int recover(struct Session *);
int read_count(const struct Session *);
