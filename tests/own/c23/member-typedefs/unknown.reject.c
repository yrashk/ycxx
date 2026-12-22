// N3220 6.7.3.1p1-2 and 6.7.9p3. No typedef declares Missing.
typedef struct {
    Missing value; //! error:5
} Block;
