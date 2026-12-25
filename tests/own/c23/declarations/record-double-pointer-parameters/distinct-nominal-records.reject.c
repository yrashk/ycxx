typedef struct { int value; } CopperSample;
typedef struct { int value; } ZincSample;

extern int set_sampler(CopperSample **slot);
extern int set_sampler(ZincSample **slot); //! error:12
