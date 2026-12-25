// [expr.sizeof]. Unevaluated operands do not require definitions.
extern int *slots[2 + 1];
extern int *slots[3];

int main() {
    return sizeof slots != 3 * sizeof(int *);
}
