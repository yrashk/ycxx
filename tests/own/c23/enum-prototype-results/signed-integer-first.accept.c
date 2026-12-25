typedef enum { status_premature = -7, status_complete = 4 } Completion;
typedef Completion Readback;
extern int read_completion(void);
extern Readback read_completion(void);
