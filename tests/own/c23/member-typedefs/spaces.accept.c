// N3220 6.2.3p1 and 6.7.9p3. The member name does not hide the ordinary typedef name.
typedef long Count;
typedef struct {
    Count Count;
    Count remaining;
} Progress;
