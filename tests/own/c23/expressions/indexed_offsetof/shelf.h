struct Tick { int code; char grade; };
struct Shelf {
    char marker;
    short labels[5];
    int weights[2][3];
    struct Tick ticks[4];
};
typedef struct Shelf Rack;
