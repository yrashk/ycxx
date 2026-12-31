// N3220 6.5.2.1, 6.5.5 and 6.7.3.3. The tested ABIs use unsigned int for Mode and int for Delta.
enum Mode { idle = 0, ready = 7 };
enum Phase { start = 0, stop = 7 };
enum Delta { below = -5, above = 6 };
static_assert(_Generic((enum Mode)0, unsigned int: 1, default: 0));
static_assert(_Generic((enum Delta)-5, int: 1, default: 0));
static_assert(_Generic((enum Mode)7, enum Phase: 0, enum Mode: 1, default: 0));
static_assert(_Generic((enum Phase)0, enum Mode: 0, default: 1));
static_assert((enum Mode)7 == ready);
static_assert((enum Delta)-5 == below);
