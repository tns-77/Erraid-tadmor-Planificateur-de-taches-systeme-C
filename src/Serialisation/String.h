#ifndef STRING_H
#define STRING_H

#include <stdint.h>
#include <stdlib.h>

 typedef struct {
    uint32_t length; 
    uint8_t *data;
} String;

String* make_string(const char *src);
void free_string(String *s);

int serialize_string(int fd, const String *s);
String* deserialize_string(int fd);
uint32_t getlength(String *s);

uint8_t* getdata(String s);

#endif

