// N3096 6.7.6.3. A comma needs another parameter or an ellipsis.
int (*first)(int), (*second)(int,);
//! error@2:34
