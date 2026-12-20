// N3096 6.2.1. Ending the inner block restores the file names for both initializers.
static const int limit = 19;
int values[2] = {7, 11};

int main(void) {
    {
        int limit = 5;
        typedef short values;
        if (limit != 5 || sizeof(values) != sizeof(short)) return 1;
    }
    static const int *const p = &limit;
    static int *q = values;
    if (*p != 19 || *q != 7) return 2;
    *q = 13;
    return values[0] != 13;
}
