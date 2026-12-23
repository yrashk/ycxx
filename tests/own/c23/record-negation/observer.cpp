// [dcl.link] and [conv.ptr]. Only the observer needs a complete Pending.
struct Pending { int value; };
struct Reading { int marker; };

extern "C" {
    int ticket_missing(const Pending *);
    int sample_missing(const Reading *);
    int ticket_present(Pending *);
    int sample_code(Reading *, int);
    unsigned long ticket_value(const Pending *, unsigned long);
}

int main() {
    Pending ticket{0};
    Reading sample{0};
    if (ticket_missing(nullptr) != 1 || ticket_missing(&ticket) != 0) return 1;
    if (sample_missing(nullptr) != 1 || sample_missing(&sample) != 0) return 2;
    if (ticket_present(nullptr) != 0 || ticket_present(&ticket) != 1) return 3;
    if (sample_code(nullptr, -11) != 17 || sample_code(&sample, -11) != -11) return 4;
    if (ticket_value(nullptr, ~0UL) != 3UL || ticket_value(&ticket, ~0UL) != ~0UL) return 5;
    return 0;
}
