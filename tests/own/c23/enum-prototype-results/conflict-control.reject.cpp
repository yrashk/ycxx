// [dcl.link] and [over.load]. A different result type cannot overload this C name.
typedef enum { below = -2, above = 1 } Reading;
extern "C" int read_level(void);
extern "C" Reading read_level(void); //! error
