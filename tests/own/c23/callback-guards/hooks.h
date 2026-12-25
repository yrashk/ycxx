typedef int (*Handler)(int);
typedef Handler HandlerAlias;
typedef void (*Cleanup)(void *);
typedef struct Registry {
    int marker;
    Handler start;
    Cleanup const finish;
} Hooks;
typedef const Hooks *View;
