// N3096 6.2.4 and 6.7.10p11. Forming the pointer does not read an array element.
int main(void) {
    int data[3];
    int *cursor;
    cursor = data;
    cursor[0] = 11;
    cursor[1] = cursor[0] + 2;
    cursor[2] = cursor[1] + 4;
    if (data[0] != 11 || data[1] != 13 || data[2] != 17)
        return 1;
    return 0;
}
