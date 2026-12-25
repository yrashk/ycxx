struct LinkMotion;
typedef struct LinkMotion PendingMotion;
typedef const PendingMotion *MotionRef;

int evaluate_motion(MotionRef motion);
struct LinkMotion { int epoch; };

typedef struct LinkMotion LiveMotion;
typedef const LiveMotion *MotionRef;
int evaluate_motion(const struct LinkMotion *motion);
