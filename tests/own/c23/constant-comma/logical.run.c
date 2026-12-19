// N3096 6.5.13-14 and 6.6p3. Neither comma operand is evaluated.
static int off = 0 && (1 / 0, 1);
static int on = 1 || (1, 1 / 0);

int main(void) {
    return off != 0 || on != 1;
}
