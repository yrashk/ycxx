// N3220 6.4.5p5-6 and 6.5.4.4. Count embedded zero bytes and the single final terminator.
int main(void) {
    if (sizeof "" != 1)
        return 1;
    if (sizeof("ab\0" "cd") != 6)
        return 2;
    if (sizeof "A\0" != 3)
        return 3;
    return 0;
}
