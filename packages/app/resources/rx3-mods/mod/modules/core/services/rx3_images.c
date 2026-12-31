/* SPDX-License-Identifier: MPL-2.0 */
#include "rx3_images.h"
#include "rx3_hooks.h"
#include "rx3_log.h"
/* Three suggestion colours need five native states each, the numbers of the
   BEAT FX indicator ten. */
#define IMAGE_LIMIT 34u
#define IMAGE_FIRST 0x1700u
#define IMAGE_PIXELS 1024u
struct variant {
    const void *owner;
    unsigned int source, ready, bitmap_width, bitmap_height;
    /* Another picture whose ground this one takes, one past its number. */
    unsigned int beside;
    const void *source_base;
    uint32_t source_offset;
    uint16_t source_width, source_height;
    uint16_t from, to, pixels[IMAGE_PIXELS];
    uint32_t record[11];
};
static struct variant variants[IMAGE_LIMIT];
/* Preserve antialiasing shades along the source colour's RGB565 ray. */
static uint16_t recolour(uint16_t pixel,uint16_t from,uint16_t to)
{
    unsigned r=pixel>>11,g=(pixel>>5)&63,b=pixel&31;
    unsigned fr=from>>11,fg=(from>>5)&63,fb=from&31;
    if(r*fg!=g*fr || r*fb!=b*fr || g*fb!=b*fg)return pixel;
    unsigned scale=fr?fr:(fg?fg:fb),amount=fr?r:(fg?g:b);
    if(!scale || amount>scale)return pixel==from?to:pixel;
    return (uint16_t)((((to>>11)*amount+scale/2)/scale)<<11 |
        (((((to>>5)&63)*amount+scale/2)/scale)<<5) |
        (((to&31)*amount+scale/2)/scale));
}
static unsigned int register_recolour(const void *owner,unsigned int source,uint16_t from,uint16_t to)
{
    if (!owner || source>=IMAGE_FIRST || from==to) return 0;
    for(unsigned int i=0;i<IMAGE_LIMIT;i++) {
        struct variant *v=&variants[i];
        if(v->owner) continue;
        v->source=source;v->from=from;v->to=to;v->ready=0;
        v->bitmap_width=v->bitmap_height=v->beside=0;
        __atomic_store_n(&v->owner,owner,__ATOMIC_SEQ_CST);
        return IMAGE_FIRST+i;
    }
    return 0;
}
unsigned int rx3_image_register_bitmap(const void *owner,unsigned int source,
    const uint16_t *pixels,unsigned int width,unsigned int height)
{
    if(!owner || !pixels || source>=IMAGE_FIRST || !width || !height ||
       width>IMAGE_PIXELS || height>IMAGE_PIXELS/width) return 0;
    for(unsigned int i=0;i<IMAGE_LIMIT;i++) {
        struct variant *v=&variants[i];
        if(v->owner) continue;
        v->source=source;v->bitmap_width=width;v->bitmap_height=height;
        v->beside=0;v->ready=0;memcpy(v->pixels,pixels,width*height*2u);
        __atomic_store_n(&v->owner,owner,__ATOMIC_SEQ_CST);
        return IMAGE_FIRST+i;
    }
    return 0;
}
unsigned int rx3_image_register_ground(const void *owner,unsigned int source,unsigned int beside)
{
    if(!owner || source>=IMAGE_FIRST || beside>=IMAGE_FIRST || source==beside) return 0;
    for(unsigned int i=0;i<IMAGE_LIMIT;i++) {
        struct variant *v=&variants[i];
        if(v->owner) continue;
        v->source=source;v->beside=beside+1u;v->ready=0;
        v->bitmap_width=v->bitmap_height=0;
        __atomic_store_n(&v->owner,owner,__ATOMIC_SEQ_CST);
        return IMAGE_FIRST+i;
    }
    return 0;
}
static void unregister_owner(const void *owner)
{
    for(unsigned int i=0;i<IMAGE_LIMIT;i++)
        if(variants[i].owner==owner) __atomic_store_n(&variants[i].owner,0,__ATOMIC_SEQ_CST);
}
unsigned int rx3_image_count(void)
{
    unsigned int n=0;
    for(unsigned int i=0;i<IMAGE_LIMIT;i++) n+=variants[i].owner!=0;
    return n;
}
/* Frames sit past the variants. The record is cut from a stock RGB565 one, the
   180x50 tab, so every field nobody has named keeps a value the player uses. */
