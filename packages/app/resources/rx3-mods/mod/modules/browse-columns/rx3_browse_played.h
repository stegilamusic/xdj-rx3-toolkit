/* SPDX-License-Identifier: MPL-2.0 */
/* A track already played has a dark green in the lists, text and note, and the
 * blue of the selected row swallows it. It takes the green of a track on a deck;
 * the note, where that one has an arrow, still tells the two apart. */
#ifndef RX3_BROWSE_PLAYED_H
#define RX3_BROWSE_PLAYED_H
#include "../core/api/rx3_module_api.h"
/* The player's ink table: eight words a style, the first four the three shades
 * of the text and nothing under them. */
static const uint32_t *ink_table=(void *)0x00442ee8u;
#define PLAYED_INK 0x00298d32u
/* A played track in a row, then in the two kinds of selected row, each with the
 * style of a loaded one there. */
static const struct { uint8_t style; uint32_t loaded[4]; } played_rows[]={
    { 3,{0u,0x00104910u,0x0008ba08u,0x0000ff00u}},
    {25,{0u,0x0008ba08u,0x0008ba08u,0x0000ff00u}},
    {26,{0u,0x0008ba08u,0x0008ba08u,0x0000ff00u}}};
/* Its icons: the note and the tick, alone, with H, with C, with S, with two. One
 * for each of the five grounds of a row, and right after them the same ones in
 * the green of a loaded track. The tick with H and C has its first ground, the
 * blue of the selected row, fourth among the bright ones. */
static const struct { uint16_t first,from,count; } played_icons[]={
    {0x860u,0x865u,5u},{0x874u,0x879u,5u},{0x892u,0x897u,5u},{0x8a6u,0x8abu,5u},
    {0x8c4u,0x8c9u,5u},{0x995u,0x99au,5u},{0x9a3u,0x9a8u,5u},{0x9adu,0x9b2u,5u},
    {0x9bcu,0x9c1u,5u},{0x9cbu,0x9d0u,5u},{0x9dfu,0x9e4u,5u},
    {0x87eu,0x886u,1u},{0x87fu,0x883u,3u},{0x882u,0x887u,1u}};
static unsigned int played_rows_set;
static int played_row(unsigned int at,int loaded)
{
    static const uint32_t stock[4]={0u,PLAYED_INK,PLAYED_INK,PLAYED_INK};
    const uint32_t *row=ink_table+played_rows[at].style*8u,*wanted=loaded?played_rows[at].loaded:stock;
    const uint32_t *held=loaded?stock:played_rows[at].loaded;
    if(memcmp(row,held,16))return 0;
    if(!rx3_framework->write_guarded((unsigned long)row,held,wanted,8u))return 0;
    if(rx3_framework->write_guarded((unsigned long)(row+2),held+2,wanted+2,8u))return 1;
    (void)rx3_framework->write_guarded((unsigned long)row,wanted,held,8u);
    return 0;
}
/* Before the light theme starts: it makes its own copy of the table. */
static void played_look_install(void)
{
    unsigned int done=0;
    if(!rx3_framework->write_guarded)return;
    for(unsigned int i=0;i<sizeof(played_rows)/sizeof(*played_rows);i++)
        if(played_row(i,1))played_rows_set|=1u<<i;
    for(unsigned int i=0;i<sizeof(played_icons)/sizeof(*played_icons);i++)
        done+=rx3_alias_images(played_icons[i].first,played_icons[i].from,played_icons[i].count)!=0;
    if(played_rows_set!=7u || done!=sizeof(played_icons)/sizeof(*played_icons))
        rx3_framework->log_line("browse columns: a played track can keep its dark green");
}
static void played_look_remove(void)
{
    for(unsigned int i=0;i<sizeof(played_rows)/sizeof(*played_rows);i++)
        if(played_rows_set>>i&1u)(void)played_row(i,0);
    played_rows_set=0;
}
#endif
