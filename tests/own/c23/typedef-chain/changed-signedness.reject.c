// N3220 6.7.1p4. Signed and unsigned int are distinct types.
typedef signed int Index;
typedef Index Offset;
typedef unsigned int Offset; //! error
