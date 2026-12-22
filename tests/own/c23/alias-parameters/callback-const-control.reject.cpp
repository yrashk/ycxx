// [dcl.typedef] and [dcl.fct]. Removing pointee const changes the callback type.
typedef struct Context State;
typedef int (*Action)(const State *);
typedef int (*Action)(struct Context *); //! error:15