#define FRAME_FIRST (IMAGE_FIRST+0x80u)
#define FRAME_SOURCE 0x1598u
static struct {
    const uint16_t *pixels;
    uint16_t width, height;
    uint32_t record[11];
} frames[RX3_IMAGE_FRAMES];
static unsigned int image_frame(const uint16_t *pixels,unsigned int width,unsigned int height)
{
    unsigned int slot=0;
    if(!pixels || !width || !height || width>1280u || height>800u) return 0;
    while(slot<RX3_IMAGE_FRAMES && frames[slot].pixels && frames[slot].pixels!=pixels) slot++;
    if(slot==RX3_IMAGE_FRAMES) return 0;
    frames[slot].pixels=pixels;
    frames[slot].width=(uint16_t)width;frames[slot].height=(uint16_t)height;
    return FRAME_FIRST+slot;
}
static void *resolve_frame(unsigned int slot,void *(*lookup)(unsigned int),const void *base)
{
    const uint8_t *source=frames[slot].pixels ? lookup(FRAME_SOURCE) : 0;
    if(!source) return 0;
    uint8_t *record=(uint8_t *)frames[slot].record;
    uint32_t pixels=(uint32_t)(unsigned long)frames[slot].pixels;
    uint32_t offset=(uint32_t)((unsigned long)frames[slot].pixels-(unsigned long)base);
    memcpy(record,source,44);
    memcpy(record+4,&frames[slot].width,2);memcpy(record+6,&frames[slot].height,2);
    memcpy(record+0x0c,&pixels,4);
    record[0x18]=1u;record[0x19]=0u;
    memcpy(record+0x20,&offset,4);memset(record+0x24,0,4);
    return record;
}
/* The ground of a picture is the colour most of it has: the 7 of BEAT FX has a
   corner one step off its own. Without one, the first pixel. */
#define IMAGE_KEY 0xf81fu
static uint16_t picture_ground(const uint8_t *record,const void *base)
{
    uint16_t width,height,ground=0;
    uint32_t offset;
    memcpy(&width,record+4,2);memcpy(&height,record+6,2);
    memcpy(&offset,record+0x20,4);
    const uint16_t *pixels=(const void *)((unsigned long)base+offset);
    unsigned int count=(unsigned int)width*height,votes=0,seen=0,own=0;
    if(count>IMAGE_PIXELS) return pixels[0];
    for(unsigned int i=0;i<count;i++) {
        if(pixels[i]==IMAGE_KEY) continue;
        if(!votes) ground=pixels[i];
        votes+=pixels[i]==ground?1u:~0u;
    }
    for(unsigned int i=0;i<count;i++) {
        seen+=pixels[i]!=IMAGE_KEY;
        own+=pixels[i]==ground;
    }
    return votes && own*2u>seen ? ground : pixels[0];
}
/* A colour no eye tells from the ground belongs to it. */
static int on_ground(uint16_t pixel,uint16_t ground)
{
    int red=(pixel>>11)-(ground>>11),green=(pixel>>5&63)-(ground>>5&63),blue=(pixel&31)-(ground&31);
    return pixel!=IMAGE_KEY && red>=-1 && red<=1 && green>=-2 && green<=2 && blue>=-1 && blue<=1;
}
/* Firmware adapter calls on the serialized native rendering thread. Offsets
   always use the current image-table base, including after a theme change. */
