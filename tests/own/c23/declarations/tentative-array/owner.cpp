extern "C" {
extern int single[1];
extern int repeated[1];
int supplied[1] = {31};
}

int main() {
    if (single[0] != 0 || repeated[0] != 0) return 1;
    if (supplied[0] != 31) return 2;
    single[0] = 7;
    repeated[0] = 19;
    if (single[0] != 7 || repeated[0] != 19) return 3;
    if (supplied[0] != 31) return 4;
    return 0;
}
