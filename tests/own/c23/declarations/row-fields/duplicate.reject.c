// N3220 6.2.3 and 6.7.3.2. The parenthesized name belongs to this structure.
struct Grid {
    int row;
    int (*row)[3]; //! error:11
};
