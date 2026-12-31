struct Span { int start; int end; };
struct Reading { int level; };
struct Sample {
    int head;
    Span span;
    union { int code; int alias; };
    Reading reading;
    int guard;
};
