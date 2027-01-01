// N3096 6.7.2.1p26 and 6.5.9. Use the last complete element in each successful allocation.
// EXIT: 0
struct s { int n; double d[]; };
struct s *s1;
struct s *s2;
void *malloc(unsigned long);
void free(void *);

int main(void)
{
    s1 = malloc(sizeof(struct s) + 64);
    if (!s1) return 1;
    s2 = malloc(sizeof(struct s) + 46);
    if (!s2) {
        free(s1);
        return 2;
    }
    s1->d[7] = 8.;
    s2->d[4] = 5.;
    int failed = s1->d[7] != 8. || s2->d[4] != 5.;
    free(s2);
    free(s1);
    return failed;
}
