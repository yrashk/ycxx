// N3096 6.2.2 and 6.9.2. Repeated declarations name one zero-initialized object each.
typedef int Pair[2];
static Pair hidden;
extern int hidden[];
static int hidden[2];
Pair visible;
int visible[2];

int main(void) {
    if (hidden[0] || hidden[1] || visible[0] || visible[1]) return 1;
    hidden[0] = 13;
    visible[1] = 17;
    return hidden[0] != 13 || hidden[1] || visible[0] || visible[1] != 17;
}
