int main(void) {
    if (omitted(43) || spelled(-17) || reversed(-59, 31)) return 1;
    if (omitted(-67) || spelled(0) || reversed(97, -83)) return 2;
    if (difference(-13, 19) != -32) return 3;
    return visits != 6;
}
