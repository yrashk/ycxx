// [dcl.typedef] and [dcl.fct]. The alias preserves the callback parameter type.
typedef struct Context State;
typedef struct Context *Handle;
typedef int (*Action)(State *state);
typedef int (*Action)(struct Context *);
typedef int (*Action)(Handle);
