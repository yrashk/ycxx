// N3220 §§6.2.5p31, 6.7.1p5, 6.7.7.3p6. The element types differ in qualification.
typedef unsigned short Word;
static const Word table[7];
static Word table[7]; //! error@4:13
