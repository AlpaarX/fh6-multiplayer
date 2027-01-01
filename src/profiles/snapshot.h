#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define PROFILE_LIMIT (64u*1024u*1024u)
#define PROFILE_FILES 4096u
static unsigned profile_u16(const unsigned char *p) { return p[0]|((unsigned)p[1]<<8); }
static uint32_t profile_u32(const unsigned char *p) { return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static void profile_put32(unsigned char *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(v>>(i*8)); }
static char profile_lower(char c) { return c>='A' && c<='Z' ? c+32:c; }
static int profile_name(const char *p,size_t n)
{
    if(!n || n>=512)return 0;
    for(size_t i=0;i<n;) {
        size_t start=i;
        while(i<n && p[i]!='/') {
            char c=p[i++];
            if(!c || !((c>='a'&&c<='z') || (c>='A'&&c<='Z') || (c>='0'&&c<='9') || strchr("_ .{}()=-",c)))return 0;
        }
        size_t len=i-start;if(!len || p[i-1]==' ' || p[i-1]=='.')return 0;
        char base[5]={0};size_t b=0;while(b<len && p[start+b]!='.') { if(b<4)base[b]=profile_lower(p[start+b]);++b; }
        if((b==3 && (!memcmp(base,"con",3) || !memcmp(base,"prn",3) || !memcmp(base,"aux",3) || !memcmp(base,"nul",3))) ||
           (b==4 && (!memcmp(base,"com",3) || !memcmp(base,"lpt",3)) && base[3]>='1' && base[3]<='9'))return 0;
        if(i<n && ++i==n)return 0;
    }
    return 1;
}
static int profile_snapshot_valid(const unsigned char *p,size_t size)
{
    if(size<12 || size>PROFILE_LIMIT || memcmp(p,"FH6SAVE1",8))return 0;
    uint32_t count=profile_u32(p+8);if(count>PROFILE_FILES)return 0;
    size_t names[PROFILE_FILES],lengths[PROFILE_FILES],at=12;
    for(unsigned i=0;i<count;i++) {
        if(size-at<6)return 0;
        unsigned n=profile_u16(p+at);uint32_t bytes=profile_u32(p+at+2);at+=6;
        if(n>size-at || bytes>size-at-n || !profile_name((const char *)p+at,n))return 0;
        for(unsigned j=0;j<i;j++) {
            size_t common=n<lengths[j] ? n:lengths[j],k=0;
            for(;k<common && profile_lower(p[at+k])==profile_lower(p[names[j]+k]);k++);
            if(k==common && (n==lengths[j] || (n>common && p[at+common]=='/') ||
                (lengths[j]>common && p[names[j]+common]=='/')))return 0;
        }
        names[i]=at;lengths[i]=n;at+=n+bytes;
    }
    return at==size;
}
