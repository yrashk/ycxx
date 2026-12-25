// N3096 6.3.1.1-3 and 6.5.2.2. Convert each argument to its declared parameter type.
// PEER: cpp-provider.cpp
short peer_check(bool, unsigned short, signed char, short, char, unsigned char, int, int,
                 unsigned char, short, _Bool, signed char);
unsigned char peer_byte(int);
signed char peer_signed(short);
unsigned short peer_wide(unsigned char);
bool peer_truth(int);
char peer_char(char);

static int check(int minus_one, int high) {
    if (peer_check(high, minus_one, -17, -24567, 'V', 241, 3, 81,
                   minus_one, -12345, high, -101) != -30001)
        return 1;
    if (peer_wide(peer_byte(minus_one)) != 65280)
        return 2;
    if (peer_signed(-121) != -121)
        return 3;
    if (!peer_truth(high) || peer_truth(0))
        return 4;
    if (peer_char('R') != 'R')
        return 5;
    return 0;
}

int main(void) {
    return check(-1, 65536);
}
