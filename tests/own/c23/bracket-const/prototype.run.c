// N3096 6.7.6.3p6,14. A prototype cannot qualify the definition's pointer object.
int next(int [const 2]);
int next(int values[const]);

int next(int *values) {
    ++values;
    return *values;
}

int main(void) {
    int pair[2] = {13, 31};
    return next(pair) != 31;
}
