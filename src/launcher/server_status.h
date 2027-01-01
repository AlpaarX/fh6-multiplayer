#pragma once
/* Bounded public discovery codec. This query is not admission or authentication. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define SERVER_STATUS_LIMIT 1024
#define SERVER_STATUS_NONCE 16
#define SERVER_STATUS_REQUEST_SIZE 24
#define SERVER_STATUS_FIELDS 127u
typedef struct {
    unsigned schema,protocol,players,capacity;
    char name[97],access[33],mode[33];
} ServerStatus;
typedef struct { const unsigned char *at,*end; } StatusJson;
static void status_json_space(StatusJson *j)
{ while(j->at<j->end && (*j->at==' ' || *j->at=='\n' || *j->at=='\r' || *j->at=='\t'))++j->at; }
static int status_json_hex(unsigned char ch)
{ return ch>='0' && ch<='9' ? ch-'0':ch>='a' && ch<='f' ? ch-'a'+10:ch>='A' && ch<='F' ? ch-'A'+10:-1; }
static int status_json_u16(StatusJson *j,unsigned *value)
{
    if((size_t)(j->end-j->at)<4)return 0;
    *value=0;
    for(unsigned i=0;i<4;i++) { int n=status_json_hex(*j->at++);if(n<0)return 0;*value=(*value<<4)|(unsigned)n; }
    return 1;
}
static int status_json_codepoint(char *out,size_t capacity,size_t *used,unsigned cp)
{
    unsigned char encoded[4];unsigned n;
    /* Public labels may not contain controls, bidi formatting or line separators. */
    if(cp<32 || (cp>=127 && cp<=159) || (cp>=0xd800 && cp<=0xdfff) || cp>0x10ffff ||
       cp==0x2028 || cp==0x2029 || (cp>=0x202a && cp<=0x202e) || (cp>=0x2066 && cp<=0x2069))return 0;
    if(cp<0x80) { encoded[0]=(unsigned char)cp;n=1; }
    else if(cp<0x800) { encoded[0]=0xc0|(cp>>6);encoded[1]=0x80|(cp&63);n=2; }
    else if(cp<0x10000) { encoded[0]=0xe0|(cp>>12);encoded[1]=0x80|((cp>>6)&63);encoded[2]=0x80|(cp&63);n=3; }
    else { encoded[0]=0xf0|(cp>>18);encoded[1]=0x80|((cp>>12)&63);encoded[2]=0x80|((cp>>6)&63);encoded[3]=0x80|(cp&63);n=4; }
    if(*used+n>=capacity)return 0;
    memcpy(out+*used,encoded,n);*used+=n;return 1;
}
static int status_json_string(StatusJson *j,char *out,size_t capacity)
{
    size_t used=0;status_json_space(j);
    if(j->at==j->end || *j->at++!='"')return 0;
    while(j->at<j->end) {
        unsigned cp=*j->at++;
        if(cp=='"') { out[used]=0;return 1; }
        if(cp=='\\') {
            if(j->at==j->end)return 0;
            cp=*j->at++;
            if(cp=='u') {
                if(!status_json_u16(j,&cp))return 0;
                if(cp>=0xd800 && cp<=0xdbff) {
                    unsigned low;
                    if((size_t)(j->end-j->at)<6 || j->at[0]!='\\' || j->at[1]!='u')return 0;
                    j->at+=2;if(!status_json_u16(j,&low) || low<0xdc00 || low>0xdfff)return 0;
                    cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
                }
            } else if(cp!='"' && cp!='\\' && cp!='/')return 0;
        } else if(cp>=0x80) {
            unsigned count,minimum;
            if(cp>=0xc2 && cp<=0xdf) { cp&=31;count=1;minimum=0x80; }
            else if(cp>=0xe0 && cp<=0xef) { cp&=15;count=2;minimum=0x800; }
            else if(cp>=0xf0 && cp<=0xf4) { cp&=7;count=3;minimum=0x10000; }
            else return 0;
            if((size_t)(j->end-j->at)<count)return 0;
            for(unsigned i=0;i<count;i++) {
                unsigned next=*j->at++;if((next&0xc0)!=0x80)return 0;cp=(cp<<6)|(next&63);
            }
            if(cp<minimum)return 0;
        }
        if(!status_json_codepoint(out,capacity,&used,cp))return 0;
    }
    return 0;
}
static int status_json_unsigned(StatusJson *j,unsigned *out)
{
    status_json_space(j);if(j->at==j->end || *j->at<'0' || *j->at>'9')return 0;
    unsigned value=0;int zero=*j->at=='0';unsigned digits=0;
    while(j->at<j->end && *j->at>='0' && *j->at<='9') {
        if(++digits>5)return 0;
        value=value*10+(*j->at++-'0');
    }
    if((zero && digits>1) || value>65535)return 0;*out=value;return 1;
}
static int server_status_read(const void *data,size_t size,const unsigned char nonce[16],ServerStatus *result)
{
    if(size<26 || size>SERVER_STATUS_LIMIT || memcmp(data,"FH6INFO1",8) || memcmp((const unsigned char *)data+8,nonce,16))return 0;
    ServerStatus parsed={0};unsigned fields=0;
    StatusJson j={(const unsigned char *)data+24,(const unsigned char *)data+size};
    status_json_space(&j);if(j.at==j.end || *j.at++!='{')return 0;
    for(unsigned field=0;field<7;field++) {
        char key[16];if(!status_json_string(&j,key,sizeof(key)))return 0;
        status_json_space(&j);if(j.at==j.end || *j.at++!=':')return 0;
        unsigned bit;
        if(!strcmp(key,"schema")) { bit=1;if(!status_json_unsigned(&j,&parsed.schema))return 0; }
        else if(!strcmp(key,"protocol")) { bit=2;if(!status_json_unsigned(&j,&parsed.protocol))return 0; }
        else if(!strcmp(key,"players")) { bit=4;if(!status_json_unsigned(&j,&parsed.players))return 0; }
        else if(!strcmp(key,"capacity")) { bit=8;if(!status_json_unsigned(&j,&parsed.capacity))return 0; }
        else if(!strcmp(key,"name")) { bit=16;if(!status_json_string(&j,parsed.name,sizeof(parsed.name)))return 0; }
        else if(!strcmp(key,"access")) { bit=32;if(!status_json_string(&j,parsed.access,sizeof(parsed.access)))return 0; }
        else if(!strcmp(key,"mode")) { bit=64;if(!status_json_string(&j,parsed.mode,sizeof(parsed.mode)))return 0; }
        else return 0;
        if(fields&bit)return 0;fields|=bit;
        status_json_space(&j);if(j.at==j.end)return 0;
        if(*j.at=='}') { ++j.at;break; }
        if(*j.at++!=',' || field==6)return 0;
    }
    status_json_space(&j);
    if(j.at!=j.end || fields!=SERVER_STATUS_FIELDS || parsed.schema!=1 || !parsed.protocol ||
       !parsed.capacity || parsed.players>parsed.capacity || !parsed.name[0] || !parsed.access[0] || !parsed.mode[0])return 0;
    for(const char *s=parsed.access;*s;s++)if((unsigned char)*s>=127)return 0;
    for(const char *s=parsed.mode;*s;s++)if((unsigned char)*s>=127)return 0;
    *result=parsed;return 1;
}
