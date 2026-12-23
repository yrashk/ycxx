// N3096 6.2.4p5-6, 6.7.6.1 and 6.7.10p11. Neither pointer is read.
// EXIT: 53
struct Lane { int sequence; };
struct Waiting;
#define LOCAL_SPACE

int scan(int amount) {
    struct Lane LOCAL_SPACE *cursor;
    int checkpoint = amount;
    return checkpoint;
}

int queue(int amount) {
    struct Waiting *pending;
    int saved = amount;
    return saved;
}

int main(void) {
    if (scan(-17) != -17) return 1;
    return queue(53);
}
