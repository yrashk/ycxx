// N3220 6.7.7.4p14. Ignore the outer qualifier and retain the pointee qualifier.
typedef unsigned char Byte;
typedef const Byte *const Source;
int inspect(Source data);
int inspect(const unsigned char *data);
