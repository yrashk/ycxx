// N3220 6.7.1p5 and 6.7.7.4p14. The pointer alias still refers to a different tag.
struct Input;
struct Output;
typedef struct Input *Source;
Source stream(int);
struct Output *stream(int); //! error:16
