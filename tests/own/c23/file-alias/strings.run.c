// N3096 6.7.10. The typedef supplies the exact bound for each mutable string.
typedef char Tag[3];
typedef char Byte;
const Byte text[] = "ab";
const Tag text2 = "xy";
static Tag local = "a\0b";
Tag exported = "xyz";

int main(void) {
    if (sizeof text != 3 || sizeof text2 != 3) return 3;
    if (text[0] != 'a' || text[1] != 'b' || text[2]) return 4;
    if (text2[0] != 'x' || text2[1] != 'y' || text2[2]) return 5;
    if (local[0] != 'a' || local[1] || local[2] != 'b') return 1;
    if (exported[0] != 'x' || exported[1] != 'y' || exported[2] != 'z') return 2;
    local[1] = '!';
    exported[0] = '?';
    return local[1] != '!' || exported[0] != '?';
}
