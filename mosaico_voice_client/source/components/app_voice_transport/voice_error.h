#pragma once
#include <stddef.h>
static inline const char *voice_server_error_code(const char *code)
{
 if(!code || !*code)return "SERVER";
 size_t n=0;for(;code[n] && n<64;n++)if(!((code[n]>='A' && code[n]<='Z') || (code[n]>='0' && code[n]<='9') || code[n]=='_'))return "SERVER";
 return n<64 ? code : "SERVER";
}
