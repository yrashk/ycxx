// N3220 6.7.7.4p14 and 6.7.9p3. All three typedefs specify one callback type.
typedef struct Context State;
typedef struct Context *Handle;
typedef int (*Action)(State *state);
typedef int (*Action)(struct Context *);
typedef int (*Action)(Handle);
