// N3220 6.2.3 and 6.7.3.2. Both fields introduce the same member name.
struct Pair { int left; int right; };
union Value {
    int item;
    struct Pair item; //! error:17
};
