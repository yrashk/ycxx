int main(void) {
    struct Tally state = {4294967305UL, 7U, 23};
    if (clear(&state)) return 1;
    if (state.wide != 0UL || state.small != 0U) return 2;
    return state.untouched != 23;
}
