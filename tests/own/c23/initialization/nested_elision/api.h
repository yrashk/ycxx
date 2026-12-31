struct Pair { int left; int right; };
struct Frame { int lead; struct Pair pair; int tail; };

int check_local(struct Frame *);
int check_rows(struct Frame *, unsigned long);
int check_literals(struct Frame *, struct Frame *);
int local_frame(int n);
int frame_array(int n);
int frame_literals(int n);
