/* SPDX-License-Identifier: MPL-2.0 */
/* The track list set out in columns: Track, the player's own second field, one
 * the DJ picks and the key. The core keeps the row hook and its metadata; this
 * file rewrites the rows it is handed, sets out the native list's columns, sorts
 * by a touched heading, scrolls the selected row and draws the added fields. */
#include "../core/api/rx3_harmony.h"
#include "rx3_browse_header.h"
/* What an added row carries after its native text: SEP value KEY key END SEP,
 * with MARK before END on a marked track. */
#define SEP 0xfdd0u
#define END 0xfdd1u
#define KEY 0xfdd2u
#define MARK 0xfdd3u
/* `x` is where the picked column starts, KEY_X when the pick is the key itself;
 * numbers stand against the column's right edge. */
struct column_choice { unsigned int field; const uint16_t *caption; int x,right; };
/* The field the DJ picked, and the same choice while the column is registered. */
static struct column_choice choice;
static const struct column_choice *shown;
static struct rx3_browse_view list_view(void){return rx3_framework->browse->view();}
static int (*native_sort_request)(void *,unsigned,unsigned)=(void *)0x110c50u;
/* What the player calls behind its own requests for another list. */
static void (*forget_artworks)(void)=(void *)0x109a6cu;
static void (*forget_previews)(void)=(void *)0x109fbcu;
static int (*original_sort_validate)(void *,void *);
static int (*original_sort_select)(void *,void *,void *);
static unsigned task_sort[49];
static unsigned (*native_task)(void)=(void *)0x18a904u;
static int (*original_sort_dispatch)(void *,void *);
static void (*original_sort_keys)(unsigned,unsigned,int);
static int (*set_sort_type)(void *,unsigned,unsigned,unsigned,unsigned)=(void *)0x17bd28u;
static unsigned sort_pending,sort_capture,sort_cancelled;
static unsigned preserve_field;
static unsigned preserve_db,preserve_depth;
static int native_browse_visible(void);
static int (*browse_visible)(void)=native_browse_visible;
static int (*menu_visible)(void)=(void *)0x112e10u;
static int enqueue_sort(void);
static int (*post_sort)(void)=enqueue_sort;
static int (*get_message)(unsigned,void **,unsigned)=(void *)0x186fc4u;
static int (*free_message)(unsigned,void *)=(void *)0x187068u;
static int (*send_message)(unsigned,void *)=(void *)0x186e18u;
static unsigned (*native_time)(void)=(void *)0x187290u;
static unsigned (*active_deck)(void)=(void *)0x1341d8u;
static int (*send_sorted)(void *,void *,void *,int,const uint16_t *)=(void *)0x256030u;
static int (*original_load[2])(unsigned);
static unsigned int column_callbacks;
static const void *root_pointer=(void *)0x02684700u;
static void *(*object_by_id)(void *,int)=(void *)0x0018dae8u;
static void (*refresh_object)(void *,int)=(void *)0x0018e1a0u;
static unsigned w32(const void *p){unsigned v;memcpy(&v,p,4);return v;}
/* BrowseUiIf::GetDisplayState uses primary 3 for the browser. The similarly
 * named CmnInfo BrowseWindow flag is zero in the full-screen USB browser. */
static int native_browse_visible(void)
{
    void *view=(void *)(unsigned long)w32((void *)0x0114c2d0u);
    return view && w32((uint8_t *)view+4)==3;
}
/* Native categories that name a track field, as the core's row pass reads them. */
static int track_field(unsigned k)
{
    switch(k&255u) {
    case 4:case 0x5a:case 0x5d:case 0x5b:case 0x5c:case 0xc:case 0x2f:
    case 0x60:case 0x31:case 0x61:case 0x65:case 0x66:case 0x68:case 0x69:
    case 0x6b:case 0x6c:case 0x6e:case 0x6f:case 0x47:case 0x48:case 0x49:
    case 0x74:case 0x76:return 1;
    default:return 0;
    }
}
static unsigned h16(const void *p){uint16_t v;memcpy(&v,p,2);return v;}
static void put16(void *p,unsigned v){uint16_t h=(uint16_t)v;memcpy(p,&h,2);}
static unsigned column_copy(uint16_t *out,const uint16_t *in,unsigned max)
{
    unsigned n=0;if(in)while(n<max && in[n]){out[n]=in[n];n++;}
    if(n && out[n-1]>=0xd800 && out[n-1]<=0xdbff)n--;
    out[n]=0;return n;
}
/* Extension travels inside each native row, so queued updates, scrolling and
 * duplicate artist names cannot associate a value with the wrong track.
 * Only this renderer interprets the noncharacter-delimited suffix. */
static unsigned append(uint8_t *dest,const uint8_t *entry,const uint16_t *value,
                       const uint16_t *key,int marked)
{
    unsigned len=h16(entry+20),extra=0,keys=0;
    while(extra<120 && value[extra])extra++;
    while(keys<4 && key[keys])keys++;
    unsigned prefix=len,room=255u-extra-keys-4u-(marked?1u:0u);
    if(prefix>room)prefix=room;
    const uint16_t *text=(const void *)(entry+22);
    if(prefix && text[prefix-1]>=0xd800 && text[prefix-1]<=0xdbff)prefix--;
    memcpy(dest,entry,22+prefix*2);
    if(prefix<len && prefix)put16(dest+22+(prefix-1)*2,0x2026);
    unsigned n=prefix;
    put16(dest+22+n++*2,SEP);
    memcpy(dest+22+n*2,value,extra*2);n+=extra;
    put16(dest+22+n++*2,KEY);
    memcpy(dest+22+n*2,key,keys*2);n+=keys;
    if(marked)put16(dest+22+n++*2,MARK);
    put16(dest+22+n++*2,END);put16(dest+22+n++*2,SEP);
    put16(dest+20,n);return 22+n*2;
}
static uint8_t *replace_row_field(uint8_t *entry,uint8_t replacement[532],
                                 const uint16_t *value,unsigned field,unsigned row,
                                 unsigned *category)
{
    /* Header kind 98 is also the native filter-applied state. */
    if(!row)return entry;
    unsigned length=0;while(length<127 && value[length])length++;
    memcpy(replacement,entry,22);put16(replacement+20,length);
    memcpy(replacement+22,value,length*2);
    if(*category!=52)*category=field;
    return replacement;
}
/* A Rating column already shows the stars the native column switches to when the
 * list is sorted by rating: the native column shows the BPM instead. */
