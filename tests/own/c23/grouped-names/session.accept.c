// N3220 6.7.7.1p1,6, 6.7.7.4p14 and 6.7.9p3. The group leaves the pointer result intact.
typedef struct Session State;
typedef void *(*Allocator)(void *, void *, unsigned long, unsigned long);
extern State *(open_state)(Allocator allocate, void *context);
extern void (close_state)(struct Session *state);
struct Session *open_state(Allocator, void *);
void close_state(struct Session *);
