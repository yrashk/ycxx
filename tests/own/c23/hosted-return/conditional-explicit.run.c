// N3096 5.1.2.2.3p1 and 6.8.6.4. A taken return preserves its value.
// EXIT: 19
int main(void) {
    int value = 3;
    value = value + 4;
    if (value == 7)
        return 19;
}
