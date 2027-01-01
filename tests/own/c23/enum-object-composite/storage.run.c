// N3096 6.7.2.2p20 and 6.2.7.
// EXIT: 0
enum State : int { Idle, Busy };
extern enum State mode;
extern int mode;
int mode;

int main(void) {
    if (mode != 0) return 1;
    mode = Busy;
    return mode != 1;
}
