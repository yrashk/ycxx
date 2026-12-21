// N3096 6.5.3.4 and 6.9. No definition is required for this unevaluated call.
long absent(int n);

int main(void) {
    int n = 2;
    if (sizeof (((absent))(n++)) != sizeof(long)) return 1;
    return n != 2;
}
