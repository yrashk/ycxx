// N3220 6.6p8 and 6.7.7.3. Each extent is a separate integer constant expression.
enum { Groups = 2, Columns = 256 };
typedef unsigned short Count;
typedef struct {
    unsigned char code;
    Count table[Groups + 1][Columns + 32];
    unsigned int length;
} Directory;
