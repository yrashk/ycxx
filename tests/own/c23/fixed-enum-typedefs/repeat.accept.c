// N3096 6.7.2.2p6-7, 6.7.2.3 and 6.7.8.
typedef enum Code : short { Stop = 0, Go = 2 } First;
typedef enum Code : signed short { Go = 2, Stop = 0 } Second;
First echo(Second value);
Second echo(First value);
