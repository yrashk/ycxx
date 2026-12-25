// N3096 6.8.2 and 6.7.10p11. The statement precedes three unread automatic objects.
// EXIT: 3
struct Entry { int code; };
int main(void) {
    int n = 1;
    n = 3;
    struct Entry a, b, c;
    return n;
}
