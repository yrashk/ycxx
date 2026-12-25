extern "C" {
extern bool enabled;
extern char plain;
extern signed char delta;
extern unsigned char byte;
extern short small;
extern unsigned short width;
extern int count;
extern unsigned index_value;
extern long offset;
extern unsigned long extent;
extern long long distance;
extern unsigned long long mask;

bool imported_flag = true;
char imported_letter = 'X';
unsigned long long imported_mask = 0x123456789abcdef0ULL;

int check_narrow(void);
int check_wide(void);
int check_imports(void);
}

int main() {
    if (enabled || plain || delta || byte || small || width)
        return 1;
    if (count || index_value || offset || extent || distance || mask)
        return 2;
    if (check_imports() != 0)
        return 3;
    enabled = true;
    plain = 'R';
    delta = -93;
    byte = 241;
    small = -25001;
    width = 61001;
    count = -31;
    index_value = 4000000001u;
    offset = -70001L;
    extent = 3000000001UL;
    distance = -9000000001LL;
    mask = 0x8000000000000001ULL;
    if (check_narrow() != 0 || check_wide() != 0)
        return 4;
    if (check_imports() != 0)
        return 5;
    imported_letter = 'Y';
    if (check_imports() != 1)
        return 6;
    if (plain != 'R')
        return 7;
    return 0;
}
