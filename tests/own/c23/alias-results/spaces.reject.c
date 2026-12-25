// N3220 6.2.3p1 and 6.7.1p5. The ordinary name denotes a different structure.
struct Result;
typedef struct Reply Result;
struct Result *fetch(void);
Result *fetch(void); //! error:9
