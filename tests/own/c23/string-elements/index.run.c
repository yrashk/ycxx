// N3096 6.5.2.1 and 6.7.10. Each invocation evaluates the index once.
static int pick(int index) {
    unsigned char bytes[] = {"ab" "cd"[index++], '!'};
    if (sizeof bytes != 2 || bytes[1] != '!') return -1;
    return bytes[0] + index;
}

int main(void) {
    if (pick(0) != 'a' + 1 || pick(3) != 'd' + 4) return 1;
    return pick(4) != 5;
}
