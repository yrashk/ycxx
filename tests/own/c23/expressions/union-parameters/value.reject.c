// N3096 6.2.7 and 6.7.6.3. Equal layouts cannot reconcile different union tags.
union Left { int value; };
union Right { int value; };
typedef union Right Alias;
int consume(union Left item);
int consume(Alias item) { return item.value; }
//! error@6:5
