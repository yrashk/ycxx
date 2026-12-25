// N3220 6.5.3.2, 6.5.3.5 and 6.7.11p12. Advancing the copy preserves the parameter.
static int delta(const unsigned char *start) {
    const unsigned char *p = start;
    p++;
    return p[0] - start[0];
}

int main(void) {
    unsigned char bytes[] = {255, 1};
    if (delta(bytes) != -254)
        return 1;
    return 0;
}
