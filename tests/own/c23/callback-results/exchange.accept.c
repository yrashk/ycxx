// N3220 6.7.7.1, 6.7.7.2, 6.7.7.4 and 6.7.9. Grouping leaves the direct name unchanged.
typedef struct Session Session;
typedef int (*Handler)(Session *session);
typedef Handler Hook;
extern Handler (exchange)(Session *session, Handler replacement);
extern Hook exchange(struct Session *, Hook);
