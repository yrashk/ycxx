// N3096 6.4.5. The literal contents are readable through both pointer types.
char *plain = "a\0" "bc";
static const char *message = {"x" "yz"};
const char *empty = "";

int main(void) {
    if (plain[0] != 'a' || plain[1] || plain[2] != 'b' || plain[3] != 'c' || plain[4]) return 1;
    if (message[0] != 'x' || message[1] != 'y' || message[2] != 'z' || message[3]) return 2;
    return *empty != 0;
}
