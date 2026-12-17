// C++ [basic.start.main]. Flowing off the end of main returns zero.
// EXIT: 0
int main() {
    int value = 3;
    value = value + 4;
    if (value != 7)
        return 19;
}
