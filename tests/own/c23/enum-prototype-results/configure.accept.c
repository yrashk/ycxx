// N3096 6.2.7, 6.7.2.2 and 6.7.6.3. A callback parameter is independent of the result.
typedef enum { unavailable = -2, ready = 1 } State;
typedef State Outcome;
typedef struct Session { int flags; } Session;
typedef int (*Sink)(const void *, int, void *);
extern State configure(Session *session, Sink sink, void *user, int flags);
extern Outcome configure(struct Session *, Sink, void *, int);
