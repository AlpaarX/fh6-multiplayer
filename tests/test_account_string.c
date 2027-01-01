#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "accounts/account_string.h"
static unsigned destroyed;
static void dispose(AccountStringSource *s) { destroyed++;free(s); }
int main(void)
{
    _Static_assert(offsetof(AccountStringVTable,retain)==0x10,"retain ABI");
    _Static_assert(offsetof(AccountStringVTable,release)==0x18,"release ABI");
    _Static_assert(offsetof(AccountStringVTable,text)==0x38,"text ABI");
    AccountStringSource *s=malloc(sizeof(*s));assert(s);
    char input[]="Server Racer";account_string_init(s,input,dispose);
    /* Factory retains source, obtains bytes twice and holds the source until
     * its native proxy destructor. Producer drops its independent reference. */
    s->vtable->retain(s);const char *native_text=s->vtable->text(s);
    assert(strlen(s->vtable->text(s))==12);input[0]='x';
    s->vtable->release(s);assert(!destroyed && !strcmp(native_text,"Server Racer"));
    s->vtable->release(s);assert(destroyed==1);
    puts("account string: verified interface offsets and retained UTF-8 storage lifetime PASS");return 0;
}
