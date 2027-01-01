// [dcl.enum] and [basic.link]. All declarations must retain the enum type.
// EXIT: 0
enum State : int { Low = -3, Idle = 0 };
extern State mode;
extern enum State mode;
enum State mode;

int main(void) {
    if (mode != Idle) return 1;
    mode = Low;
    return mode != -3;
}