static int native_bpm(const struct column_choice *shown,unsigned second)
{
    return shown && shown->field==10 && second==10;
}
/* Only the on-screen list actions are intercepted; physical LOAD keys call
 * UiKey_Load1/2 directly. Never leave an invisible load action under metadata. */
static int list_load(unsigned deck,unsigned event)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    int result=__atomic_load_n(&shown,__ATOMIC_SEQ_CST)?0:original_load[deck](event);
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    return result;
}
static int list_load1(unsigned event){return list_load(0,event);}
static int list_load2(unsigned event){return list_load(1,event);}
static int install_load_hooks(void)
{
    static const uint8_t guard[8]={0x10,0x40,0x2d,0xe9,0x00,0x40,0xa0,0xe1};
    original_load[0]=(void *)rx3_hook(0x11d9b0u,guard,(void *)list_load1, (void **)&original_load[0]);
    if(original_load[0])original_load[1]=(void *)rx3_hook(0x11d83cu,guard,(void *)list_load2, (void **)&original_load[1]);
    return original_load[0] && original_load[1];
}
/* Which field rekordbox shows beside the title of the tracks on a drive: its own
 * number, or zero for an export that names none. The player then lays the list
 * out with titles alone and no column has a place, so ask for the artist. */
static unsigned (*original_beside_title)(unsigned);
static unsigned beside_title(unsigned drive)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    unsigned field=original_beside_title(drive);
    if(!field && drive>1 && drive<4 && __atomic_load_n(&shown,__ATOMIC_SEQ_CST))field=2;
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    return field;
}
static int install_beside_title(void)
{
    static const uint8_t guard[8]={0x10,0x40,0x2d,0xe9,0x00,0x40,0xa0,0xe1};
    original_beside_title=(void *)rx3_hook(0x169b30u,guard,(void *)beside_title, (void **)&original_beside_title);
    return original_beside_title!=0;
}
/* The player asks for a preview in the waveform colour of the moment, and gets
 * the pictures of that colour alone. When the drive's own setting comes into
 * force after that, it cancels the request and asks again. A reply already on
 * its way still comes, and the player took it, comparing the track and not the
 * number of the request: in 3Band that line kept the RGB picture, and from there
 * on every line was asked for twice. A reply nobody waits for is cancelled here
 * as the player cancels one, before it reads it. */
enum { PREVIEW_REPLY=0x13d4, PREVIEW_REQUEST=0x70c };
static const void *preview_awaited=(void *)0x032b341cu;
static int (*cancel_request)(unsigned,unsigned)=(void *)0x1347a0u;
static int (*original_preview_reply)(const uint32_t *);
static int preview_reply(const uint32_t *message)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    if(message[2]==PREVIEW_REPLY && message[3]!=w32(preview_awaited))cancel_request(message[3],PREVIEW_REQUEST);
    int result=original_preview_reply(message);
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);return result;
}
/* The read that follows a cancelled one can fail. The player then falls back on
 * the RGB picture, or on none, and keeps it. A preview without the picture of the
 * colour in force is not taken: its line stays wanted and is asked for again,
 * twice at most, since an old analysis has no 3Band to give. */
enum { PREVIEW_RETRIES=2 };
static const uint32_t *(*browse_media)(unsigned)=(void *)0x1126b4u;
static unsigned (*waveform_colour)(uint32_t,uint32_t)=(void *)0x185b14u;
static void (*original_preview_register)(const uint32_t *);
static uint32_t preview_again[2];
static unsigned preview_retries;
static int preview_lacks_colour(const uint32_t *preview)
{
    const uint32_t *media=browse_media(3);unsigned colour=media?waveform_colour(media[1],media[2]):0;
    return (colour==4&&!preview[6])||(colour==3&&!preview[5]);
}
static void preview_register(const uint32_t *preview)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    if(preview[1]!=preview_again[0]||preview[2]!=preview_again[1])preview_retries=0;
    preview_again[0]=preview[1];preview_again[1]=preview[2];
    if(preview_lacks_colour(preview)&&preview_retries<PREVIEW_RETRIES)preview_retries++;
    else {preview_retries=0;original_preview_register(preview);}
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
}
/* Without them the previews are the player's: no reason to refuse the columns. */
static void install_preview_hooks(void)
{
    static const uint8_t cancel[8]={0xf0,0x41,0x2d,0xe9,0x00,0x70,0x51,0xe2};
    static const uint8_t reply[8]={0x08,0x20,0x90,0xe5,0xd4,0x33,0x01,0xe3};
    static const uint8_t media[8]={0x03,0x00,0x40,0xe2,0x0b,0x00,0x50,0xe3};
    static const uint8_t colour[8]={0x2c,0x00,0x50,0xe3,0x01,0x00,0xa0,0x83};
    static const uint8_t take[8]={0xf0,0x41,0x2d,0xe9,0x00,0x50,0xa0,0xe1};
    if(memcmp(rx3_framework->stock_code(0x1347a0u),cancel,8) ||
       memcmp(rx3_framework->stock_code(0x1126b4u),media,8) ||
       memcmp(rx3_framework->stock_code(0x185b14u),colour,8) ||
       !rx3_hook(0x134e74u,reply,(void *)preview_reply,(void **)&original_preview_reply) ||
       !rx3_hook(0x10af78u,take,(void *)preview_register,(void **)&original_preview_register))
        rx3_framework->log_line("browse columns: a preview can keep an old colour");
}
/* Native sort IDs differ from metadata categories. Default/title sorts use
 * 1, artist 2, BPM 4, duration 8 and key 12. Direction is supplied separately to the native comparator. */
