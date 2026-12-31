struct Token { int value; };
typedef struct Token Token;

void inspect(struct Token *);
void *relay(void *, int);
unsigned int read_back(int);
