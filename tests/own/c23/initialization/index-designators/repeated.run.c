// N3220 §6.7.11p18,20. A later designation resets the positional cursor.
int main(void) {
    int data[4] = {[1] = 10, 11, 12, [1] = 20, 21};
    if (data[0] != 0 || data[1] != 20) return 1;
    if (data[2] != 21 || data[3] != 12) return 2;
    return 0;
}
