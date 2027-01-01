#pragma once
#include <stdio.h>
#include "accounts/account_view.h"
/* Level is already derived/validated by the server policy. Only values issued
 * by this adapter may bypass the game's different XP-to-level curve. Ordinary
 * players/boxes/converter targets continue through the original converter. */
static int account_level_text(const AccountView *view,int owned_box,int string_target,unsigned mode,uint64_t now,char text[16])
{
    if(!view->active || !owned_box || !string_target || mode>1)return 0;
    if(mode==1) { strcpy(text,"0");return 1; } /* This policy has no prestige resets. */
    AccountViewTicket ticket=account_view_ticket(view);
    if(!account_view_current(view,&ticket,now))strcpy(text,"--");
    else snprintf(text,16,"%u",view->snapshot.level);
    return 1;
}
