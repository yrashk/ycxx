// N3096 6.2.7, 6.7.2.3 and 6.7.8. Move each star into the typedef without changing its type.
#include "actions.h"
typedef int (*PollPtr)(int);
typedef long (*CountPtr)(const char *, unsigned long);
typedef void (*ResetPtr)(void *);
typedef unsigned (*StampPtr)(void);
struct Actions {
    const PollPtr poll;
    volatile CountPtr count;
    const volatile ResetPtr reset;
    StampPtr stamp;
};
