// N3096 §§6.7.10p11, 6.9.2p2. Empty and tentative definitions default to zero.
static unsigned short size = {};
const int origin = {};
bool active = {};
unsigned char count;
unsigned char count = 3 * 7;
unsigned char count;

int main(void) {
    if (size != 0 || origin != 0 || active) return 1;
    if (count != 21) return 2;
    return 0;
}
