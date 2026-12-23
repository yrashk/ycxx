// N3096 6.5.1p6, 6.5.3.3p1,5, 6.8.4.1 and 6.8.6.4.
// PEER: observer.cpp
// EXIT: 0

typedef struct Pending Ticket;
typedef struct Reading { int marker; } Sample;

int ticket_missing(const Ticket *p) { return !p; }
int sample_missing(const Sample *const p) { return !((p)); }
int ticket_present(Ticket *p) { return !!p; }

int sample_code(Sample *p, int code) {
    if (!p) return 17;
    return code;
}

unsigned long ticket_value(const Ticket *p, unsigned long value) {
    unsigned long saved = value;
    if (!((p))) return (3UL);
    return ((saved));
}

// N3096 6.5.14p4. A null receiver skips the callback member access.
typedef int (*Callback)(int);
typedef struct Dispatch { Callback callback; } Dispatch;

int callback_missing(const Dispatch *p) {
    if (!p || !p->callback) return 1;
    return 0;
}
