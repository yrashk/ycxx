typedef enum { Error = -17, Success = 37 } Result;
typedef Result Status;
Result obtain(int);
Status obtain(int);

unsigned long size_result(int);
unsigned char small_result(int);
void *pointer_result(int, void *);
