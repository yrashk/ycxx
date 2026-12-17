// N3096 §§6.3.1.2–3, 6.5.16p3, 6.5.16.2p4. Assume 8-bit bytes.
int main(void) {
    unsigned char byte = 250;
    int result = byte += 10;
    if (result != 4 || byte != 4) return 1;
    result = byte <<= 7;
    if (result != 0 || byte != 0) return 2;

    bool flag = true;
    result = flag += 255;
    if (result != 1 || flag != 1) return 3;
    result = flag -= 1;
    if (result != 0 || flag != 0) return 4;
    return 0;
}
