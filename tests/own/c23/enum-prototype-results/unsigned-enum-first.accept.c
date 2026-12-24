typedef enum { status_pending = 6, status_complete = 11 } Completion;
typedef Completion Readback;
extern Readback read_completion(void);
extern unsigned int read_completion(void);
