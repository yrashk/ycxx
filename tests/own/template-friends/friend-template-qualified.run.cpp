// [dcl.meaning.general]/2 names an existing namespace template. [temp.friend]/4
// gives its specializations access to the class's private members.
namespace read_api {
template<class T> int value(T);
namespace detail {
template<class T> int value(T);
}
}

namespace app {
class Counter {
    int value_ = 17;
    template<class T> friend int read_api::value(T);
    template<class T> friend int ::read_api::detail::value(T);
};
}

namespace read_api {
template<class T> int value(T offset) { return app::Counter{}.value_ + int(offset); }
namespace detail {
template<class T> int value(T offset) { return app::Counter{}.value_ - int(offset); }
}
}

int main() {
    if (read_api::value(3) != 20 || read_api::value(4L) != 21) return 1;
    if (read_api::detail::value(3) != 14 || read_api::detail::value(4L) != 13) return 2;
    return 0;
}
