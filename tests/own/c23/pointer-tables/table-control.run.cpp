// [dcl.init.aggr]. Retain the addresses and null-fill the missing slot.
static int left = 7;
static int right = 11;
static int *slots[3] = {&left, &right};

int main() {
    if (slots[2] || *slots[0] != 7) return 1;
    slots[2] = slots[1];
    *slots[2] = 17;
    return right != 17;
}