void *rx3_image_resolve(unsigned int id,void *(*lookup)(unsigned int),const void *base)
{
    if(id>=FRAME_FIRST && id<FRAME_FIRST+RX3_IMAGE_FRAMES && lookup && base)
        return resolve_frame(id-FRAME_FIRST,lookup,base);
    if(id<IMAGE_FIRST || id>=IMAGE_FIRST+IMAGE_LIMIT || !lookup || !base) return 0;
    struct variant *v=&variants[id-IMAGE_FIRST];
    if(!__atomic_load_n(&v->owner,__ATOMIC_SEQ_CST)) return 0;
    /* Its pixels come from stock pictures, which nobody else may have drawn in
       this mode. The ground first: preparing one may take the other's place. */
    uint16_t ground=0;
    if(v->beside) {
        rx3_image_drawn(v->beside-1u);
        const uint8_t *beside=lookup(v->beside-1u);
        if(!beside) return 0;
        ground=picture_ground(beside,base);
    }
    rx3_image_drawn(v->source);
    const uint8_t *source=lookup(v->source);
    if(!source) return 0;
    uint16_t width,height;
    uint32_t offset;
    memcpy(&width,source+4,2);memcpy(&height,source+6,2);
    unsigned int count=(unsigned int)width*height;
    if(!width || !height || count>IMAGE_PIXELS || source[0x19] ||
       (source[0x18]!=1 && source[0x18]!=2)) return 0;
    memcpy(v->record,source,44);
    memcpy(&offset,source+0x20,4);
    if(v->beside) {
        uint16_t from=picture_ground(source,base);
        if(from!=v->from || ground!=v->to) v->ready=0;
        v->from=from;v->to=ground;
    }
    if(v->bitmap_width) {
        width=(uint16_t)v->bitmap_width;height=(uint16_t)v->bitmap_height;
        memcpy((uint8_t *)v->record+4,&width,2);
        memcpy((uint8_t *)v->record+6,&height,2);
        /* The replacement is raw RGB565, with no source palette. */
        memset((uint8_t *)v->record+0x24,0,4);
    } else if(!v->ready || v->source_base!=base || v->source_offset!=offset ||
       v->source_width!=width || v->source_height!=height) {
        const uint16_t *pixels=(const void *)((unsigned long)base+offset);
        /* Offsets wrap at 32 bits on ARM; native tests use a nearby fixture. */
        for(unsigned int i=0;i<count;i++)
            v->pixels[i]=!v->beside ? recolour(pixels[i],v->from,v->to) :
                on_ground(pixels[i],v->from) ? v->to : pixels[i];
        v->source_base=base;v->source_offset=offset;
        v->source_width=width;v->source_height=height;v->ready=1;
    }
    offset=(uint32_t)((unsigned long)v->pixels-(unsigned long)base);
    memcpy((uint8_t *)v->record+0x20,&offset,4);
    /* lookup() already resolved the native record's absolute pixel pointer.
       Returning our record bypasses that native fixup, so resolve ours too. */
    uint32_t pixels=(uint32_t)(unsigned long)v->pixels;
    memcpy((uint8_t *)v->record+0x0c,&pixels,4);
    return v->record;
}

/* Native record replacements. The pixels are the core's own copies, which
   every table built after registration references. */
#define REPLACEMENT_LIMIT 4u
struct replacement {
    const void *owner;
    unsigned int image, width, height;
    uint16_t *dark, *light;
};
static struct replacement replacements[REPLACEMENT_LIMIT];
/* Stock pictures made of two. `pixels` is set once a table has them. */
#define SPLICE_LIMIT 4u
struct splice {
    const void *owner;
    unsigned int image, from, x, width;
    uint16_t *pixels;
};
static struct splice splices[SPLICE_LIMIT];
/* Runs of stock pictures shown in the place of others. */
#define ALIAS_LIMIT 16u
static struct {
    const void *owner;
    unsigned int first, from, count;
} aliases[ALIAS_LIMIT];
static uint8_t *dark_table, *light_table;
static const uint8_t *stock_table;
static volatile int tables_published, light_selected, fill_suspended;
static const void *policy_owner;
static const struct rx3_image_policy *policy;

/* The display-mode fill adapter. The player keeps the colour of its next
   solid fill in one word: blue at bits 0..4, green at 8..13, red at 16..20.
   A rectangle carries its width and height at offsets 8 and 10. */
#define HW_FILL_RECT ((unsigned long)0x001a46dc)
#define FILL_REGISTER ((unsigned long)0x02459748)
static const uint8_t hw_fill_rect_guard[8] = {0xf0,0x41,0x2d,0xe9,0x08,0xd0,0x4d,0xe2};
typedef int (*hw_fill_rect_fn)(void *, const uint8_t *);
/* What it does: sets the colour and fills, with two calls of the DirectFB
   surface it finds in its target. It leaves the low bits of each channel at
   zero, which a 16-bit window never notices. The screen has 32 bits, and there
   a light grey comes out a little darker than the same grey in a window. */
