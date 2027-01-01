#pragma once
/* The native immutable-string proxy retains slot +0x10 and releases +0x18;
 * +0x38 returns UTF-8 storage. Storage belongs to this source until final release.
 * The hosting DLL must remain resident while the native proxy can call it. */
#include <stdint.h>
#include <string.h>
typedef struct AccountStringSource AccountStringSource;
typedef struct {
    void *reserved0,*reserved8;
    uint32_t (*retain)(AccountStringSource *);
    uint32_t (*release)(AccountStringSource *);
    void *reserved20,*reserved28,*reserved30;
    const char *(*text)(AccountStringSource *);
} AccountStringVTable;
struct AccountStringSource {
    const AccountStringVTable *vtable;
    uint32_t references;
    void (*dispose)(AccountStringSource *);
    char bytes[193];
};
static uint32_t account_string_retain(AccountStringSource *s) { return ++s->references; }
static uint32_t account_string_release(AccountStringSource *s)
{
    uint32_t remaining=--s->references;
    if(!remaining)s->dispose(s);
    return remaining;
}
static const char *account_string_text(AccountStringSource *s) { return s->bytes; }
static const AccountStringVTable account_string_vtable={.retain=account_string_retain,
    .release=account_string_release,.text=account_string_text};
static int account_string_init(AccountStringSource *s,const char *text,void (*dispose)(AccountStringSource *))
{
    unsigned bytes=0;while(bytes<sizeof(s->bytes) && text[bytes])bytes++;
    if(bytes==sizeof(s->bytes) || !dispose)return 0;
    memset(s,0,sizeof(*s));s->vtable=&account_string_vtable;s->references=1;s->dispose=dispose;
    memcpy(s->bytes,text,bytes+1);return 1;
}
