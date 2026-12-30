#ifndef C23_OPAQUE_RECORD_STORE_H
#define C23_OPAQUE_RECORD_STORE_H

struct Record {
    unsigned long serial;
};

struct Opaque;
typedef struct Opaque OpaqueAlias;
typedef void *(*Acquire)(int);

struct Holder {
    int prefix;
    Acquire acquire;
    struct Opaque *state;
    unsigned long suffix;
};

void *acquire_direct(int);

#endif