#define HW_FILL_SURFACE_CODE ((unsigned long)0x001a46e4)
#define HW_FILL_COLOUR_CODE ((unsigned long)0x001a4730)
#define HW_FILL_DRAW_CODE ((unsigned long)0x001a4750)
#define HW_FILL_SURFACE 28u
#define HW_FILL_COLOUR 84u
#define HW_FILL_DRAW 148u
static int fill_widened;
static struct installed_hook fill_hook;
static hw_fill_rect_fn original_fill;
static unsigned int fill_active;

static int replaced(unsigned int image)
{
    for (unsigned int i = 0; i < REPLACEMENT_LIMIT; i++)
        if (replacements[i].owner && replacements[i].image == image) return 1;
    return 0;
}

static uint16_t *kept_copy(const uint16_t *pixels, size_t bytes)
{
    void *copy = mmap(0, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (copy == MAP_FAILED) return 0;
    memcpy(copy, pixels, bytes);
    return copy;
}

static void drop_copies(struct replacement *r)
{
    size_t bytes = (size_t)r->width * r->height * 2u;
    if (r->dark) munmap(r->dark, bytes);
    if (r->light) munmap(r->light, bytes);
    memset(r, 0, sizeof(*r));
}

static int replace_native(const void *owner, unsigned int image, const uint16_t *dark,
                          const uint16_t *light, unsigned int width, unsigned int height)
{
    if (!owner || !dark || !width || !height || width > 0xffffu || height > 0xffffu ||
        image >= RX3_STOCK_IMAGE_COUNT || replaced(image) ||
        __atomic_load_n(&tables_published, __ATOMIC_SEQ_CST)) return 0;
    size_t bytes = (size_t)width * height * 2u;
    for (unsigned int i = 0; i < REPLACEMENT_LIMIT; i++) {
        struct replacement *r = &replacements[i];
        if (r->owner) continue;
        r->width = width; r->height = height;
        r->dark = kept_copy(dark, bytes);
        r->light = light ? kept_copy(light, bytes) : 0;
        if (!r->dark || (light && !r->light)) {
            drop_copies(r);
            return 0;
        }
        r->image = image; r->owner = owner;
        return 1;
    }
    return 0;
}

static int splice_native(const void *owner, unsigned int image, unsigned int from,
                         unsigned int x, unsigned int width)
{
    if (!owner || !width || image == from || image >= RX3_STOCK_IMAGE_COUNT ||
        from >= RX3_STOCK_IMAGE_COUNT ||
        __atomic_load_n(&tables_published, __ATOMIC_SEQ_CST)) return 0;
    for (unsigned int i = 0; i < SPLICE_LIMIT; i++)
        if (splices[i].owner && splices[i].image == image) return 0;
    for (unsigned int i = 0; i < SPLICE_LIMIT; i++) {
        struct splice *s = &splices[i];
        if (s->owner) continue;
        s->image = image; s->from = from; s->x = x; s->width = width;
        s->owner = owner;
        return 1;
    }
    return 0;
}

static int alias_native(const void *owner, unsigned int first, unsigned int from, unsigned int count)
{
    unsigned int room = ALIAS_LIMIT;
    if (!owner || !count || count > RX3_STOCK_IMAGE_COUNT || first > RX3_STOCK_IMAGE_COUNT - count ||
        from > RX3_STOCK_IMAGE_COUNT - count || (first < from + count && from < first + count) ||
        __atomic_load_n(&tables_published, __ATOMIC_SEQ_CST)) return 0;
    for (unsigned int i = ALIAS_LIMIT; i--;) {
        if (!aliases[i].owner) room = i;
        else if (first < aliases[i].first + aliases[i].count && aliases[i].first < first + count) return 0;
    }
    if (room == ALIAS_LIMIT) return 0;
    aliases[room].first = first; aliases[room].from = from; aliases[room].count = count;
    aliases[room].owner = owner;
    return 1;
}

static int spliced(unsigned int image)
{
    if (!__atomic_load_n(&tables_published, __ATOMIC_SEQ_CST)) return 0;
    for (unsigned int i = 0; i < SPLICE_LIMIT; i++)
        if (splices[i].pixels && splices[i].image == image) return 1;
    return 0;
}

/* The pixels of a plain RGB565 record, or null. */
static const uint16_t *plain_pixels(const uint8_t *table, unsigned int image,
                                    uint16_t *width, uint16_t *height)
{
    const uint8_t *record = table + image * 44u;
    uint32_t offset;
    memcpy(width, record + 4u, 2u);
    memcpy(height, record + 6u, 2u);
    memcpy(&offset, record + 0x20u, 4u);
    if ((record[0x18u] != 1u && record[0x18u] != 2u) || record[0x19u] ||
        !*width || !*height || replaced(image)) return 0;
    return (const void *)(table + offset);
}

static void point_record(uint8_t *table, unsigned int image, const uint16_t *pixels)
{
    uint32_t offset = (uint32_t)(unsigned long)pixels - (uint32_t)(unsigned long)table;
    memcpy(table + image * 44u + 0x20u, &offset, 4u);
}

void rx3_image_retouch(uint8_t *table, unsigned int first, unsigned int last,
                       int (*paint)(unsigned int, uint16_t *, unsigned int, unsigned int))
{
    unsigned int done = 0;
    for (unsigned int image = first; image <= last && image < RX3_STOCK_IMAGE_COUNT; image++) {
        uint16_t width, height;
        const uint16_t *stock = plain_pixels(table, image, &width, &height);
        size_t bytes = (size_t)width * height * 2u;
        uint16_t *pixels = stock ? kept_copy(stock, bytes) : 0;
        if (!pixels) continue;
        if (!paint(image, pixels, width, height)) {
            munmap(pixels, bytes);
            continue;
        }
        point_record(table, image, pixels);
        done++;
    }
    rx3_log_number("native images retouched = ", done);
}

/* Dark table only: the light one starts as its copy, and the theme converts
   what it finds there. */
static void install_splices(uint8_t *table)
{
    for (unsigned int i = 0; i < SPLICE_LIMIT; i++) {
        struct splice *s = &splices[i];
        uint16_t width, height, from_width, from_height;
        if (!s->owner) continue;
        const uint16_t *base = plain_pixels(table, s->image, &width, &height);
        const uint16_t *from = plain_pixels(table, s->from, &from_width, &from_height);
        if (!base || !from || width != from_width || height != from_height || height < 3u ||
            s->x >= width || s->width > width - s->x) {
            rx3_log_number("native image not spliced = ", s->image);
            continue;
        }
        uint16_t *pixels = kept_copy(base, (size_t)width * height * 2u);
        if (!pixels) continue;
        for (unsigned int row = 1; row + 1u < height; row++)
            memcpy(pixels + row * width + s->x, from + row * width + s->x, s->width * 2u);
        point_record(table, s->image, pixels);
        s->pixels = pixels;
        rx3_log_number("native image spliced = ", s->image);
    }
}

/* On the dark table too, and for the same reason. */
static void install_aliases(uint8_t *table)
{
    unsigned int shown = 0, wanted = 0;
    for (unsigned int i = 0; i < ALIAS_LIMIT; i++)
        for (unsigned int at = 0; aliases[i].owner && at < aliases[i].count; at++) {
            unsigned int image = aliases[i].first + at, from = aliases[i].from + at;
            uint16_t width, height, from_width, from_height;
            const uint16_t *pixels = plain_pixels(table, from, &from_width, &from_height);
            wanted++;
            if (!pixels || !plain_pixels(table, image, &width, &height) || width != from_width ||
                height != from_height || table[image * 44u + 0x18u] != table[from * 44u + 0x18u]) continue;
            point_record(table, image, pixels);
            shown++;
        }
    if (wanted) rx3_log_number("native images shown for others = ", shown);
}

static int release_native(const void *owner)
{
    if (__atomic_load_n(&tables_published, __ATOMIC_SEQ_CST)) return 0;
    for (unsigned int i = 0; i < ALIAS_LIMIT; i++)
        if (aliases[i].owner == owner) aliases[i].owner = 0;
    for (unsigned int i = 0; i < SPLICE_LIMIT; i++)
        if (splices[i].owner == owner) splices[i].owner = 0;
    for (unsigned int i = 0; i < REPLACEMENT_LIMIT; i++)
        if (replacements[i].owner == owner) drop_copies(&replacements[i]);
    return 1;
}

/* Called by the table builder. The format byte is 2, the variant that
   honours the colour key: replacements may leave parts of themselves
   unpainted. That is a reading of one released build, not a measurement. */
void rx3_image_install_replacements(uint8_t *table, int light)
{
    if (!light) {
        install_splices(table);
        install_aliases(table);
    }
    for (unsigned int i = 0; i < REPLACEMENT_LIMIT; i++) {
        const struct replacement *r = &replacements[i];
        if (!r->owner) continue;
        uint8_t *record = table + r->image * 44u;
        if (light) {
            if (!r->light) continue;
            uint32_t offset = (uint32_t)(unsigned long)r->light - (uint32_t)(unsigned long)table;
            memcpy(record + 0x20u, &offset, 4u);
            continue;
        }
        uint16_t width = (uint16_t)r->width, height = (uint16_t)r->height;
        uint32_t pixels = (uint32_t)(unsigned long)r->dark - (uint32_t)(unsigned long)table;
        uint32_t no_palette = 0u;
        memcpy(record + 4u, &width, 2u);
        memcpy(record + 6u, &height, 2u);
        record[0x18u] = 2u;
        record[0x19u] = 0u;
        memcpy(record + 0x20u, &pixels, 4u);
        memcpy(record + 0x24u, &no_palette, 4u);
        rx3_log_number("native image replaced = ", r->image);
    }
}

int rx3_image_variants_wanted(void) { return policy != 0; }

void rx3_image_publish_tables(uint8_t *dark, uint8_t *light, const uint8_t *stock)
{
    dark_table = dark;
    light_table = light;
    stock_table = stock;
    __atomic_store_n(&tables_published, 1, __ATOMIC_SEQ_CST);
}

void rx3_image_suspend_fill(int suspended) { fill_suspended = suspended; }
int rx3_image_is_light(void) { return light_selected; }

int rx3_image_starting(void)
{
    const struct rx3_image_policy *current = __atomic_load_n(&policy, __ATOMIC_SEQ_CST);
    return current && current->starting && current->starting();
}

void rx3_image_drawn(unsigned int image)
{
    const struct rx3_image_policy *current = __atomic_load_n(&policy, __ATOMIC_SEQ_CST);
    if (current && current->drawn && image < RX3_STOCK_IMAGE_COUNT) current->drawn(image);
}

/* The same fill with whole channels, widened as a 16-bit pixel is for the
   display. 0 leaves it to the player. */
static int fill_whole(void *target, const uint8_t *rect, unsigned int colour)
{
    typedef int (*set_colour_fn)(void *, uint8_t, uint8_t, uint8_t, uint8_t);
    typedef int (*fill_fn)(void *, int, int, int, int);
    void *surface = *(void **)((uint8_t *)target + HW_FILL_SURFACE);
    if (!fill_widened || !surface) return 0;
    unsigned int blue = colour & 0x1fu, green = colour >> 8 & 0x3fu, red = colour >> 16 & 0x1fu;
    int corner[2];
    uint16_t size[2];
    memcpy(corner, rect, sizeof(corner));
    memcpy(size, rect + 8u, sizeof(size));
    return !(*(set_colour_fn *)((uint8_t *)surface + HW_FILL_COLOUR))(
               surface, (uint8_t)(red << 3 | red >> 2), (uint8_t)(green << 2 | green >> 4),
               (uint8_t)(blue << 3 | blue >> 2), 0xffu) &&
           !(*(fill_fn *)((uint8_t *)surface + HW_FILL_DRAW))(surface, corner[0], corner[1],
                                                              size[0], size[1]);
}

static int fill_hooked(void *target, const uint8_t *rect)
{
    int filled = 0;
    __atomic_add_fetch(&fill_active, 1u, __ATOMIC_SEQ_CST);
    const struct rx3_image_policy *current = __atomic_load_n(&policy, __ATOMIC_SEQ_CST);
    if (current && current->fill && light_selected && rect && !fill_suspended) {
        volatile unsigned int *fill = (volatile unsigned int *)FILL_REGISTER;
        uint16_t width, height;
        memcpy(&width, rect + 8u, 2u);
        memcpy(&height, rect + 10u, 2u);
        unsigned int colour = *fill, wanted = current->fill(colour, width, height);
        if (wanted != colour) {
            *fill = wanted;
            filled = target && fill_whole(target, rect, wanted);
        }
    }
    if (!filled) filled = original_fill(target, rect);
    __atomic_sub_fetch(&fill_active, 1u, __ATOMIC_SEQ_CST);
    return filled;
}

static int claim_variants(const void *owner, const struct rx3_image_policy *wanted)
{
    if (!owner || !wanted || policy_owner) return 0;
    if (!original_fill) {
        original_fill = (hw_fill_rect_fn)install_hook(&fill_hook, HW_FILL_RECT,
                                                      hw_fill_rect_guard, (void *)fill_hooked, (void **)&original_fill);
        if (!original_fill) return 0;
        fill_widened = *(const uint32_t *)HW_FILL_SURFACE_CODE == 0xe590401cu &&
                       *(const uint32_t *)HW_FILL_COLOUR_CODE == 0xe594c054u &&
                       *(const uint32_t *)HW_FILL_DRAW_CODE == 0xe594c094u;
    }
    policy_owner = owner;
    __atomic_store_n(&policy, wanted, __ATOMIC_SEQ_CST);
    return 1;
}

static void select_variant(int light)
{
    light_selected = light != 0;
    uint8_t *table = light_selected && light_table ? light_table : dark_table;
    if (table) {
        __sync_synchronize();
        *(uint8_t **)RX3_IMAGE_TABLE_POINTER = table;
    }
}

static void release_variants(const void *owner)
{
    if (!owner || owner != policy_owner) return;
    __atomic_store_n(&policy, 0, __ATOMIC_SEQ_CST);
    select_variant(0);
    int detached = original_fill && detach_hook(&fill_hook);
    for (;;) {
        rx3_wait_idle(&fill_active);
        usleep(10000u);
        if (!__atomic_load_n(&fill_active, __ATOMIC_SEQ_CST)) break;
    }
    policy_owner = 0;
    if (!original_fill) return;
    if (!detached) {
        log_line("images: fill adapter retained after restore failure");
        return;
    }
    (void)release_hook(&fill_hook);
    original_fill = 0;
}

static int variants_ready(void) { return dark_table && light_table; }

static int native_image(unsigned int image, struct rx3_native_image *out)
{
    if (!out || !dark_table || image >= RX3_STOCK_IMAGE_COUNT || replaced(image)) return 0;
    const uint8_t *record = dark_table + image * 44u;
    uint16_t width, height;
    uint32_t offset;
    memcpy(&width, record + 4u, 2u);
    memcpy(&height, record + 6u, 2u);
    memcpy(&offset, record + 0x20u, 4u);
    const uint16_t *pixels = (const void *)(dark_table + offset);
    /* Records whose pixels sit inside the stock record array carry no bitmap
       of their own. */
    uint32_t from_stock = (uint32_t)(unsigned long)pixels - (uint32_t)(unsigned long)stock_table;
    if (stock_table && from_stock <= RX3_STOCK_IMAGE_COUNT * 44u + 43u) return 0;
    out->width = width;
    out->height = height;
    out->format = record[0x18u];
    out->paletted = record[0x19u];
    out->pixels = pixels;
    return 1;
}

static int publish_variant(unsigned int image, const uint16_t *pixels)
{
    if (!light_table || !pixels || image >= RX3_STOCK_IMAGE_COUNT || replaced(image)) return 0;
    uint32_t offset = (uint32_t)(unsigned long)pixels - (uint32_t)(unsigned long)light_table;
    memcpy(light_table + image * 44u + 0x20u, &offset, 4u);
    return 1;
}

static int light_active(void) { return light_selected; }

unsigned int rx3_image_contributions(void)
{
    unsigned int n = policy != 0;
    for (unsigned int i = 0; i < REPLACEMENT_LIMIT; i++) n += replacements[i].owner != 0;
    for (unsigned int i = 0; i < SPLICE_LIMIT; i++) n += splices[i].owner != 0;
    for (unsigned int i = 0; i < ALIAS_LIMIT; i++) n += aliases[i].owner != 0;
    return n + rx3_image_count();
}

const struct rx3_images_owned rx3_images_owned={
    register_recolour, rx3_image_register_bitmap, unregister_owner,
    claim_variants, release_variants, replace_native, release_native, splice_native, alias_native
};
const struct rx3_image_service rx3_images={
    variants_ready, native_image, publish_variant, select_variant, light_active, replaced,
    0, 0, 0, 0, /* recolour, bitmap, use_variants, replace: the module runtime's */
    0, spliced, /* and splice */
    image_frame,
    0 /* alias: the module runtime's too */
};
