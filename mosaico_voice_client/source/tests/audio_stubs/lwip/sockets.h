#pragma once
#define IPPROTO_TCP 6
#define TCP_NODELAY 1
int setsockopt(int,int,int,const void*,unsigned);
