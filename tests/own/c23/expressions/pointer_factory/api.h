struct Sample {
    int serial;
    int value;
};
typedef struct Sample Sample;

void *create(unsigned long);
Sample *lookup(int);
Sample *explicit_result(void);
Sample *implicit_result(void);
Sample *typed_result(int);
Sample *explicit_const_slot(void);
Sample *implicit_const_slot(void);
