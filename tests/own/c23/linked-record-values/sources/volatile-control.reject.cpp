// [class.copy.ctor]. A volatile source cannot bind to the implicit copy constructor.
struct Status { int n; };
extern volatile struct Status live;
int sample()
{
    Status local = live; //! error
    return local.n;
}
