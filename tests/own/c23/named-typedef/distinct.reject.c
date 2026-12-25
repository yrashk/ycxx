// N3096 6.7.2.3p9 and N3220 6.7.3.4p9. Distinct tags cannot redefine one typedef.
typedef struct Width { int value; } Size;
typedef struct Height { int value; } Size; //! error:38
