typedef enum { status_premature = -7, status_complete = 4 } Completion;
typedef Completion Readback;
extern Readback read_completion(void);
extern int read_completion(void);
