// N3096 6.2.7 and 6.7.2.3. Corresponding enumerators retain their values.
typedef enum Code : short { Stop = 0, Go = 2 } First;
typedef enum Code : signed short { Go = 2, Stop = 0 } Second;
typedef enum Code First;
typedef enum Code Second;
static_assert(sizeof(First) == sizeof(short));
static_assert(sizeof(Second) == sizeof(First));
static_assert(Stop == 0);
static_assert(Go == 2);
