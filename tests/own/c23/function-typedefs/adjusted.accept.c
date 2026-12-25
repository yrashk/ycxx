// N3220 6.7.1p4 and 6.7.7.4. Array parameters adjust before comparing types.
typedef int Scan(const int data[4], int length);
typedef int Scan(const int *, int);
typedef void Fill(char buffer[]);
typedef void Fill(char *);
