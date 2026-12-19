// [dcl.array] and [dcl.init.aggr]. The initializer completes the array.
extern int scores[];
int scores[] = {-7, 0, +19,};
extern int scores[3];

int main() {
    if (sizeof scores != 3 * sizeof(int)) return 1;
    if (scores[0] != -7 || scores[1] || scores[2] != 19) return 2;
    scores[2] = 42;
    return scores[2] != 42;
}
