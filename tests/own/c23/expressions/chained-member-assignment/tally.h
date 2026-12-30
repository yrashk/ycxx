typedef struct Tally {
    unsigned long wide;
    unsigned int small;
    int untouched;
} Tally;

typedef Tally *TallyRef;

#ifdef __cplusplus
extern "C" {
#endif
int reset_tally(TallyRef);
#ifdef __cplusplus
}
#endif
