int main(void) {
    struct Single one = {};
    struct Triple three = {};
    one.lane[0] = -41;
    three.lane[0] = -47;
    three.lane[1] = 53;
    three.lane[2] = -59;
    return check_stack(1, 2, 3, 4, 5, 6, 7, 8, 9, one, 43, three, 61);
}
