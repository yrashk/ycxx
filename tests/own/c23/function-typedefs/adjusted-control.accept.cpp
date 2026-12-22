// [dcl.link], [dcl.fct] and [dcl.typedef].
extern "C" {
typedef int Scan(const int data[4], int length);
typedef int Scan(const int *, int);
typedef void Fill(char buffer[]);
typedef void Fill(char *);
}
