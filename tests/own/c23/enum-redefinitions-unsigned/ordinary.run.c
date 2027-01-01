// N3096 6.5.2.2 and 6.7.2.3. These targets choose unsigned int for this positive range.
// EXIT: 0
enum Level { Low = 3, High = 19 };
typedef enum Level Saved;
int read_level(Saved);
int early(void) { return read_level(Low); }
enum Level { High = 19, Low = 3 };
int read_level(enum Level value) { return value; }

int main(void)
{
    if (early() != 3) return 1;
    return read_level(High) != 19;
}
