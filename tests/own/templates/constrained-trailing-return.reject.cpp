namespace constraints { template<class T> concept Result = __is_same(T, int); }

template<class T> constexpr auto value(T input) -> constraints::Result auto {  //! error[clang]
  return input;  //! error[gcc] //! error[ycxx]
}

template auto value<double>(double) -> constraints::Result auto;
