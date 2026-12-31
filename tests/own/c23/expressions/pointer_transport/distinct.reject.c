// N3096 6.2.7 and 6.7.6.3. The enclosing tags differ despite identical pointer fields.
struct Origin { int *slot; unsigned int mask; };
struct Replica { int *slot; unsigned int mask; };
int inspect(struct Origin);
int inspect(struct Replica value) { return 0; } //! error:5
