// [dcl.init.aggr]. Explicit values and the omitted tail all remain writable.
using Code = unsigned short;
static Code codes[3] = {17, 9};
bool flags[] = {false, true};

int main() {
    if (codes[0] != 17 || codes[2] || flags[0] || !flags[1]) return 1;
    codes[2] = 500;
    flags[0] = true;
    return codes[2] != 500 || !flags[0];
}
