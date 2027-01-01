// N3096 6.2.7, 6.5.1.1 and 6.9.2. F distinguishes int from E at each use.
enum E : int { e0 };
enum F : int { f0 };

extern enum E sample;
extern int count;
extern enum E *head;
extern int *tail;
int early_sample(void) { return _Generic(sample, enum F: 1, default: 0); }
int early_count(void) { return _Generic(count, enum F: 1, default: 0); }
int early_head(void) { return _Generic(head, enum F *: 1, default: 0); }
int early_tail(void) { return _Generic(tail, enum F *: 1, default: 0); }

int sample;
enum E count;
int *head;
enum E *tail;
int late_sample(void) { return _Generic(sample, enum F: 1, default: 0); }
int late_count(void) { return _Generic(count, enum F: 1, default: 0); }
int late_head(void) { return _Generic(head, enum F *: 1, default: 0); }
int late_tail(void) { return _Generic(tail, enum F *: 1, default: 0); }

int main(void)
{
    if (early_sample() != 0) return 1;
    if (early_count() != 1) return 1;
    if (early_head() != 0) return 1;
    if (early_tail() != 1) return 1;
    if (late_sample() != EXPECT_INT) return 1;
    if (late_count() != EXPECT_INT) return 1;
    if (late_head() != EXPECT_INT) return 1;
    return late_tail() != EXPECT_INT;
}
