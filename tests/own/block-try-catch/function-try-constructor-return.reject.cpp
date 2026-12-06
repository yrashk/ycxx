// [except.handle]: a return in a constructor's function-try-block handler is ill-formed.
struct Record {
  Record() try {
  } catch (...) {
    try {
      return; //! error: cannot return from a constructor handler
    } catch (...) {
    }
  }
};
