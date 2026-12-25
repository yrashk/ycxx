// [dcl.link]. Unlike the ordinary overload, these declarations name one C function.
typedef struct { int value; } CopperSample;
typedef struct { int value; } ZincSample;
extern "C" int set_sampler(CopperSample **slot);
extern "C" int set_sampler(ZincSample **slot); //! error:16
