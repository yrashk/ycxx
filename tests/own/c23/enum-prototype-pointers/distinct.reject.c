// N3220 6.7.3.4 and 6.7.7.2. Two anonymous enum definitions give distinct pointees.
typedef enum { low, high } Range;
typedef enum { off, on } Switch;
int apply(Range *);
int apply(Switch *); //! error:5
