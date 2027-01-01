// N3096 6.8p4, 6.8.2p1–2, 6.8.3p2, 6.8.4.1p1–2 and 6.8.6.4p2.
// N3220 6.8.1, 6.8.3, 6.8.4, 6.8.5.2 and 6.8.7.5.
// PEER: observer.cpp
// EXIT: 0

typedef int (*Check)(int);
struct Service { int marker; const char *message; Check ready; };
typedef struct Service *Handle;

int process_message(Handle service, int code)
{
    if (service == nullptr) return -11;
    if (code == 17) return -13;
    service->message = 0;
    if (service->ready == (Check)0) return -23;
    if (code == 31) return -37;
    return code;
}
