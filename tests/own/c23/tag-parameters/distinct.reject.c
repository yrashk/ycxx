// N3220 6.7.3.4p9 and 6.7.7.4p14. Equal member lists cannot substitute for tag identity.
struct Width { int value; };
struct Height { int value; };
int measure(struct Width *);
int measure(struct Height *); //! error:5
