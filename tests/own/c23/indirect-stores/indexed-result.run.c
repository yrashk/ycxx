// N3096 6.5.2.1 and 6.5.16p3. Parentheses preserve the selected element.
static int replace(int *p, int i) {
    int saved = (p[i]) = 13;
    return (i[p]) = saved + 4;
}

int main(void) {
    int values[] = {2, 3, 5};
    if (replace(values, 1) != 17)
        return 1;
    if (values[1] != 17)
        return 2;
    if (values[0] != 2 || values[2] != 5)
        return 3;
    return 0;
}