static unsigned sort_for_field(unsigned field)
{
    if(track_field(field))return 1;
    switch(field&255u) {
    case 7:return 2;case 2:return 3;case 13:return 4;case 10:return 5;
    case 6:return 6;case 35:return 7;case 11:return 8;case 41:return 9;
    case 14:return 10;case 40:return 11;case 15:return 12;case 16:return 13;
    default:return 0;
    }
}
/* Touch posts a private command; the native worker owns sequence numbers and
 * wait state. Only our pending request gets a reserved selector. Database work
 * stays on the database task, through its normal request/response transport. */
/* Native Ui_Event -> BrowseComm envelope. The renderer's touch callback is
 * not BrowseKeyProcessing: MenuEnter() only stages a command for that caller.
 * Allocate from the native pool and transfer ownership to the native mailbox,
 * identifying this input as a UI event just like SendMessage_ToBrowseComm. */
static int enqueue_sort(void)
{
    unsigned pool=w32((void *)0x03268be0u);uint32_t *msg=0;
    if(get_message(pool,(void **)&msg,0x1808u) || !msg)return 0;
    memset(msg,0,0x70);
    msg[1]=w32((void *)0x0042dcb8u);msg[2]=0x32c9;
    msg[4]=w32((void *)0x03268b20u);msg[6]=pool;msg[8]=0x70;
    msg[9]=0x10fe;msg[10]=0x52583353u;
    msg[0x1a]=active_deck()==2;msg[0x1b]=native_time();
    if(send_message(w32((void *)0x03267230u),msg)) {free_message(pool,msg);return 0;}
    return 1;
}
static int sort_validate(void *context,void *message)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    unsigned pending=__atomic_load_n(&sort_pending,__ATOMIC_SEQ_CST);
    int result=original_sort_validate(context,message);
    if(pending && w32((uint8_t *)message+0x24)==0x10feu &&
       w32((uint8_t *)message+0x28)==0x52583353u) {
        if(!result || !shown || !list_view().track_list || !list_view().track_layout || !browse_visible() || menu_visible() ||
           native_sort_request(context,0x7e00u|pending,w32((uint8_t *)message+0x68)))
            __atomic_store_n(&sort_pending,0u,__ATOMIC_SEQ_CST);
        /* The sorted list is the same list to the player, so each line would
         * keep the cover and the preview of the track it showed before. */
        else {forget_artworks();forget_previews();}
        /* Consume this command before native MENU_ENTER checks its menu-only
         * cursor. Its normal DB response will update the browser. */
        result=0;
    }
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);return result;
}
static int sort_select(void *context,void *response,void *request)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    unsigned item=h16((uint8_t *)request+0x78);int result;
    if((item&0xff00u)!=0x7e00u){preserve_field=0;rx3_framework->browse->resorted();result=original_sort_select(context,response,request);}
    else {
        unsigned code=item&255u;
        uint8_t *ctx=context;unsigned index=w32(ctx+4);
        if(shown && list_view().track_list && index<=4 && code==sort_pending) {
            static const uint16_t empty[]={0};
            preserve_field=list_view().second;
            preserve_db=w32(ctx+(index+0x1bceu)*4u+4u);
            preserve_depth=preserve_db?w32((uint8_t *)(unsigned long)preserve_db+4):0;
            ctx[0x15]=1;
            unsigned native_code=code&127u?0x4000u|(code&127u)|((code&128u)?0x8000u:0u):0u;
            result=send_sorted(context,response,request,(int)native_code,empty);
        } else result=0;
        __atomic_store_n(&sort_pending,0u,__ATOMIC_SEQ_CST);
    }
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);return result;
}
/* The native dispatcher narrows the sort to a signed byte. Retain our full
 * request only for the synchronous call on its native task (IDs 1..48). The
 * native cache still compares the complete request, including direction. */
static int sort_dispatch(void *context,void *message)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    unsigned task=native_task(),saved=0;
    if(task && task<49) {
        void *request=(void *)(unsigned long)w32((uint8_t *)message+0x1c);
        saved=task_sort[task];task_sort[task]=request?w32((uint8_t *)request+0x18):0;
    }
    int result=original_sort_dispatch(context,message);
    if(task && task<49)task_sort[task]=saved;
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);return result;
}
/* Reserved bits belong only to requests from this service. Native record
 * extraction masks them; the comparator explicitly receives direction bit 7. */
