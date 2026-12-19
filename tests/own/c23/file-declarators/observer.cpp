extern "C" {
extern int first, rows[3], pending, later[2], last;
int supplied = 5;
}

int main() {
    if (first != 17 || last != 25 || supplied != 5) return 1;
    if (pending || rows[0] || rows[1] || rows[2] || later[0] || later[1]) return 2;
    rows[2] = 13;
    later[1] = 7;
    pending = 3;
    if (first != 17 || last != 25 || rows[2] != 13 || later[1] != 7 || pending != 3)
        return 3;
    return 0;
}
