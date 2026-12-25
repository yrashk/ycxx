// N3220 6.7.1p5 and 6.7.7.4p14. Parameter adjustment preserves pointee qualification.
typedef const struct Port *Input;
typedef struct Port *Output;
int inspect(Input);
int inspect(Output); //! error:5
