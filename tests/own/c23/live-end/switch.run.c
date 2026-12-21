// N3096 6.8.4.2 and 6.8.6.3. A break can lead to a discarded result.
static int route(int key, int *out) {
    switch (key) {
    case 1:
        *out += 5;
        break;
    case 2:
        return *out;
    default:
        *out += 7;
        break;
    }
    ++*out;
}

int main(void) {
    int n = 0;
    route(1, &n);
    if (n != 6) return 1;
    route(0, &n);
    return route(2, &n) != 14;
}
