// N3220 §§6.2.1, 6.5.4.4. The inner declarator hides the two-element array.
int main(void) {
    int data[2] = {11, 13};
    {
        int data[5] = {[sizeof data / sizeof(int) - 1] = 23};
        if (data[1] != 0 || data[4] != 23) return 1;
    }
    if (data[0] != 11 || data[1] != 13) return 2;
    return 0;
}
