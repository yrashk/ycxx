// N3220 6.7.3.4p9 and 6.7.1p4. Distinct unnamed structures cannot supply the same pointer type.
typedef struct { int length; } Width;
typedef struct { int length; } Height;
typedef Width *Measure;
typedef Height *Measure; //! error:17
