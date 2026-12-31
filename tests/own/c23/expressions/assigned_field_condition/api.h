struct Hidden;
struct Switch { int guard; int enabled; };
typedef struct Switch Control;
struct Device { int id; struct Hidden *state; };

void notify(int);
int poll_device(struct Device *);
