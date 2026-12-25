// N3220 6.3.1.2, 6.3.1.3 and 6.5.5. All signed destinations can represent the value.
static int check(int value) {
    if ((bool)value != 1)
        return 1;
    if ((bool)(value + 73) != 0)
        return 2;
    if ((char)-value != 73)
        return 3;
    if ((signed char)value != -73)
        return 4;
    if ((short)value != -73)
        return 5;
    if ((long)value != -73L)
        return 6;
    if ((long long)(short)value != -73LL)
        return 7;
    return 0;
}

int main(void) {
    if ((int)(2UL) - 3 >= 0)
        return 8;
    return check(-73);
}
