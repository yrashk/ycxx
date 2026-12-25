// N3220 6.2.3 and 6.7.3.2. Changing the depth does not permit a duplicate member name.
struct Node {
    struct Node *prev, **prev; //! error:26
};
