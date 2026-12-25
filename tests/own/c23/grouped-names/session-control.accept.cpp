// [dcl.meaning], [dcl.fct] and [dcl.typedef]. The names denote the same two functions.
typedef struct Session State;
typedef void *(*Allocator)(void *, void *, unsigned long, unsigned long);
extern State *(open_state)(Allocator allocate, void *context);
extern void (close_state)(State *state);
struct Session *open_state(Allocator, void *);
void close_state(struct Session *);
