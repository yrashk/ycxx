typedef enum { latch_lo = -5, latch_hi = 6 } Latch;
typedef Latch LatchView;
typedef enum { phase_dry = 2, phase_wet = 6 } Phase;

struct Housing {
    char flag;
    const volatile LatchView latch;
    Phase phase;
    char end;
};
struct Housing {
    char flag;
    volatile const Latch latch;
    Phase phase;
    char end;
};

typedef struct { char flag; Phase phase; char end; } PhaseBox;
