// N3096 6.7.8p3. A typedef for an adjusted pointer supplies the same implicit conversion.
typedef struct { int sequence; } Preserved;
typedef const Preserved *ExistingPointer;

int absent(ExistingPointer const candidate)
{
    return candidate == nullptr;
}
