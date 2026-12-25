extern "C" {
unsigned short c_pack(signed char, unsigned char, short, unsigned short,
                      bool, char, int, int, signed char, unsigned short, bool, unsigned char);
signed char c_signed(short);
unsigned char c_byte(int);
short c_short(signed char);
bool c_truth(int);
char c_char(char);
}

int main() {
    if (c_pack(-91, 237, -23123, 59123, true, 'Q', 17, -42, -73, 61234, false, 251) != 61485)
        return 1;
    if (c_short(c_signed(-113)) != -22600)
        return 2;
    if (c_byte(-1) != 255 || c_byte(256) != 0)
        return 3;
    if (!c_truth(65536) || c_truth(0))
        return 4;
    if (c_char('Z') != 'Z')
        return 5;
    return 0;
}
