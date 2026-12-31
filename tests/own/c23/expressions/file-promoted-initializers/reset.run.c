// N3096 6.7.10. Initializing the whole union again starts at its first named member.
// PEER: reset_observer.c
// EXIT: 0
union U { int word; unsigned char byte; };
struct S { union U u; };

struct S s = {.u.byte = 7, .u = 513};
struct S braced = {.u.byte = 11, .u = {769}};
struct S explicit_word = {.u.byte = 13, .u = {.word = 1025}};
