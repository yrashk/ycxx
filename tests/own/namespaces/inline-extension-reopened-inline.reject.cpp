// [namespace.def.general]/4: a namespace extension cannot add inline.
namespace api {
inline namespace version { namespace detail {} }
inline namespace detail {} //! error
}
