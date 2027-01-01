// [expr.ref] and [expr.ass]. The pointed-to object is const.
struct Box { int x; };
const struct Box *get(void);
void bad(void)
{
    get()->x = 7; //! error
}
