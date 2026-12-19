// N3096 6.2.1 and 6.2.3. Parentheses enclose a value until the block ends.
int main(void) {
    typedef unsigned char T;
    {
        int T = 7;
        if (sizeof(T) != sizeof(int)) return 1;
        if ((T) + 1 != 8) return 2;
    }
    T result = (T)257;
    return result != 1;
}
