typedef struct { int offset; unsigned int count; } DecayProfile;
typedef struct { int offset; unsigned int count; } RotorProfile;

int sample_level(const DecayProfile *input);
int sample_level(const RotorProfile *input);
//! error@5:5
