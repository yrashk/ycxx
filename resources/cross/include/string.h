/* Clean-room ISO C23 <string.h> (#3680). */
#ifndef __YCXX_CROSS_STRING_H
#define __YCXX_CROSS_STRING_H

#include <stddef.h>
#include <ycxx_abi/target_abi.h>

__YCXX_EXTERN_C_BEGIN

void* memcpy(void*, const void*, size_t);
void* memmove(void*, const void*, size_t);
void* memset(void*, int, size_t);
int memcmp(const void*, const void*, size_t);
void* memchr(const void*, int, size_t);
void* memccpy(void*, const void*, int, size_t);

size_t strlen(const char*);
size_t strnlen(const char*, size_t);
char* strcpy(char*, const char*);
char* strncpy(char*, const char*, size_t);
char* strcat(char*, const char*);
char* strncat(char*, const char*, size_t);
int strcmp(const char*, const char*);
int strncmp(const char*, const char*, size_t);
int strcoll(const char*, const char*);
size_t strxfrm(char*, const char*, size_t);
char* strchr(const char*, int);
char* strrchr(const char*, int);
size_t strcspn(const char*, const char*);
size_t strspn(const char*, const char*);
char* strpbrk(const char*, const char*);
char* strstr(const char*, const char*);
char* strtok(char*, const char*);
char* strdup(const char*);
char* strndup(const char*, size_t);
char* strerror(int);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_STRING_H */
