#ifdef __STDC_NO_VLA__
#error this fixture requires variable length arrays with automatic storage duration
#endif

static int add_endpoints(int a, int b, int c, int d, int e, int f, int g, int h,
                         const int *row, int length) {
    return a + b + c + d + e + f + g + h + row[0] + row[length - 1];
}

static int check_scopes(int length) {
    int outer[length];
    outer[0] = 17;
    outer[length - 1] = 29;

    int total = 0;
    for (int i = 0; i < 5; ++i) {
        int inner[length + i];
        inner[0] = i + 2;
        inner[length + i - 1] = i + 5;
        if (i == 1)
            continue;
        total += add_endpoints(1, 2, 3, 4, 5, 6, 7, 8, inner, length + i);
        if (i == 3)
            break;
    }

    {
        int inner[length + 1];
        inner[length] = 43;
        total += inner[length];
        goto done;
    }

done:
    if (outer[0] != 17 || outer[length - 1] != 29)
        return 1;
    if (total != 182)
        return 2;
    return 0;
}

int main(void) {
    if (check_scopes(3) != 0)
        return 1;
    if (check_scopes(6) != 0)
        return 2;
    return 0;
}
