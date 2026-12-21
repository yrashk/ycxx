// N3096 6.7.3 and 6.7.10. Pointers to const characters can be replaced.
typedef const char *Names[2];
static Names first = {"ab", "cd"}, second = {};
int main(void) {
    if (second[0] != nullptr || second[1] != nullptr) return 1;
    second[1] = first[0];
    first[0] = first[1];
    return first[0][1] != 'd' || second[1][1] != 'b';
}
