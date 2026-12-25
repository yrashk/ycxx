// N3220 6.2.3p1 and 6.7.1p4. A second declarator cannot reuse the scalar member's name.
typedef unsigned int Count;
struct Policy { Count repeat,
    repeat[2]; char tag; }; //! error:5
