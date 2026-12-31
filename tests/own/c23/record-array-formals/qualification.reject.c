// N3220 6.7.4.1 and 6.7.7.4. Array adjustment preserves element const.
struct Slot { int index; };
int scan(struct Slot *);
int scan(const struct Slot slots[]); //! error:5
