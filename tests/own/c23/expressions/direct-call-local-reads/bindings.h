#ifndef C23_DIRECT_CALL_LOCAL_READS_BINDINGS_H
#define C23_DIRECT_CALL_LOCAL_READS_BINDINGS_H

typedef unsigned int Flags;

struct Record {
    unsigned long stamp;
};

unsigned int make_flags(int);
void *select_record(int);
int consume_readonly(const struct Record *, int, int);
int consume_mutable(struct Record *, int, int);

#endif
