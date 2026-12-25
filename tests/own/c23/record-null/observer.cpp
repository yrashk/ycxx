// [dcl.link] and [conv.ptr]. Only this caller needs a complete Pending object.
struct Reading { int marker; };
struct Pending { int value; };

extern "C" {
    int missing(const Reading *);
    int present(const Reading *);
    int empty(Pending *);
    int occupied(Pending *);
    int absent_code(const Reading *);
    int present_code(int, const Reading *);
    int empty_code(Pending *);
    int occupied_code(int, Pending *);
}

int main() {
    Reading sample{0};
    Pending ticket{0};
    if (missing(nullptr) != 1 || missing(&sample) != 0) return 1;
    if (present(nullptr) != 0 || present(&sample) != 1) return 2;
    if (empty(nullptr) != 1 || empty(&ticket) != 0) return 3;
    if (occupied(nullptr) != 0 || occupied(&ticket) != 1) return 4;
    if (absent_code(nullptr) != 11 || absent_code(&sample) != 12) return 5;
    if (present_code(-7, nullptr) != 13 || present_code(-7, &sample) != -7) return 6;
    if (empty_code(nullptr) != 14 || empty_code(&ticket) != 15) return 7;
    if (occupied_code(-9, nullptr) != 16 || occupied_code(-9, &ticket) != -9) return 8;
    return 0;
}
