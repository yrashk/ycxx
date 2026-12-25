// N3220 6.5.3.2p2, 6.5.17.2 and 6.5.3.5.
int main(void) {
    int index[] = {2, 0, 1};
    int data[] = {4, 6, 9};
    int i = 0;
    data[index[i]] = data[index[1]] + 4;
    data[index[2]]++;
    if (data[0] != 4)
        return 1;
    if (data[1] != 7)
        return 2;
    if (data[2] != 8)
        return 3;
    return 0;
}
