// GCC's handlers for libycxx's exceptions. GCC's own <stdexcept> is libstdc++'s, so the classes
// are declared here as libycxx defines them (std::__y1, Itanium C++ ABI virtual tables), which is
// all a handler needs: their type_info objects and `what`.
namespace std {
inline namespace __y1 {
class exception {
 public:
  virtual ~exception() noexcept;
  virtual const char* what() const noexcept;
};
class runtime_error : public exception {
 public:
  ~runtime_error() noexcept override;
  const char* what() const noexcept override;
};
}  // namespace __y1
}  // namespace std

int std_thrower(int);

int peer_catch_std(int kind) {
  try {
    return std_thrower(kind);
  } catch (const std::runtime_error& e) {
    return e.what()[0] == 'r' ? 1 : 10;
  } catch (const std::exception& e) {
    return e.what()[0] == 'o' ? 2 : 20;
  }
}
