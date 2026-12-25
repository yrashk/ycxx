int main(void) {
    if (invoke(twice, -7) != -14 || calls != 1 || last != -7) return 1;
    if (named(11) != 8 || calls != 1) return 2;
    send(twice);
    if (calls != 2 || last != 5) return 3;
    return pass_null() != 1;
}
