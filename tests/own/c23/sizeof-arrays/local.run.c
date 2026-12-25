// N3096 6.2.1 and 6.6. Only the type of the automatic array affects the offset.
static int values[] = {2, 3, 5, 7};
static char width[1];

int main(void) {
    {
        char width[3];
        static int *last = values + sizeof width;
        if (*last != 7) return 1;
        *last = 11;
    }
    static int *next = &values[sizeof width];
    return *next != 3 || values[3] != 11;
}
