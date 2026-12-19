// N3096 6.2.1p7. The array name hides the typedef only after the closing bracket.
int main(void) {
    typedef short T;
    {
        static const unsigned int T[sizeof(T)] = {1};
        if (sizeof T != sizeof(short) * sizeof(unsigned int)) return 1;
        if (T[0] != 1 || T[1] != 0) return 2;
    }
    return sizeof(T) != sizeof(short);
}
