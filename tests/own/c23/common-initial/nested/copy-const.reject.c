// N3096 6.5.2.3 and 6.5.16. The destination inherits const.
void bad(void)
{
    struct Frame { struct { int key; } row; };
    struct Frame source;
    const struct Frame target = {};
    source.row.key = 17;
    target.row = source.row;
}
//! error@8:16
