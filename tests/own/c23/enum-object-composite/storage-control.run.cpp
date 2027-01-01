// [dcl.enum], [basic.link] and [basic.start.static].
// EXIT: 0
enum State : int { Idle, Busy };
extern enum State mode;
State mode;

int main() {
    if (mode != 0) return 1;
    mode = Busy;
    return mode != 1;
}
