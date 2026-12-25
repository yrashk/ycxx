// N3096 6.7.6.3p14 and 6.8.6.4p3. Return conversion precedes the next parameter conversion.
unsigned char narrow(int);
bool truth(int);
int widen(unsigned short);

unsigned char narrow(int value) {
    return value;
}

_Bool truth(int value) {
    return value;
}

int widen(const unsigned short value) {
    return value;
}

int main(void) {
    if (widen(narrow(-1)) != 255)
        return 1;
    if (widen(narrow(256)) != 0)
        return 2;
    if (!truth(256) || truth(narrow(256)))
        return 3;
    if (sizeof narrow(0) != 1)
        return 4;
    return 0;
}
