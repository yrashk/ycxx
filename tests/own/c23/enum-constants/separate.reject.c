// N3220 6.7.1p4 and 6.7.3.4p9. Different tagless enumerations cannot share an enumerator name.
enum { Mode };
enum { Mode }; //! error:8
