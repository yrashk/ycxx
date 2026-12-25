// N3220 §§6.2.1, 6.5.4.4, 6.7.11p7. The declared bound is already visible.
int main(void) {
    int data[4] = {[sizeof data / sizeof(int) - 2] = 17, 19};
    if (data[0] != 0 || data[1] != 0) return 1;
    if (data[2] != 17 || data[3] != 19) return 2;
    return 0;
}
