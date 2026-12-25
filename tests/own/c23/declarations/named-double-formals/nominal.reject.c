// N3220 6.2.7 and 6.7.7.4. Different tags remain distinct even at equal pointer depth.
struct West;
typedef struct East Branch;
int route(struct West **link);
int route(Branch **link) //! error:5
{
    return 0;
}