static void sort_keys(unsigned node,unsigned code,int grouped)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    unsigned task=native_task();
    if(task && task<49 && (task_sort[task]&0x4000u) && (task_sort[task]&127u)==code)code=task_sort[task];
    if(!(code&0x4000u))original_sort_keys(node,code,grouped);
    else {
        unsigned base=code&127u,kind;
        switch(base) {
        case 2:case 3:case 6:case 7:case 9:case 10:case 11:case 12:kind=2;break;
        case 4:case 5:case 8:case 13:case 15:case 16:case 17:kind=4;break;
        default:kind=1;break;
        }
        unsigned flags=kind|((code&0x8000u)?0x80u:0u)|(grouped==1?0x40u:0u);
        set_sort_type((void *)0x032c682cu,node,flags,kind==1?3u:1u,kind==1?0u:3u);
    }
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
}
static int install_sort_hooks(void)
{
    static const struct {unsigned address,a,b;} guards[]={
        {0x18a904,0xe92d4008,0xebfa1021},{0x17bd28,0xe92d41f0,0xe302596c},{0x186fc4,0xe92d40f0,0xe24dd00c},
        {0x187068,0xe3500000,0x012fff1e},{0x186e18,0xeaffde69,0xeaffded6},
        {0x187290,0xe52de004,0xe24dd00c},{0x1341d8,0xe30c3a08,0xe3403114},{0xd07d8,0xe2800004,0xe12fff1e},
        {0x112e10,0xe30f38b8,0xe3403326},{0x256030,0xe92d4ff0,0xe1a09002},
        {0x110c50,0xe92d4070,0xe24dd010},{0x109a6c,0xe92d4010,0xe3a00000},{0x109fbc,0xe92d4070,0xe3a00000}};
    for(unsigned i=0;i<sizeof(guards)/sizeof(*guards);i++)
        if(memcmp(rx3_framework->stock_code(guards[i].address),&guards[i].a,8))return 0;
    static const uint8_t req_guard[]={0x38,0x40,0x2d,0xe9,0x01,0x50,0xa0,0xe1};
    static const uint8_t sel_guard[]={0xf0,0x4f,0x2d,0xe9,0xc8,0x8f,0x06,0xe3};
    original_sort_select=(void *)rx3_hook(0x2596ccu,sel_guard,(void *)sort_select, (void **)&original_sort_select);
    if(original_sort_select)original_sort_validate=(void *)rx3_hook(0x104edcu,req_guard,(void *)sort_validate, (void **)&original_sort_validate);
    static const uint8_t key_guard[]={0x01,0x10,0x41,0xe2,0x30,0x40,0x2d,0xe9};
    if(original_sort_validate)original_sort_keys=(void *)rx3_hook(0x171780u,key_guard,(void *)sort_keys, (void **)&original_sort_keys);
    static const uint8_t dispatch_guard[]={0xf0,0x40,0x2d,0xe9,0x01,0x50,0xa0,0xe1};
    if(original_sort_keys)original_sort_dispatch=(void *)rx3_hook(0x153530u,dispatch_guard,(void *)sort_dispatch, (void **)&original_sort_dispatch);
    return original_sort_validate && original_sort_select && original_sort_keys && original_sort_dispatch;
}
/* The columns a touch can sort by. POSITION is the playlist's own order, there
 * only while the player shows its number column. */
enum { CELL_TRACK=1, CELL_SECOND, CELL_PICKED, CELL_KEY, CELL_POSITION };
static int list_numbered(void);
static unsigned header_at(int x,int y)
{
    if(y<50 || y>=100 || x<TITLE_X || x>=LIST_RIGHT || !shown)return 0;
    if(x<PLAYLIST_TITLE_X && list_numbered())return CELL_POSITION;
    return x<SECOND_X?CELL_TRACK:x<shown->x?CELL_SECOND:x<KEY_X?CELL_PICKED:CELL_KEY;
}
/* The screen asks only on a gesture's first press, then for every event of a
 * gesture this captured. */
static int column_touch(int x,int y,int pressed)
{
    unsigned cell=header_at(x,y);
    int began=pressed;
    int active=shown && list_view().track_list && list_view().track_layout && browse_visible() && !menu_visible();
    if(sort_capture) {
        if(!active || cell!=sort_capture)sort_cancelled=1;
        if(!pressed) {
            unsigned target=sort_capture;sort_capture=0;
            if(!sort_cancelled && !sort_pending) {
                struct rx3_browse_view view=list_view();
                unsigned field=target==CELL_PICKED?shown->field:target==CELL_KEY?15u:
                    target==CELL_TRACK?view.primary:view.second;
                /* Bit 7 alone asks for the list's own order. */
                unsigned code=target==CELL_POSITION?128u:sort_for_field(field);
                if(code) {
                    if((view.sort&127u)==code)code=view.sort^128u;
                    if(code==(view.sort|128u) && !(view.sort&127u))return 1;
                    __atomic_store_n(&sort_pending,code,__ATOMIC_SEQ_CST);if(!post_sort())sort_pending=0;
                }
            }
        }
        return 1;
    }
    if(active && cell && began) {sort_capture=cell;sort_cancelled=0;return 1;}
    return 0;
}
/* Use the two native Browse scrolling surfaces and their UI timers. No
 * animation thread, font renderer or separate scrolling engine is introduced. */
static void (*original_scroll_prepare)(unsigned,unsigned);
static void (*original_scroll_start)(const uint16_t *,void *,unsigned);
static void (*original_scroll_run)(unsigned);
static void (*scroll_timer)(unsigned,unsigned,unsigned)=(void *)0x18e260u;
static void (*scroll_kill)(unsigned,unsigned)=(void *)0x18e2a0u;
static int (*scroll_destroy)(void *)=(void *)0x18e730u;
static void (*scroll_show)(void *,unsigned)=(void *)0x1cec2cu;
static uint8_t *scroll_state=(void *)0x02684610u;
static uint8_t *scroll_strings=(void *)0x0551abcau;
static const uint8_t *scroll_ids=(void *)0x004c97b8u;
static uint16_t scroll_text[2][256];
static unsigned scroll_owned[2],scroll_phase[2],scroll_seen[2],scroll_row[2];
enum { SCROLL_STEP_MS=60, SCROLL_TAIL_PX=24 };
static const void *scroll_selection=(void *)0x05b528ecu;
static void put_word(void *p,unsigned value){memcpy(p,&value,4);}
static void scroll_prepare(unsigned lane,unsigned row)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    if(lane>1 || row>11 || !shown || !list_view().track_layout) {
        if(lane<2){scroll_owned[lane]=0;scroll_phase[lane]=0;}
        original_scroll_prepare(lane,row);
    } else {
        uint8_t *state=scroll_state+lane*0x74;
        uint16_t *source=(void *)(scroll_strings+lane*0x1ce4+(row+1)*0x238);
        uint16_t saved[256];memcpy(saved,source,sizeof(saved));
        unsigned n=0;while(n<255 && saved[n] && saved[n]!=SEP)n++;
        memcpy(scroll_text[lane],saved,n*2);scroll_text[lane][n]=0;
        void *root=(void *)(unsigned long)w32(root_pointer);
        void *glyph=root?object_by_id(root,(int)(int16_t)h16(scroll_ids+0x100+(row+lane*12)*2)):0;
        unsigned right=glyph?h16((uint8_t *)glyph+0x1c):0;
        /* The native right lane sees only its own text and actual width;
         * our in-row metadata transport never reaches the scroll surface. */
        if(lane==1 && glyph)put16((uint8_t *)glyph+0x1c,(unsigned)shown->x-8u);
        memcpy(source,scroll_text[lane],(n+1)*2);
        original_scroll_prepare(lane,row);
        memcpy(source,saved,sizeof(saved));
        if(lane==1 && glyph)put16((uint8_t *)glyph+0x1c,right);
        put_word(state+0x20,(unsigned)(unsigned long)scroll_text[lane]);
        scroll_owned[lane]=1;scroll_phase[lane]=0;
        unsigned timer=w32(state+0x38);
        if(timer){scroll_kill(0x82a,timer);scroll_timer(0x82a,timer,2000);}
    }
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
}
static void scroll_start(const uint16_t *text,void *glyph,unsigned lane)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    original_scroll_start(text,glyph,lane);
    if(lane<2 && shown && scroll_owned[lane]) {
        unsigned timer=w32(scroll_state+lane*0x74+0x10);
        scroll_kill(0x82a,timer);scroll_timer(0x82a,timer,SCROLL_STEP_MS);
    }
    if(lane==1 && shown && scroll_owned[1]) {
        /* Keep the added field visible. The ordinary renderer omits only the
         * prefix while the native surface paints that part of the row. */
        scroll_show(glyph,1);
    }
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
}
/* Move the native repeated copy outside the viewport while it paints.
 * Keep its real measured width intact between calls. */
