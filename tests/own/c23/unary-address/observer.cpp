extern "C" int reading;

extern "C" int inspect(int *p) {
    if (p != &reading)
        return 1;
    if (*p != 17)
        return 2;
    *p = 41;
    if (reading != 41)
        return 3;
    return 0;
}
