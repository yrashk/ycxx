// N3096 6.4.5 and 6.7.10. Count rows independently of string lengths.
int main(void) {
    char names[][4] = {"a", "bcd", "xy"};
    if (sizeof names != 12 || names[0][1] || names[1][3]) return 1;
    return names[1][2] != 'd' || names[2][1] != 'y' || names[2][3];
}
