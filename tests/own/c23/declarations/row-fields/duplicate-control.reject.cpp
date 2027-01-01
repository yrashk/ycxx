// [class.mem.general]. The parenthesized declarator redeclares the data member.
struct Grid {
    int row;
    int (*row)[3]; //! error
};
