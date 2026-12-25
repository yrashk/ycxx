// N3220 6.8.4p3 and 6.8.6. A null body leaves the for step intact.
int main(void) {
    int i = 0;
    for (; i < 3; ++i)
        ;
    do ; while (0);
    while (0)
        ;
    if (i != 3)
        return 1;
    return 0;
}
