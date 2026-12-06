// [dcl.inline]/1 permits inline on a non-defining friend declaration of a
// function template that was previously declared inline.
namespace read_api {
class Counter;
template<class T> inline int value(const Counter&, T);

class Counter {
    int value_ = 11;
    template<class T> friend inline int value(const Counter&, T);
};

template<class T> int value(const Counter& counter, T offset) {
    return counter.value_ + int(offset);
}
}

int main() {
    read_api::Counter counter;
    if (read_api::value(counter, 2) != 13) return 1;
    return read_api::value(counter, 4L) == 15 ? 0 : 2;
}
