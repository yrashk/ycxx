// N3096 6.7.10. Alternate ordinary lists, braced strings and bare strings.
static char rows[4][3] = {{'a', 'b'}, {"cd"}, "efg", {'h'}};

int main(void) {
    if (rows[0][1] != 'b' || rows[0][2] || rows[1][1] != 'd' || rows[1][2]) return 1;
    return rows[2][2] != 'g' || rows[3][0] != 'h' || rows[3][1];
}
