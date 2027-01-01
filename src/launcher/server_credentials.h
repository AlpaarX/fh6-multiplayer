#pragma once
/* Strict endpoint-bound private file codec; secrets never enter bookmarks. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define LAUNCHER_AUTH_FILE_LIMIT 512
#define LAUNCHER_AUTH_BASENAME L"server-auth.ini"
typedef struct { char identity[33],key[65]; } LauncherCredentials;
static void launcher_credentials_clear(void *value,size_t count)
{ volatile unsigned char *p=(volatile unsigned char *)value;while(count--)*p++=0; }
static int launcher_credential_hex(const char *value,size_t count)
{
    if(strlen(value)!=count)return 0;
    unsigned nonzero=0;
    for(size_t i=0;i<count;i++)if(!((value[i]>='0' && value[i]<='9') || (value[i]>='a' && value[i]<='f') || (value[i]>='A' && value[i]<='F')))return 0;
    for(size_t i=0;i<count;i++)nonzero|=(unsigned)(value[i]!='0');
    return nonzero!=0;
}
static int launcher_credentials_read(const void *bytes,size_t size,const char *address,unsigned port,LauncherCredentials *result)
{
    char copy[LAUNCHER_AUTH_FILE_LIMIT+1],server[64]={0};LauncherCredentials parsed={0};
    unsigned fields=0,number=0;int section=0,ok=0;
    if(!bytes || !result || !size || size>LAUNCHER_AUTH_FILE_LIMIT)return 0;
    memcpy(copy,bytes,size);copy[size]=0;
    for(size_t i=0;i<size;i++)if((unsigned char)copy[i]<32 && copy[i]!='\r' && copy[i]!='\n' && copy[i]!='\t')goto done;
    char *line=copy,*end=copy+size;
    while(line<end) {
        char *next=memchr(line,'\n',(size_t)(end-line));
        if(next)*next++=0;else next=end;
        char *tail=line+strlen(line);while(tail>line && (tail[-1]==' ' || tail[-1]=='\t' || tail[-1]=='\r'))*--tail=0;
        while(*line==' ' || *line=='\t')++line;
        if(!*line || *line==';' || *line=='#') { line=next;continue; }
        if(!strcmp(line,"[authentication]")) { if(section)goto done;section=1;line=next;continue; }
        if(!section)goto done;
        char *equal=strchr(line,'=');if(!equal)goto done;*equal++=0;
        tail=line+strlen(line);while(tail>line && (tail[-1]==' ' || tail[-1]=='\t'))*--tail=0;
        while(*equal==' ' || *equal=='\t')++equal;
        unsigned bit;
        if(!strcmp(line,"server")) { bit=1;if(!*equal || strlen(equal)>=sizeof(server))goto done;strcpy(server,equal); }
        else if(!strcmp(line,"port")) {
            bit=2;if(!*equal || strlen(equal)>5)goto done;number=0;
            for(char *p=equal;*p;p++) { if(*p<'0' || *p>'9')goto done;number=number*10+(unsigned)(*p-'0'); }
            if(!number || number>65535)goto done;
        } else if(!strcmp(line,"identity")) { bit=4;if(!launcher_credential_hex(equal,32))goto done;memcpy(parsed.identity,equal,33); }
        else if(!strcmp(line,"key")) { bit=8;if(!launcher_credential_hex(equal,64))goto done;memcpy(parsed.key,equal,65); }
        else goto done;
        if(fields&bit)goto done;fields|=bit;line=next;
    }
    if(fields!=15 || !address || strcmp(server,address) || number!=port)goto done;
    *result=parsed;ok=1;
done:
    launcher_credentials_clear(copy,sizeof(copy));launcher_credentials_clear(&parsed,sizeof(parsed));return ok;
}
