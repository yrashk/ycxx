// N3220 6.3.2.3p3-4 and 6.5.10p2-6. Each comparison returns int, including through a guard.
// PEER: observer.cpp
typedef struct Reading { int marker; } Sample;
typedef const struct Reading *View;
typedef struct Pending Ticket;
typedef struct Pending *Handle;

int missing(const Sample *const p) { return ((p) == (nullptr)); }
int present(View p) { return nullptr != p; }
int empty(Ticket *p) { return (0x0UL) == (p); }
int occupied(struct Pending *p) { return p != 0; }

int absent_code(const struct Reading *p) {
    if (nullptr == (p)) return 11;
    return 12;
}

int present_code(int code, Sample const *p) {
    if ((p) != (nullptr)) return code;
    return 13;
}

int empty_code(Handle const p) {
    if (p == 0) return 14;
    return 15;
}

int occupied_code(int code, Ticket *p) {
    if (0 != p) return code;
    return 16;
}
