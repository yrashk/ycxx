struct Boundary {
    char marker;
    unsigned : 0;
    char next;
};

struct Padding {
    char marker;
    signed int : 3;
    char next;
};

struct Divided {
    unsigned int left : 3;
    unsigned int : 0;
    unsigned int right : 5;
    char next;
};

int boundary_offset(void);
int padding_offset(void);
int divided_offset(void);
unsigned long boundary_size(void);
unsigned long padding_size(void);
unsigned long divided_size(void);
