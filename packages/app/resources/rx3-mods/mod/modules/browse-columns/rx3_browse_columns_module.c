/* SPDX-License-Identifier: MPL-2.0 */
#include "../core/api/rx3_module_api.h"
#include "rx3_browse_columns_feature.h"
#include "rx3_browse_played.h"
/* The column the DJ can pick, by the value the setting stores. The key always
 * has the last column, so picking it leaves its room to the second one. */
static const struct { char value[3]; uint8_t field; int16_t x; uint8_t right; } picks[]={
    {"13",13,1079,1},{"15",15,KEY_X,0},{"7",7,904,0},{"11",11,1079,1},{"10",10,1049,0}};
static int start(void)
{
    const char *s=rx3_framework->settings->value("browse-columns.column");
    unsigned pick=0;
    for(unsigned i=0;s && i<sizeof(picks)/sizeof(*picks);i++)
        if(s[0]==picks[i].value[0] && s[1]==picks[i].value[1] && (!s[1] || !s[2]))pick=i;
    choice.field=picks[pick].field;choice.x=picks[pick].x;choice.right=picks[pick].right;
    choice.caption=field_name(choice.field);
    if(!column_start())return 0;
    played_look_install();
    return 1;
}
static void stop(void)
{
    played_look_remove();
    column_stop();
}
RX3_MODULE(rx3_browse_columns_module, .name="browse-columns", .start=start, .stop=stop);