static void scroll_native_frame(unsigned lane,uint8_t *state,unsigned width,unsigned viewport)
{
    put_word(state+0x48,width+viewport+SCROLL_TAIL_PX);
    original_scroll_run(lane);
    put_word(state+0x48,width);
}
static void scroll_run(unsigned lane)
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    if(lane<2 && shown && scroll_owned[lane]) {
        uint8_t *state=scroll_state+lane*0x74;
        unsigned width=w32(state+0x48),viewport=w32(state+0x2c),timer=w32(state+0x10);
        if(w32(state+0x24) && width>viewport) {
            int offset=(int)w32(state+0x58);unsigned end=width+SCROLL_TAIL_PX;
            if(scroll_phase[lane]==1) {
                /* Native run advances by three pixels. Draw the start again,
                 * then pause this same native timer for two seconds. */
                put_word(state+0x58,3);put_word(state+0x64,0);
                scroll_native_frame(lane,state,width,viewport);scroll_phase[lane]=2;
                scroll_kill(0x82a,timer);scroll_timer(0x82a,timer,2000);
                __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);return;
            }
            if(scroll_phase[lane]==2) {
                scroll_phase[lane]=0;scroll_kill(0x82a,timer);scroll_timer(0x82a,timer,SCROLL_STEP_MS);
            }
            if(offset<=0 && (unsigned)(-offset)+3>=end) {
                put_word(state+0x58,(unsigned)(3-(int)end));scroll_phase[lane]=1;
            }
            scroll_native_frame(lane,state,width,viewport);
            __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);return;
        }
    }
    original_scroll_run(lane);
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
}
/* Stock scroll eligibility was computed before the added column narrowed the
 * text. Reuse its setup for the selected native glyph after layout is final. */
static void scroll_observe(void *model)
{
    if(!shown || !list_view().track_layout || !browse_visible() || menu_visible())return;
    unsigned row=w32(scroll_selection);if(row>=12)return;
    void *root=(void *)(unsigned long)w32(root_pointer);if(!root)return;
    unsigned id=rx3_framework->browse->row_id(row);
    for(unsigned lane=0;lane<2;lane++) {
        int glyph_id=(int)(int16_t)h16(scroll_ids+0x100+(row+lane*12)*2);
        if(model!=object_by_id(root,glyph_id))continue;
        if(scroll_seen[lane]==id && scroll_row[lane]==row && scroll_owned[lane])return;
        uint8_t *state=scroll_state+lane*0x74;
        if(scroll_owned[lane]) {
            scroll_kill(0x82a,w32(state+8));scroll_kill(0x82a,w32(state+0x10));
            if(w32(state+0x24))scroll_destroy(state+0x24);
            scroll_show((void *)(unsigned long)w32(state+0x1c),1);
            int old_id=(int)(int16_t)h16(scroll_ids+0x100+(scroll_row[lane]+lane*12)*2);
            refresh_object(root,old_id);
        }
        scroll_seen[lane]=id;scroll_row[lane]=row;scroll_prepare(lane,row);return;
    }
}
/* Hand both native scroll surfaces back once the hooks are detached. */
static void release_scroll(void)
{
    for(unsigned lane=0;lane<2;lane++)if(scroll_owned[lane]) {
        uint8_t *state=scroll_state+lane*0x74;
        scroll_kill(0x82a,w32(state+8));scroll_kill(0x82a,w32(state+0x10));
        scroll_destroy(state+0x24);
        scroll_show((void *)(unsigned long)w32(state+0x1c),1);
        put_word(state+0x38,0);put_word(state+0x3c,0);
        scroll_owned[lane]=scroll_phase[lane]=0;
    }
}
static int install_scroll_hooks(void)
{
    static const struct {unsigned address,a,b;} guards[]={
        {0x18e260,0xe92d4070,0xe24dd008},{0x18e2a0,0xe92d4070,0xe1a04001},
        {0x18e730,0xe92d4010,0xe1a04000},{0x1cec2c,0xe3500000,0x0a00000a}};
    for(unsigned i=0;i<sizeof(guards)/sizeof(*guards);i++)
        if(memcmp(rx3_framework->stock_code(guards[i].address),&guards[i].a,8))return 0;
    static const uint8_t prep[]={0x80,0x30,0x80,0xe0,0xb0,0x22,0x9f,0xe5};
    static const uint8_t start[]={0xf0,0x4f,0x2d,0xe9,0x74,0xa0,0xa0,0xe3};
    static const uint8_t run[]={0xf0,0x4f,0x2d,0xe9,0x74,0x40,0xa0,0xe3};
    original_scroll_prepare=(void *)rx3_hook(0x2995c8u,prep,(void *)scroll_prepare, (void **)&original_scroll_prepare);
    if(original_scroll_prepare)original_scroll_start=(void *)rx3_hook(0x2955d8u,start,(void *)scroll_start, (void **)&original_scroll_start);
    if(original_scroll_start)original_scroll_run=(void *)rx3_hook(0x29992cu,run,(void *)scroll_run, (void **)&original_scroll_run);
    return original_scroll_run!=0;
}
/* A record of the player's own, filled over a box in its window. */
static void column_fill(void *render,const void *model,int x1,int y1,int x2,int y2,uint32_t rgb)
{
    uint32_t shape[21];memcpy(shape,model,sizeof(shape));uint8_t *r=(void *)shape;
    /* Red in the low byte here, five, six and five bits. */
    uint32_t colour=((rgb>>19)&31u)|(((rgb>>10)&63u)<<8)|(((rgb>>3)&31u)<<16);
    memcpy(r+0x28,&colour,4);r[0x31]=1;r[0x24]=1;
    put16(r+0x18,(unsigned)x1);put16(r+0x1a,(unsigned)y1);
    put16(r+0x1c,(unsigned)x2);put16(r+0x1e,(unsigned)y2);
    rx3_framework->screen->draw_rectangle(render,r);
}
/* The mark: one short bar a colour, halfway down the end of the row. The text's
 * box starts lower than its row, and ends with it. */
