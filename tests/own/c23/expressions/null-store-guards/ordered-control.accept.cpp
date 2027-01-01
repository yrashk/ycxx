using Check = int (*)(int);
struct Service { int marker; const char *message; Check ready; };

int cpp_process_message(Service *service, int code)
{
    if (service == nullptr) return -11;
    if (code == 17) return -13;
    service->message = nullptr;
    if (service->ready == nullptr) return -23;
    if (code == 31) return -37;
    return code;
}
