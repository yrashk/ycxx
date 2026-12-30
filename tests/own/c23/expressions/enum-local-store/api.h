typedef enum { BAD = -13, OK = 0, MORE = 19 } Result;
typedef Result Status;
typedef enum { Empty = 0, Full = 61 } Level;

Result transition(int flags);
int shadow(int input);
int replace(int input);