static void column_mark(void *render,const void *model)
{
    enum { WIDTH=12,TILE=4,STEP=7,X=1262,ROW=50 };
    const struct rx3_browse_mark *mark=rx3_framework->browse->mark?rx3_framework->browse->mark():0;
    if(!mark)return;
    const uint8_t *m=model;
    int count=(int)mark->count,height=count*STEP-(STEP-TILE);
    int y=(int)h16(m+0x1e)-(ROW+height)/2;
    for(int i=0;i<count;i++,y+=STEP)
        column_fill(render,model,X,y,X+WIDTH,y+TILE,mark->colours[i]);
}
/* Native glyph ABI: rect at 0x18, UTF-16 at 0x34, length byte at 0x38, text
 * alignment at 0x3c: up and down modulo three, then left, centre and right in
 * steps of three. Keep the native font, colour and window ancestry. */
static void column_cell(void *render,const void *model,void (*text)(void *,void *),
                        const uint16_t *from,unsigned length,int left,int right,int against_right)
{
    uint32_t clone[21];uint16_t copy[256]={0};
    if(!length || length>255)return;
    memcpy(clone,model,sizeof(clone));memcpy(copy,from,length*2);
    uint8_t *c=(void *)clone;uint32_t pointer=(uint32_t)(unsigned long)copy;
    memcpy(c+0x34,&pointer,4);c[0x38]=(uint8_t)length;
    put16(c+0x18,(unsigned)left);put16(c+0x1c,(unsigned)right);
    if(against_right)c[0x3c]=(uint8_t)(c[0x3c]%3+6);
    text(render,c);
}
static int column_draw_text(void *render,void *model,void (*text)(void *,void *))
{
    const struct column_choice *selected=__atomic_load_n(&shown,__ATOMIC_SEQ_CST);
    if(selected)scroll_observe(model);
    else selected=&choice;
    uint8_t *m=model;
    const uint16_t *s=(void *)(unsigned long)w32(m+0x34);
    unsigned n=m[0x38],split=0;
    if(!s || !n)return 0;
    if(n==255){n=0;while(n<255 && s[n])n++;}
    if(n<4 || s[n-2]!=END || s[n-1]!=SEP)return 0;
    while(split<n-2 && s[split]!=SEP)split++;
    unsigned end=n-2,value=split+1,key=value;
    while(key<end && s[key]!=KEY)key++;
    if(key>=end)return 0;
    int marked=s[end-1]==MARK;if(marked)end--;
    int left=(int)h16(m+0x18);
    int native_prefix=scroll_owned[1] && w32(scroll_state+0x74+0x24) &&
        (void *)(unsigned long)w32(scroll_state+0x74+0x1c)==model;
    /* The selected row natively ends at LOAD 1; every row ends where its column
     * does, now that the touch actions are off. */
    if(!native_prefix)column_cell(render,model,text,s,split,left,selected->x-8,0);
    if(selected->x<KEY_X)
        column_cell(render,model,text,s+value,key-value,selected->x+(selected->right?4:COLUMN_INSET),
                    KEY_X-9,selected->right);
    column_cell(render,model,text,s+key+1,end-key-1,KEY_X+COLUMN_INSET,LIST_RIGHT-22,0);
    if(marked)column_mark(render,model);
    return 1;
}

/* The native list is laid out from two tables in the player's data: where a
 * track's text ends when a second field follows, and where that field starts,
 * behind an icon of its own. Three left layouts and one right one serve every
 * track list; the columns move there, so rows, scrolling and redraws stay the
 * player's. Restored as they were when the module stops. */
enum { LEFT_STEP=28, RIGHT_STEP=36, LEFT_EDGE=844, RIGHT_TEXT_X=898, NATIVE_RULE_X=855,
       OBJECT_HEADER=66, OBJECT_PREVIEW=68, OBJECT_ROW_RULE=47, OBJECT_HEADER_RULE=51 };
