// N3096 6.3.1.3, 6.5.3.1 and 6.5.16.2. On the targets, char is 8 bits and short is 16.
int main(void) {
    unsigned char byte = 255;
    unsigned short word = 0;
    if (++byte != 0 || byte != 0)
        return 1;
    if (byte-- != 0 || byte != 255)
        return 2;
    if (--word != 65535 || word != 65535)
        return 3;
    if (word++ != 65535 || word != 0)
        return 4;
    return 0;
}
