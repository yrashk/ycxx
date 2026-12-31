struct Sample {
    int head;
    struct { int start; int end; };
    union { int code; int alias; };
    struct { int level; };
    int guard;
};
