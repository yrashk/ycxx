struct Coordinates { int x; int y; };
struct Point {
    int head;
    Coordinates position;
    int tail;
};
struct Entry {
    int head;
    union { int value; int alias; };
    int tail;
};
