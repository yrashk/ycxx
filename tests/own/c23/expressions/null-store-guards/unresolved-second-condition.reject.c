// N3096 6.5.1p2 and 6.8.4.1p1. The second condition uses an undeclared identifier.
typedef int (*Check)(int);
struct Service { int marker; const char *message; Check ready; };
typedef struct Service *Handle;

int process_message(Handle service, int code)
{
    if (service == nullptr) return -11;
    service->message = 0;
    if (service->ready == (Check)0) return -23;
    if (unavailable == 31) return -37;  //! error@+0:9
    return code;
}
