struct Sheet {
    int active;
    short rows[3][7];
    int tail;
};

void measure(void *, unsigned long);
int next_row(void);
void send_row(struct Sheet *);
void send_grouped(struct Sheet *);
