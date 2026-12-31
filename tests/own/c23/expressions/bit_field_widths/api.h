enum { Base = 3, Gap = Base - 1 };
#define DOUBLE_WIDTH(n) ((n) * 2)

struct Reading {
    unsigned int channel : Base;
    unsigned int : Gap;
    signed int offset : sizeof(int) * 2;
    unsigned int : Base - 3;
    unsigned int scale : Base == 3 ? 9 : 4;
    unsigned int sample : DOUBLE_WIDTH(Base + 1);
    int end;
};

unsigned long reading_size(void);
int read_first(const struct Reading *p);
int read_second(const struct Reading *p);
