// N3096 6.2.1p4,7. The same prototype scope rule applies in a function pointer typedef.
typedef struct Context State;
typedef int (*Action)(int State, State *context); //! error:34
