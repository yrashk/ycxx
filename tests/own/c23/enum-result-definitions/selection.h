// N3096 6.2.7, 6.5.1.1 and 6.5.3.3. Witness is compatible with int but distinct from Reading.
enum Reading { Below = -8, Above = 2 };
enum Witness { Missing = -1, Present = 1 };

enum Reading sample(void) { return Below; }
int before(void) { return _Generic(sample(), enum Witness: 1, default: 0); }
int promoted(void) { return _Generic(+sample(), enum Witness: 1, default: 0); }

int sample(void);
int after(void) { return _Generic(sample(), enum Witness: 1, default: 0); }

int main(void)
{
    if (before() != 0) return 2;
    if (promoted() != 1) return 3;
    return after() != EXPECT_INT;
}
