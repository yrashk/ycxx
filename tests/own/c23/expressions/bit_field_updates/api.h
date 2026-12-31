struct Gauge {
    unsigned int lead : 3;
    unsigned int count : 10;
    signed int bias : 9;
    unsigned int tail : 6;
};

int add_count(struct Gauge *p, int n);
int divide_count(struct Gauge *p, int n);
void mix_count(struct Gauge *p);
int adjust_bias(struct Gauge *p, int n);
int pre_inc(struct Gauge *p);
int pre_dec(struct Gauge *p);
int post_inc(struct Gauge *p);
int post_dec(struct Gauge *p);
int old_bias(struct Gauge *p);
int new_bias(struct Gauge *p);
int compare_add(struct Gauge *p);
int compare_pre(struct Gauge *p);
