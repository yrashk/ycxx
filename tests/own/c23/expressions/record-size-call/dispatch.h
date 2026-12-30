#ifndef C23_RECORD_SIZE_CALL_DISPATCH_H
#define C23_RECORD_SIZE_CALL_DISPATCH_H

typedef struct RecordLayout {
    unsigned char tag;
    unsigned long serial;
    unsigned short count;
} RecordLayout;
typedef RecordLayout Sample;

typedef int (*Visit)(const void *, unsigned long, unsigned long);
struct Dispatch {
    int marker;
    Visit visit;
    void *context;
};

int deliver(const void *, unsigned long product, unsigned long size);

#endif
