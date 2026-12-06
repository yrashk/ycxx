// [class.friend]/1 and [dcl.meaning.general]/2 grant access to the matching
// template, with the other overload and the other namespace tested separately.
namespace readers {
template<class T> int value(T);
template<class T> int value(T, int);
}
namespace other {
template<class T> int value(T);
}

class Counter {
    int value_ = 17;
    template<class T> friend int readers::value(T);
};

namespace readers {
template<class T> int value(T) { return Counter{}.value_; }
template<class T> int value(T, int) { return Counter{}.value_; } //! error
}
namespace other {
template<class T> int value(T) { return Counter{}.value_; } //! error
}

int main() { return readers::value(0) + readers::value(0, 1) + other::value(0); }

namespace Specifiers {
template<class T> constexpr int read(T);
template<class T> consteval int evaluate(T);
template<class T> int safe(T) noexcept;
template<class T> int safely(T) noexcept(true);
}
class Inconsistent {
  template<class T> friend int Specifiers::read(T); //! error
  template<class T> friend int Specifiers::evaluate(T); //! error
  template<class T> friend int Specifiers::safe(T); //! error
  template<class T> friend int Specifiers::safely(T) noexcept(false); //! error
};

namespace Original { template<class T> int read(T); }
namespace Imported { using Original::read; }
namespace Nominated { using namespace Original; }
class ImportedName {
  template<class T> friend int Imported::read(T); //! error
  template<class T> friend int Nominated::read(T); //! error
};
