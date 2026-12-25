// N3096 6.5.3.4. A parameter hides the file typedef and supplies an unevaluated operand.
typedef char Unit;
static int inspect(int Unit, short *ptr) {
    static int sizes[3] = {sizeof(Unit), sizeof ptr, sizeof *ptr};
    if (sizes[0] != sizeof(int) || sizes[1] != sizeof(short *)) return 1;
    return sizes[2] != sizeof(short);
}

int main(void) {
    if (sizeof(Unit) != 1) return 1;
    return inspect(7, nullptr);
}
