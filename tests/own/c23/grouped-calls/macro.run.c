// N3096 6.10.4. Only a name followed by an opening parenthesis invokes the macro.
static int scale(int n) {
    return n * 3;
}

#define scale(n) ((n) + 1)

int main(void) {
    if (scale(4) != 5) return 1;
    if ((scale)(4) != 12) return 2;
    return ((scale))(scale(4)) != 15;
}
