// N3096 6.2.7, 6.7.2.2p20 and 6.9.2.
// EXIT: 0
enum State : int { Low = -3, Idle = 0 };
extern int mode;
extern enum State mode;
enum State mode;

int main(void) {
    if (mode != Idle) return 1;
    mode = Low;
    return mode != -3;
}
