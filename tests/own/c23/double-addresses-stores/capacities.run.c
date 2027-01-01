// N3096 6.7.2.1p27. Form both addresses but access only the complete element.
// EXIT: 0
struct s { int n; double d[]; };
struct s *s1;
struct s *s2;
void *malloc(unsigned long);
void free(void *);

int main(void)
{
    s1 = malloc(sizeof(struct s) + 10);
    if (!s1) return 1;
    s2 = malloc(sizeof(struct s) + 6);
    if (!s2) {
        free(s1);
        return 2;
    }
    double *dp;
    dp = &(s1->d[0]);
    *dp = 42;
    dp = &(s2->d[0]);
    int failed = s1->d[0] != 42.;
    free(s2);
    free(s1);
    return failed;
}
