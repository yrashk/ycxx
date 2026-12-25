// N3220 6.7.3.4p9 and 6.7.7.4p14. Each untagged definition declares a distinct type.
typedef struct { int value; } First;
typedef struct { int value; } Second;
First measure(int);
Second measure(int); //! error:8
