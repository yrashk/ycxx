typedef struct { int value; } State;
typedef State Entry;

#ifdef __cplusplus
extern "C" {
#endif
State *second(State *, State *);
State *empty_slot(State *);
const State *retain(const State *);
#ifdef __cplusplus
}
#endif
