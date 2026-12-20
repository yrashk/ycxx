// N3096 6.6 and 6.7.10. Retain both the element qualifier and the byte offset.
int main(void) {
    static const char text[] = "abc";
    static const char *const suffix = text + 1;
    return suffix[0] != 'b' || suffix[1] != 'c' || suffix[2];
}
