extern "C" {
extern int single;
extern int repeated;
extern int separate;
}

int main() {
    if (single != 0 || repeated != 0 || separate != 0)
        return 1;
    repeated = 17;
    if (single != 0 || separate != 0)
        return 2;
    single = -3;
    separate = 9;
    if (repeated != 17 || single != -3 || separate != 9)
        return 3;
    return 0;
}
