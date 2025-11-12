#include <stdint.h>
#define MAX_STRING_SIZE 1024


 typedef struct {
    uint32_t length; 
    uint8_t data[MAX_STRING_SIZE];
} String;

 String make_string(const char *src);
 String make_string_des(int fd,const char *src);
 String make_string_path(const char *path);


void setlength(String s, uint32_t length);
uint32_t getlength(const String s);

void setdata(String s, const uint8_t data[]);
uint8_t* getdata(String s);



