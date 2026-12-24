// [class.mem.general]. Both declarators introduce the same member name.
struct Node {
    Node *prev, **prev; //! error
};
