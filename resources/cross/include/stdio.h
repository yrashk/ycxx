/* Clean-room ISO C23 <stdio.h> (#3680). */
#ifndef __YCXX_CROSS_STDIO_H
#define __YCXX_CROSS_STDIO_H

#include <stdarg.h>
#include <stddef.h>
#include <ycxx_abi/target_abi.h>

#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
#define BUFSIZ 8192
#define FILENAME_MAX 4096
#define FOPEN_MAX 16
#define TMP_MAX 238328
#define L_tmpnam 20

__YCXX_EXTERN_C_BEGIN

typedef struct __ycxx_FILE FILE;
typedef struct {
  long long __pos;
} fpos_t;

#if defined(__APPLE__)
extern FILE* __stdinp;
extern FILE* __stdoutp;
extern FILE* __stderrp;
#  define stdin __stdinp
#  define stdout __stdoutp
#  define stderr __stderrp
#else
extern FILE* stdin;
extern FILE* stdout;
extern FILE* stderr;
#endif

int remove(const char*);
int rename(const char*, const char*);
FILE* tmpfile(void);
char* tmpnam(char*);
FILE* fopen(const char*, const char*);
FILE* freopen(const char*, const char*, FILE*);
FILE* fdopen(int, const char*);
int fclose(FILE*);
int fflush(FILE*);
void setbuf(FILE*, char*);
int setvbuf(FILE*, char*, int, size_t);
int fileno(FILE*);

int fprintf(FILE*, const char*, ...);
int printf(const char*, ...);
int sprintf(char*, const char*, ...);
int snprintf(char*, size_t, const char*, ...);
int vfprintf(FILE*, const char*, va_list);
int vprintf(const char*, va_list);
int vsprintf(char*, const char*, va_list);
int vsnprintf(char*, size_t, const char*, va_list);

int fscanf(FILE*, const char*, ...);
int scanf(const char*, ...);
int sscanf(const char*, const char*, ...);
int vfscanf(FILE*, const char*, va_list);
int vscanf(const char*, va_list);
int vsscanf(const char*, const char*, va_list);

int fgetc(FILE*);
int getc(FILE*);
int getchar(void);
int ungetc(int, FILE*);
char* fgets(char*, int, FILE*);
int fputc(int, FILE*);
int putc(int, FILE*);
int putchar(int);
int fputs(const char*, FILE*);
int puts(const char*);

size_t fread(void*, size_t, size_t, FILE*);
size_t fwrite(const void*, size_t, size_t, FILE*);

int fgetpos(FILE*, fpos_t*);
int fsetpos(FILE*, const fpos_t*);
int fseek(FILE*, long, int);
long ftell(FILE*);
int fseeko(FILE*, __ycxx_off_t, int);
__ycxx_off_t ftello(FILE*);
void rewind(FILE*);

void clearerr(FILE*);
int feof(FILE*);
int ferror(FILE*);
void perror(const char*);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_STDIO_H */
