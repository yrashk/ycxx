// N3220 6.7.3.4p9 and 6.7.7.2p2. Identical member lists cannot substitute for tag identity.
struct Height { int value; };
struct Width { int value; };
typedef const struct Height *Measure;
typedef const struct Width *Measure; //! error:29
