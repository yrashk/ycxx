// N3096 6.3.1.2 and 6.5.16.2. Both -1 and 2 convert to true.
int main(void) {
    _Bool flag = false;
    if (flag-- != false || flag != true)
        return 1;
    if (++flag != true || flag != true)
        return 2;
    if (--flag != false || flag != false)
        return 3;
    if (flag++ != false || flag != true)
        return 4;
    return 0;
}
