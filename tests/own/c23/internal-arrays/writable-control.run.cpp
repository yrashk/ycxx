// [basic.link], [dcl.init.aggr]. The extern declaration retains the internal array.
static int values[] = {-1, 3};
extern int values[2];
static unsigned int tail[3] = {8};

int main() {
    if (values[0] != -1 || values[1] != 3) return 1;
    if (tail[0] != 8 || tail[1] || tail[2]) return 2;
    values[0] = -4;
    tail[2] = 11;
    return values[0] != -4 || tail[2] != 11;
}
