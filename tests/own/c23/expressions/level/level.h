#ifdef __cplusplus
extern "C" {
#endif
#if defined(__cplusplus)
enum Level : short { Low = -7, Bottom = -32768, High = 13 };
typedef enum Level Reading;
#else
enum Level : short;
typedef enum Level Reading;
enum Level : short { Low = -7, Bottom = -32768, High = 13 };
#endif
extern Reading initial;
Reading echo_level(enum Level value);
enum Level echo_level(Reading value);
int widen_level(Reading value);
#ifdef __cplusplus
}
#endif
