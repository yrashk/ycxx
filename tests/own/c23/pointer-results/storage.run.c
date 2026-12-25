// N3096 §§6.2.4p3, 6.8.6.4p3. The address survives the call.
static int saved = 7;

int *location(void) {
    return &saved;
}

int main(void) {
    int *p = location();
    if (p != &saved || *p != 7) return 1;
    *p = 13;
    if (location() != p || saved != 13) return 2;
    return 0;
}
