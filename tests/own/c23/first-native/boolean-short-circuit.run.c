static bool touch(int *count) {
    *count += 1;
    return true;
}

int main(void) {
    int count = 0;
    bool no = 0;
    bool yes = -4;

    if (yes != true || no != false)
        return 1;
    if (no && touch(&count))
        return 2;
    if (!(yes || touch(&count)))
        return 3;
    if (count != 0)
        return 4;
    if (!(yes && touch(&count)) || count != 1)
        return 5;
    if (!(no || touch(&count)) || count != 2)
        return 6;
    return 0;
}
