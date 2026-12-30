/* SPDX-License-Identifier: MPL-2.0 */
/* The heading band of the track list, composed as pictures.
 *
 * Every column names its field in mixed case and carries a triangle: grey while
 * the list is not sorted by it, blue and turned to the direction once it is.
 * The number of tracks stands after Track. The look follows the browser of the
 * XDJ-AZ mods; the code is this project's own. Pure, with no player call, so a
 * test renders it on a computer. */
#ifndef RX3_BROWSE_HEADER_H
#define RX3_BROWSE_HEADER_H
#include "rx3_heading_font.h"
enum {
    HEADER_HEIGHT=50,
    /* Where the player's own rules and its left rail stand. */
    PREVIEW_X=108,LIST_X=326,TITLE_X=379,PLAYLIST_TITLE_X=434,
    /* The columns this module sets out, in the list's own pixels. */
    SECOND_X=734,KEY_X=1189,LIST_RIGHT=1280,
    COLUMN_INSET=11,
    PREVIEW_WIDTH=LIST_X-PREVIEW_X,HEADER_WIDTH=LIST_RIGHT-LIST_X
};
struct header_palette { uint32_t ground,rule,ink,active; };
static const struct header_palette header_palettes[2]={
    {0x3c3c3cu,0x000000u,0xc8c8c8u,0x0080e8u},
    {0xfdfdfdu,0xdcdcdcu,0x2f2f2fu,0x0080e8u}};
/* What the band shows. A sort is the native ID with bit 7 for descending; a
 * column whose own sort is SORT_NONE has no triangle. `counted` is the one the
 * number of tracks stands after. */
struct header_column { int x; unsigned int sort; const uint16_t *name; int counted; };
struct header_view {
    unsigned int sort,total;
    int light,count;
    struct header_column columns[5];
};
#define SORT_NONE 0xffu
static int header_text(const struct rx3_canvas *out,int x,const uint16_t *text,uint32_t colour)
{
    rx3_label_draw(out,&rx3_heading_face,text,(unsigned int)x*16u,18,0,colour);
    return x+(int)((rx3_label_width(&rx3_heading_face,text,0)+15u)>>4);
}
static void header_triangle(const struct rx3_canvas *out,int x,int down,uint32_t colour)
{
    /* Sixteen wide and thirteen high, on the capitals' own rows. */
    for(int line=0;line<13;line++) {
        int half=(line*8+12)/13;
        if(!half)half=1;
        rx3_canvas_fill(out,x+8-half,down?31-line:19+line,half*2,1,colour);
    }
}
static unsigned int header_count_text(unsigned int total,uint16_t out[8])
{
    unsigned int digits=4,n=0,scale=1000;
    if(total>9999u){digits=5;scale=10000;}
    out[n++]='[';
    for(unsigned int i=0;i<digits;i++,scale/=10u)out[n++]=(uint16_t)('0'+total/scale%10u);
    out[n++]=']';out[n]=0;return n;
}
/* The preview column's piece of the band, and the rest of it. */
static void header_preview_render(int light,uint16_t *pixels)
{
    static const uint16_t name[]={'P','r','e','v','i','e','w',0};
    const struct header_palette *palette=&header_palettes[light?1:0];
    const struct rx3_canvas out={pixels,PREVIEW_WIDTH,HEADER_HEIGHT};
    rx3_canvas_fill(&out,0,0,PREVIEW_WIDTH,HEADER_HEIGHT,palette->ground);
    header_text(&out,COLUMN_INSET,name,palette->ink);
}
static void header_render(const struct header_view *view,uint16_t *pixels)
{
    const struct header_palette *palette=&header_palettes[view->light?1:0];
    const struct rx3_canvas out={pixels,HEADER_WIDTH,HEADER_HEIGHT};
    rx3_canvas_fill(&out,0,0,HEADER_WIDTH,HEADER_HEIGHT,palette->ground);
    rx3_canvas_fill(&out,0,0,1,HEADER_HEIGHT,palette->rule);
    for(int i=0;i<view->count;i++) {
        const struct header_column *column=&view->columns[i];
        int lit=column->sort!=SORT_NONE && (view->sort&127u)==column->sort,x=column->x-LIST_X;
        uint32_t colour=lit?palette->active:palette->ink;
        rx3_canvas_fill(&out,x,0,1,HEADER_HEIGHT,palette->rule);
        x=header_text(&out,x+COLUMN_INSET,column->name,colour)+10;
        if(column->sort==SORT_NONE)continue;
        header_triangle(&out,x,lit && (view->sort&128u),colour);
        if(column->counted) {
            uint16_t count[8];header_count_text(view->total,count);
            header_text(&out,x+16+20,count,palette->ink);
        }
    }
}
#endif
