// WG14 N3096 §6.5.7, §6.5.10, §6.5.11. Reflected CRC-32 with unsigned shifts.
static unsigned long crc32(const unsigned char *data, unsigned length) {
    unsigned long crc = 0xffffffffUL;
    for (unsigned i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            unsigned long feedback = (crc & 1UL) ? 0xedb88320UL : 0UL;
            crc = (crc >> 1) ^ feedback;
        }
    }
    return crc ^ 0xffffffffUL;
}

int main(void) {
    const unsigned char digits[] = {49, 50, 51, 52, 53, 54, 55, 56, 57};
    const unsigned char binary[] = {0, 255};
    if (crc32(digits, 0) != 0)
        return 1;
    if (crc32(binary, 1) != 0xd202ef8dUL)
        return 2;
    if (crc32(binary + 1, 1) != 0xff000000UL)
        return 3;
    if (crc32(digits, 9) != 0xcbf43926UL)
        return 4;
    return 0;
}
