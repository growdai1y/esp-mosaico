#include <assert.h>
#include <string.h>
#include "voice_error.h"
int main(void){assert(!strcmp(voice_server_error_code("NO_SPEECH"),"NO_SPEECH"));assert(!strcmp(voice_server_error_code("PROVIDER_FAILED"),"PROVIDER_FAILED"));assert(!strcmp(voice_server_error_code("unsafe\nsecret"),"SERVER"));assert(!strcmp(voice_server_error_code(""),"SERVER"));assert(!strcmp(voice_server_error_code(NULL),"SERVER"));char long_code[65];memset(long_code,'A',64);long_code[64]=0;assert(!strcmp(voice_server_error_code(long_code),"SERVER"));long_code[63]=0;assert(voice_server_error_code(long_code)==long_code);return 0;}
