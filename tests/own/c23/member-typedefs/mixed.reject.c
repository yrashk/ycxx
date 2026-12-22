// N3220 6.7.3.1p2. The typedef name alone supplies the type specifier.
typedef int Word;
struct Block {
    Word unsigned value; //! error:10
};
