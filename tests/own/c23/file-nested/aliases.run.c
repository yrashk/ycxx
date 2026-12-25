// N3096 6.7.8. An added star refers to the pointer object named by the typedef.
typedef short *Entry;
static short value = 31;
Entry current = &value;
Entry *saved = {&current};
extern short **saved;

short **address(void);
Entry *address(void) {
    return saved;
}

int main(void) {
    if (address() != &current || **address() != 31) return 1;
    **saved = -17;
    return value != -17;
}
