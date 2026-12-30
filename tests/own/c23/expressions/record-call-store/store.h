#ifndef C23_RECORD_CALL_STORE_H
#define C23_RECORD_CALL_STORE_H

typedef struct Entry {
    unsigned char tag;
    unsigned long serial;
    unsigned short count;
} Entry;
typedef Entry Record;

typedef void *(*Acquire)(void *, unsigned long, unsigned long);
struct Provider {
    int marker;
    Acquire allocate;
    void *context;
    unsigned long stamp;
};

void *acquire_direct(void *, unsigned long, unsigned long);

#endif
