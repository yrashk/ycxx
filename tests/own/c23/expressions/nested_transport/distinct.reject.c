// N3096 6.2.7 and 6.7.6.3. A shared nested type does not unify the outer tags.
struct Item { int left; int right; };
union Input { struct Item item; int n; };
union Output { struct Item item; int n; };
int submit(union Input);
int submit(union Output value) { return value.n; } //! error:5
