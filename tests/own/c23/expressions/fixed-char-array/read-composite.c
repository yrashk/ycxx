extern const char version[5];
extern const char empty[1];
extern const char payload[4];
extern const char tag[3];
extern const char padded[5];

int main(void) {
    if (version[0] != 'v' || version[1] != '2' || version[2] != '.' ||
        version[3] != '4' || version[4] != 0)
        return 1;
    if (empty[0] != 0)
        return 2;
    if ((unsigned char)payload[0] != 128 || payload[1] != 0 ||
        (unsigned char)payload[2] != 255 || payload[3] != 0)
        return 3;
    if (tag[0] != 'a' || tag[1] != 0 || tag[2] != 'b')
        return 4;
    if (padded[0] != 'A' || padded[1] != 'B' || padded[2] != 0 ||
        padded[3] != 0 || padded[4] != 0)
        return 5;
    return 0;
}
