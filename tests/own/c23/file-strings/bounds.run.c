// N3096 6.2.7 and 6.7.10. The earlier bounds determine exact fit and padding.
extern unsigned char exact[3];
unsigned char exact[] = {"x\0y"};
static signed char padded[6];
static signed char padded[] = "ab";
static unsigned char empty[] = "";

int main(void) {
    if (sizeof exact != 3 || sizeof padded != 6 || sizeof empty != 1) return 1;
    if (exact[0] != 'x' || exact[1] || exact[2] != 'y') return 2;
    if (padded[0] != 'a' || padded[1] != 'b' || padded[2] || padded[3]) return 3;
    if (padded[4] || padded[5] || empty[0]) return 4;
    padded[5] = -9;
    exact[0] = 255;
    return padded[5] != -9 || exact[0] != 255;
}
