#ifndef MEMBER_TRUTH_RECORDS_H
#define MEMBER_TRUTH_RECORDS_H

struct PendingState;
typedef int (*MemberHook)(int);

struct StreamState {
    int marker;
    void *state;
    const struct PendingState *const pending;
    MemberHook zalloc;
};

#endif
