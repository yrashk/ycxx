// N3220 6.5.17.2p1. nullptr cannot be assigned to an unsigned integer field.
typedef struct Row { unsigned int flags; } Entry;
int change(Entry *row) {
    row->flags = nullptr; //! error
    return 0;
}
