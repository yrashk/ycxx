typedef enum { Failed = -13, Ready = 23 } Status;
typedef Status Result;
typedef enum { Empty = 0, Full = 61 } Level;

Status initial(void);
Result classify(int input);
int literal(void);
int compare(int input);
int shadow(int input);
