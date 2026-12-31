union Compact {
    unsigned int code : 6;
    signed int delta : 29;
};
union Large {
    unsigned long payload;
    signed int bias : 13;
    unsigned int count : 17;
};

unsigned long compact_size(void);
unsigned long compact_align(void);
unsigned long large_size(void);
unsigned long large_align(void);
int read_code(const union Compact *p);
int store_code(union Compact *p, int n);
int advance_code(union Compact *p);
int read_delta(const union Compact *p);
int read_bias(const union Large *p);
int adjust_bias(union Large *p, int n);
int advance_count(union Large *p);
