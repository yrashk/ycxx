#ifndef C23_ENUM_CALL_LOCAL_GUARD_CONTRACTS_H
#define C23_ENUM_CALL_LOCAL_GUARD_CONTRACTS_H

typedef unsigned int Flags;
typedef int (*Report)(int);

struct Record {
    unsigned long serial;
};

typedef enum { ReplyLow = -31, ReplyReady = -13, ReplyHigh = 29 } Reply;
typedef Reply Result;
enum { ExpectedReply = -13 };

unsigned int provision_flags(int);
void *acquire_record(int);
Result initialize_record(const struct Record *, Report, void *, int);
Reply initialize_record(const struct Record *, Report, void *, int);
void release_record(int);

#endif
