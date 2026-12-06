int pragma_reduction(int bound);

int main() {
    return pragma_reduction(1) == 22 ? 0 : 1;
}
