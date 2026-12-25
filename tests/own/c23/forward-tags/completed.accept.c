// N3096 6.7.2.3p4,5,11. A later forward declaration leaves the defined type complete.
struct Unit;
struct Unit { int count; };
struct Unit;
struct Pack {
    struct Unit item;
};
