// N3096 6.7 and 6.7.6.3. The inner bound remains part of the signature.
int read_cell(int a[][2]);
int read_cell(int a[][3]); //! error:5
