// [dcl.init.aggr]. Fixed bounds leave one value-initialized element.
int offsets[3] = {-17, +25,};
unsigned int masks[2] = {1U, 2U};

int main() {
    if (offsets[0] != -17 || offsets[1] != 25 || offsets[2]) return 1;
    if (masks[0] != 1 || masks[1] != 2) return 2;
    offsets[2] = -3;
    masks[0] = 9;
    return offsets[2] != -3 || masks[0] != 9;
}
