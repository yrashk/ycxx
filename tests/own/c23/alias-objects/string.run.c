// N3096 6.7.10p15. Exact fit omits the final null. Shorter text leaves a zero tail.
typedef char Tag[3];
typedef char Buffer[6];

int main(void) {
    Tag tag = "red";
    Buffer text = "a\0" "b";
    if (tag[0] != 'r' || tag[1] != 'e' || tag[2] != 'd') return 1;
    if (text[0] != 'a' || text[1] != 0 || text[2] != 'b') return 2;
    if (text[3] || text[4] || text[5]) return 3;
    text[4] = tag[1];
    return text[4] != 'e';
}
