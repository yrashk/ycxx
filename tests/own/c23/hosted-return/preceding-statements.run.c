// N3096 5.1.2.2.3p1. The last expression statement does not supply the exit status.
// EXIT: 0
int main(void) {
    int value = 11;
    value = value + 3;
}
