#pragma once
#include <stddef.h>
/* The staged executable accepts one explicit observation mode only. Check it
 * before the shared parser can handle stop/chat/window/network/trainer flags. */
static inline int skid_probe_observe_command(const wchar_t *command)
{
    if(!command || !*command || *command==L' ' || *command==L'\t')return 0;
    if(*command==L'"') {
        for(++command;*command && *command!=L'"';++command){}
        if(*command!=L'"')return 0;
        ++command;
        if(*command && *command!=L' ' && *command!=L'\t')return 0;
    } else {
        while(*command && *command!=L' ' && *command!=L'\t') {
            if(*command==L'"')return 0;
            ++command;
        }
    }
    while(*command==L' ' || *command==L'\t')++command;
    const wchar_t *expected=L"--module-observe";
    while(*expected && *command==*expected) { ++command;++expected; }
    if(*expected)return 0;
    while(*command==L' ' || *command==L'\t')++command;
    return !*command;
}
