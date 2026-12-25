// N3096 6.2.2p2, 6.3.2.1p2 and 6.9.2p2. The peer defines the three imported objects.
// PEER: consumer.cpp
bool enabled;
char plain;
signed char delta;
unsigned char byte;
short small;
unsigned short width;
int count;
unsigned index_value;
long offset;
unsigned long extent;
long long distance;
unsigned long long mask;

extern _Bool imported_flag;
extern char imported_letter;
extern unsigned long long imported_mask;

int check_narrow(void) {
    if (!enabled || plain != 'R')
        return 1;
    if (delta != -93 || byte != 241)
        return 2;
    if (small != -25001 || width != 61001)
        return 3;
    return 0;
}

int check_wide(void) {
    if (count != -31 || index_value != 4000000001u)
        return 1;
    if (offset != -70001L || extent != 3000000001UL)
        return 2;
    if (distance != -9000000001LL || mask != 0x8000000000000001ULL)
        return 3;
    return 0;
}

int check_imports(void) {
    if (!imported_flag || imported_letter != 'X')
        return 1;
    if (imported_mask != 0x123456789abcdef0ULL)
        return 2;
    return 0;
}
