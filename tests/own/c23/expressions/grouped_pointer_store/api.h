struct Gauge {
    int label;
    int reading;
    int guard;
};
typedef struct Gauge Gauge;

Gauge *select_gauge(int);
Gauge *prepare(int);
void write_reading(Gauge *, int);
