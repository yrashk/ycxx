// N3096 6.9.1p12. Neither call uses a boolean result.
static bool mark(int *visits) {
    ++*visits;
}

int main(void) {
    int count = 0;
    mark(&count);
    (void)mark(&count);
    return count != 2;
}
