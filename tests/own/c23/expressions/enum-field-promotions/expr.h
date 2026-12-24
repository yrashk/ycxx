enum Op { Low = 0, Other = 7, High = 42 };
enum Delta { Down = -3, Flat = 0, Up = 5 };
struct Expr {
    unsigned char pad[1];
    enum Op op;
    enum Delta delta;
    int tail;
};