static uint8_t *left_layouts=(void *)0x00526c4cu,*right_layout=(void *)(0x00526b08u+2u*RIGHT_STEP);
static const uint8_t *browser_state=(void *)0x0551ab28u;
static int set_columns(int ours)
{
    static const uint8_t tracks[]={7,10,14};
    unsigned from=ours?LEFT_EDGE:SECOND_X-10,to=ours?SECOND_X-10:LEFT_EDGE;
    unsigned text=ours?RIGHT_TEXT_X:SECOND_X+COLUMN_INSET,icon=ours?1u:0u;
    for(unsigned i=0;i<sizeof(tracks);i++)
        if(h16(left_layouts+tracks[i]*LEFT_STEP+24)!=from)return 0;
    if(w32(right_layout+4)!=icon || h16(right_layout+34)!=text)return 0;
    for(unsigned i=0;i<sizeof(tracks);i++)put16(left_layouts+tracks[i]*LEFT_STEP+24,to);
    icon=ours?0u:1u;memcpy(right_layout+4,&icon,4);
    put16(right_layout+34,ours?SECOND_X+COLUMN_INSET:RIGHT_TEXT_X);return 1;
}
/* The native layouts of a track list with a second field: a playlist, a list of
 * tracks, and that list with its numbers. */
static int list_columns(void)
{
    unsigned mode=w32(browser_state+4);
    return mode==4 || mode==38 || mode==40;
}
static int list_numbered(void)
{
    unsigned mode=w32(browser_state+4);
    void *root=(void *)(unsigned long)w32(root_pointer);
    const uint8_t *title=list_columns() && root?object_by_id(root,64):0;
    return mode!=38 && title && h16(title+0x18)>=PLAYLIST_TITLE_X;
}
static const uint16_t *field_name(unsigned field)
{
    static const struct { uint8_t field; uint16_t name[13]; } names[]={
        {7,{'A','r','t','i','s','t'}},{2,{'A','l','b','u','m'}},{13,{'B','P','M'}},
        {10,{'R','a','t','i','n','g'}},{6,{'G','e','n','r','e'}},{35,{'C','o','m','m','e','n','t'}},
        {11,{'T','i','m','e'}},{41,{'R','e','m','i','x','e','r'}},{14,{'L','a','b','e','l'}},
        {40,{'O','r','i','g','.',' ','A','r','t','i','s','t'}},{15,{'K','e','y'}},
        {16,{'B','i','t','r','a','t','e'}},{17,{'Y','e','a','r'}},
        {46,{'D','a','t','e',' ','A','d','d','e','d'}}};
    static const uint16_t none[]={0};
    for(unsigned i=0;i<sizeof(names)/sizeof(*names);i++)if(names[i].field==field)return names[i].name;
    return none;
}
/* What the band shows now, and one word that changes with it. The second field
 * is unknown for the moment between a sort and its first page: keep the last. */
static unsigned header_second;
static unsigned header_now(struct header_view *view,const struct column_choice *c)
{
    static const uint16_t number[]={'#',0},title[]={'T','r','a','c','k',0};
    struct rx3_browse_view list=list_view();
    int numbered=list_numbered(),n=0;
    unsigned second=list.second?list.second:header_second;
    header_second=second;
    memset(view,0,sizeof(*view));
    view->sort=list.sort;view->total=list.total;
    view->light=rx3_framework->images->light_active()!=0;
    if(numbered)view->columns[n++]=(struct header_column){TITLE_X,0,number,0};
    view->columns[n++]=(struct header_column){numbered?PLAYLIST_TITLE_X:TITLE_X,1,title,1};
    unsigned sort=sort_for_field(second);
    view->columns[n++]=(struct header_column){SECOND_X,sort?sort:SORT_NONE,field_name(second),0};
    if(c->x<KEY_X)view->columns[n++]=(struct header_column){c->x,sort_for_field(c->field),c->caption,0};
    view->columns[n++]=(struct header_column){KEY_X,12,field_name(15),0};
    view->count=n;
    /* Never zero, which stands for a band not composed yet. */
    return 0x8000u|(list.total&0x7fffu)|(list.sort&255u)<<16|(second&63u)<<24|
        (unsigned)(view->light|numbered<<1)<<30;
}
/* The band is composed when it changes, each time in the buffer not on screen. */
static uint16_t header_pixels[2][HEADER_WIDTH*HEADER_HEIGHT],preview_pixels[2][PREVIEW_WIDTH*HEADER_HEIGHT];
static unsigned header_shown,header_turn,preview_ready;
static int draw_header(void *render,const void *model,const struct column_choice *c,int preview)
{
    const uint8_t *m=model;int top=(int)h16(m+0x1a);unsigned image;
    /* A picture is drawn from an image's record: the native heading's own. */
    model=object_by_id((void *)(unsigned long)w32(root_pointer),preview?67:64);
    if(!model)return 0;
    if(preview) {
        int light=rx3_framework->images->light_active()!=0;
        if(!(preview_ready&(1u<<light))){header_preview_render(light,preview_pixels[light]);preview_ready|=1u<<light;}
        image=rx3_image_of(preview_pixels[light],PREVIEW_WIDTH,HEADER_HEIGHT);
        if(image)rx3_framework->screen->draw_image(render,model,PREVIEW_X,top,LIST_X,top+HEADER_HEIGHT,image);
        return image!=0;
    }
    struct header_view view;unsigned state=header_now(&view,c);
    if(state!=header_shown) {
        header_turn^=1u;header_render(&view,header_pixels[header_turn]);header_shown=state;
    }
    image=rx3_image_of(header_pixels[header_turn],HEADER_WIDTH,HEADER_HEIGHT);
    if(image)rx3_framework->screen->draw_image(render,model,LIST_X,top,LIST_RIGHT,top+HEADER_HEIGHT,image);
    return image!=0;
}
/* The band's own fills carry the pictures, so whatever part of it is drawn
 * again shows the same thing. The two rules the player keeps for its second
 * column span every column of ours and draw them all. */
