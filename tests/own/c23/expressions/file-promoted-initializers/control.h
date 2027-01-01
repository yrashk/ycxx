struct Bounds { int low; int high; };
struct Range {
    int code;
    Bounds bounds;
    int tail;
};
struct Choice {
    int code;
    union { int value; int alias; };
    int tail;
};
