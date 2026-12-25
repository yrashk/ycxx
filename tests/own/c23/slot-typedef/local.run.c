// N3096 6.2.4 and 6.7.8. Each call sees the slot saved by its predecessor.
static int step(void) {
    typedef int *Link, *Links[1 + 2];
    static int cells[2] = {5, 8};
    static Links links = {cells, &cells[1]};
    Link saved = links[0];
    if (links[2] != nullptr) return -1;
    if (sizeof(Links) != 3 * sizeof(Link)) return -2;
    links[0] = links[1];
    return *saved;
}

int main(void) {
    if (step() != 5) return 1;
    return step() != 8;
}
