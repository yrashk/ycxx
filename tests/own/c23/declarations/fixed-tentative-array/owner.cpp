extern "C" {
extern int single[1];
extern int repeated[4];
extern int known[5];
extern int completed[3];
int supplied[2] = {13, 17};
}

int main() {
    if (single[0] != 0 || repeated[3] != 0) return 1;
    if (known[4] != 0 || completed[2] != 0) return 2;
    if (supplied[0] != 13 || supplied[1] != 17) return 3;
    single[0] = 11;
    repeated[3] = 19;
    known[4] = 23;
    completed[2] = 29;
    if (single[0] != 11 || repeated[3] != 19) return 4;
    if (known[4] != 23 || completed[2] != 29) return 5;
    if (known[0] != 0 || completed[0] != 0) return 6;
    return 0;
}
