// N3096 6.2.1 and 6.2.2. Disjoint blocks name the same external object.
int main(void) {
    int *p;
    {
        extern int value;
        if (value != 0) return 1;
        p = &value;
        value = 19;
    }
    {
        extern int value;
        extern int value;
        if (p != &value || value != 19) return 2;
        ++value;
    }
    return *p != 20;
}

int value;
