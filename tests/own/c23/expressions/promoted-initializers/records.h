struct Point {
    int head;
    struct { int x; int y; };
    int tail;
};
struct Entry {
    int head;
    union { int value; int alias; };
    int tail;
};
