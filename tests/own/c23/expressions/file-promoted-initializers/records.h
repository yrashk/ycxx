struct Range {
    int code;
    struct { int low; int high; };
    int tail;
};
struct Choice {
    int code;
    union { int value; int alias; };
    int tail;
};
