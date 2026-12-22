// [class.mem]. Both non-static data members have the same name.
typedef union {
    int value;
    double value; //! error:12
} Result;
