// N3220 6.3.1.1–3, 6.5.3.4 and 6.5.17.2–3. The supported targets have eight-bit bytes.
// EXIT: 0
struct Bytes { char letter; signed char delta; unsigned char count; bool live; };

int main(void) {
    struct Bytes row;
    int input = 506;
    row.letter = 65;
    row.delta = -91;
    row.count = input;
    row.live = 0x100000000ULL;
    if (row.letter != 65 || row.delta != -91 || row.count != 250 || row.live != 1) return 1;
    row.letter += 2;
    row.delta /= 3;
    row.count += 10;
    row.live += 255;
    if (row.letter != 67 || row.delta != -30 || row.count != 4 || row.live != 1) return 2;
    row.live -= 1;
    if (row.live != 0) return 3;
    row.live = -256;
    if (row.live != 1) return 4;
    row.live = 0;
    return row.live != 0 || row.count != 4 || row.letter != 67;
}
