struct Sorter {
    unsigned flags;
    volatile int *head, scratch, *const reserve;
    unsigned end;
};
