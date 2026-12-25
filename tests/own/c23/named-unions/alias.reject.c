// N3220 6.7.1p4 and 6.7.3.4p9. Distinct tags cannot redefine one typedef.
typedef union First Handle;
typedef union Second { int id; } Handle; //! error:34
