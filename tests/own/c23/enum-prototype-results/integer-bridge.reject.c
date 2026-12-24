// XFAIL: clang Clang accepts distinct nominal results separated by int (#3870).
typedef enum { probe_bad = -5, probe_ready = 3 } ProbeMode;
typedef enum { line_bad = -3, line_ready = 5 } LineMode;
extern ProbeMode read_channel(void);
extern int read_channel(void);
extern LineMode read_channel(void);  //! error:17
