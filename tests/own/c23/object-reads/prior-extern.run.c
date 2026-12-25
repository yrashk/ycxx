// N3096 6.2.1p7 and 6.2.2p2. The declaration before the function makes the name visible.
// EXIT: 23
extern int result;

int main(void) {
    return result;
}

int result = 23;
