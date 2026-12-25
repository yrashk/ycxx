#ifndef C23_CALLBACK_MEMBER_CALL_DISPATCH_H
#define C23_CALLBACK_MEMBER_CALL_DISPATCH_H

typedef int (*Evaluate)(int, int, int);
#define Accent 9

struct DispatchTable {
    int marker;
    Evaluate const selected;
    Evaluate alternate;
};

#endif
