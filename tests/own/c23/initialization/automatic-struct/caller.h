int main(void) {
    if (active_case() != 11 || null_case() != 12 || empty_case() != 13) return 1;
    if (empty_case() != 13 || active_case() != 11 || null_case() != 12) return 2;
    return 0;
}
