// N3220 6.5.5 and 6.7.3.3. A fixed base determines the conversions before the definition.
// EXIT: 0
enum Byte : unsigned char;
enum Offset : signed short;
int byte_value(int x) { return (enum Byte)x; }
int shift(int x) { return +(enum Offset)x; }
enum Byte : unsigned char { zero = 0 };
enum Offset : signed short { center = 0 };
int main(void) {
    static int cached = (enum Byte)511;
    if (cached != 255) return 5;
    if (byte_value(-1) != 255) return 1;
    if (byte_value(519) != 7) return 2;
    if (shift(-300) != -300) return 3;
    if (shift(31000) != 31000) return 4;
    return 0;
}