static int list_object(const void *model,unsigned id)
{
    void *root=(void *)(unsigned long)w32(root_pointer);
    return root && model==object_by_id(root,(int)id);
}
static int column_rectangle(void *render,void *model,void (*draw)(void *,void *))
{
    __atomic_add_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    const struct column_choice *c=__atomic_load_n(&shown,__ATOMIC_SEQ_CST);
    const uint8_t *m=model;int drawn=0;
    if(c && h16(m+0x10)==0x801u && list_columns()) {
        if(h16(m+0x18)==SECOND_X && h16(m+0x1c)==KEY_X+1) {
            /* In the header the pictures hold the rules. */
            if(list_object(model,OBJECT_HEADER_RULE))drawn=1;
            else if(list_object(model,OBJECT_ROW_RULE)) {
                const int x[3]={SECOND_X,c->x,KEY_X};
                for(int i=0;i<3;i++)if(!i || x[i]!=x[i-1]) {
                    uint32_t rule[21];memcpy(rule,model,sizeof(rule));
                    put16((uint8_t *)rule+0x18,(unsigned)x[i]);put16((uint8_t *)rule+0x1c,(unsigned)x[i]+1u);
                    draw(render,rule);
                }
                drawn=1;
            }
        } else if(list_object(model,OBJECT_HEADER))drawn=draw_header(render,model,c,0);
        else if(list_object(model,OBJECT_PREVIEW))drawn=draw_header(render,model,c,1);
    }
    __atomic_sub_fetch(&column_callbacks,1u,__ATOMIC_SEQ_CST);
    return drawn;
}
/* The player has put its own rules back: stretch them over our columns, or
 * leave them to the lists that are not ours. */
static void column_laid_out(void)
{
    static const uint8_t rules[]={OBJECT_ROW_RULE,OBJECT_HEADER_RULE};
    const struct column_choice *c=__atomic_load_n(&shown,__ATOMIC_SEQ_CST);
    void *root=(void *)(unsigned long)w32(root_pointer);
    if(!root)return;
    int ours=c && list_columns();
    for(unsigned i=0;i<sizeof(rules);i++) {
        uint8_t *rule=object_by_id(root,rules[i]);if(!rule)continue;
        int wide=h16(rule+0x18)==SECOND_X && h16(rule+0x1c)==KEY_X+1;
        if(wide==ours)continue;
        put16(rule+0x18,ours?SECOND_X:NATIVE_RULE_X);put16(rule+0x1c,ours?KEY_X+1:NATIVE_RULE_X+1);
        refresh_object(root,rules[i]);
    }
    if(!ours)return;
    struct header_view view;
    if(header_now(&view,c)!=header_shown)refresh_object(root,OBJECT_HEADER);
}

/* Images of the track list this module stands in for: 8 and 9 are the two
 * floating Browse LOAD images, the others the native headings under our band.
 * Restrict by object identity, not shared image IDs: track-info and other
 * screens survive. */
static int column_hide_image(const void *model)
{
    static const uint8_t headings[]={67,65,64,55};
    if(!__atomic_load_n(&shown,__ATOMIC_SEQ_CST) || h16((const uint8_t *)model+0x10)!=0x801u)return 0;
    if(list_object(model,8) || list_object(model,9))return 1;
    if(!list_columns())return 0;
    for(unsigned i=0;i<sizeof(headings);i++)if(list_object(model,headings[i]))return 1;
    return 0;
}

/* The row pass, on the database worker: one page, then each of its rows. */
static unsigned page_replace;
static struct rx3_browse_fields column_page(const struct rx3_browse_page *page)
{
    if(preserve_field && (preserve_db!=page->db || preserve_depth!=page->depth))preserve_field=0;
    unsigned second=preserve_field?preserve_field:page->second;
    /* The field the native column is rewritten with, if any. */
    page_replace=native_bpm(&choice,second)?13u:preserve_field;
    if(page_replace)second=page_replace;
    struct rx3_browse_fields fields={choice.x<KEY_X?choice.field:0u,page_replace,second,1};
    return fields;
}
static unsigned column_row(unsigned i,uint8_t *entry,unsigned *category,unsigned key,int marked,
                           uint16_t value[128],uint16_t native_value[128],uint8_t *out)
{
    static const uint16_t dash[]={0x2014,0},name[]={'K','E','Y',0};
    uint16_t notes[4];rx3_key_text(notes,(int)key-1);
    if(!i)column_copy(value,choice.caption,120);
    else if(!value[0])column_copy(value,dash,1);
    uint8_t replacement[532];
    if(page_replace)entry=replace_row_field(entry,replacement,native_value,page_replace,i,category);
    return append(out,entry,value,i?notes[0]?notes:dash:name,marked);
}
static void column_wanted(unsigned *field,unsigned *kept,int *key)
{
    *field=choice.field;*kept=__atomic_load_n(&preserve_field,__ATOMIC_SEQ_CST);*key=1;
}
static const struct rx3_browse_column column_rows={column_page,column_row,column_wanted,column_laid_out};
static const struct rx3_screen_client column_screen={
    .touch=column_touch,.hide_image=column_hide_image,.draw_text=column_draw_text,
    .draw_rectangle=column_rectangle};
static int column_start(void)
{
    if(!install_load_hooks() || !install_beside_title() || !install_sort_hooks() || !install_scroll_hooks() ||
       !rx3_add_column(&column_rows) || !set_columns(1))return 0;
    install_preview_hooks();
    __atomic_store_n(&shown,&choice,__ATOMIC_SEQ_CST);
    return rx3_claim_screen(&column_screen);
}
/* The core has detached the hooks and released the rows and the screen. */
static void column_stop(void)
{
    __atomic_store_n(&shown,0,__ATOMIC_SEQ_CST);
    rx3_wait_idle(&column_callbacks);
    release_scroll();
    set_columns(0);column_laid_out();
    sort_pending=0;sort_capture=0;preserve_field=0;header_shown=0;
}
