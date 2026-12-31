struct Table {
    int before;
    unsigned int lane[5];
    unsigned char grid[2][5];
    int after;
};

void arithmetic(struct Table *);
void bits(struct Table *, unsigned long);
int adjust(struct Table *, int, int, int);
