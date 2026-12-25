// N3220 6.7.1p4. The existing typedef denotes an integer type.
typedef int Value;
typedef union Value { int code; } Value; //! error:35
