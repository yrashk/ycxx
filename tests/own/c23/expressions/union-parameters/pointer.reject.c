// N3096 6.7.6.1 and 6.7.6.3. The aliased pointee is still a distinct type.
union Left { int value; };
union Right { int value; };
typedef union Left Alias;
int inspect(Alias *item);
int inspect(union Right *item);
//! error@6:5
