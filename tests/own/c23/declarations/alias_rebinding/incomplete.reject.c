// N3096 6.7.2.1 and 6.7.2.3. Completing a same-spelled tag leaves the alias incomplete.
typedef struct Pending Job;
typedef Job Task;
struct Task { int cost; };
struct Queue {
    Task next;
};
struct Pending { int cost; };
//! error[ycxx]@6:5
//! error[gcc]@6:10
//! error[clang]@6:10
