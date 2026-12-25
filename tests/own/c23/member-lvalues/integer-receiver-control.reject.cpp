// [expr.ref] and [expr.assign]. Access through a pointer to const yields a const lvalue.
typedef struct Row { unsigned long serial; } Entry;
int change(const Entry *row) {
    row->serial = 3UL; //! error
    return 0;
}
