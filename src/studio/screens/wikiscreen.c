// MIT License

// Copyright (c) 2017 Vadim Grigoruk @nesbox // grigoruk@gmail.com

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "wikiscreen.h"

#include "api.h"
#include "studio/keyboard.h"
#include "studio/system.h"
#include "tools.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
    BAR = 11,
    MARGIN = 4,
    WIDTH = TIC80_WIDTH - 2 * MARGIN,
    INDENT = 8,
    SPACE = 3,

    LINE = 8,    // of text
    TITLE = 10,  // of a title
    CODE = 7,    // of code
    BLANK = 5,   // between two paragraphs
    HEAD = 12,   // over a block of code, with its buttons
    BUTTON = 38, // how wide one is
    DRAG = 4,    // how far a press goes before it is a drag
    STEP = LINE, // of a key
    WHEEL = 3 * LINE,
    COPIED = 90, // ticks

    GROUP_ROW = 11,
    PAGE_ROW = 10,
    HIT_ROW = 17,
};

// --- The machine ------------------------------------------------------------------

static bool keys(const WikiScreen* screen)
{
    return !screen->view->frame.captured;
}

static bool pointer(const WikiScreen* screen)
{
    return !screen->view->frame.pointerOwned;
}

static bool clicked(const WikiScreen* screen, tic_rect rect)
{
    return pointer(screen) && mouse_click(&screen->deps.mouse[tic_mouse_left], &rect);
}

static bool over(const WikiScreen* screen, tic_rect rect)
{
    return pointer(screen) && mouse_over(screen->tic, &rect);
}

static bool pressed(const WikiScreen* screen, tic_key key)
{
    return keys(screen) && keyboard_pressed(screen->tic, key);
}

static s32 print(const WikiScreen* screen, const char* text, s32 size, s32 x, s32 y, u8 color, bool fixed, bool alt)
{
    char part[256];
    s32 width = 0;

    while(size > 0)
    {
        s32 count = MIN(size, (s32)sizeof part - 1);

        while(count < size && count > 1 && ((u8)text[count] & 0xc0) == 0x80)
            count--;

        memcpy(part, text, (size_t)count);
        part[count] = '\0';
        width += tic_api_print(screen->tic, part, x + width, y, color, fixed, 1, alt);
        text += count;
        size -= count;
    }

    return width;
}

static s32 label(const WikiScreen* screen, const char* text, s32 x, s32 y, u8 color)
{
    return print(screen, text, (s32)strlen(text), x, y, color, false, false);
}

static s32 tiny(const WikiScreen* screen, const char* text, s32 x, s32 y, u8 color)
{
    return print(screen, text, (s32)strlen(text), x, y, color, false, true);
}

// the letters are drawn where nothing shows, as every measure of the studio
static s32 measure(void* data, const char* text, s32 size)
{
    return print(data, text, size, 0, -4 * TIC_FONT_HEIGHT, 0, false, false);
}

static s32 bodyTop(const WikiScreen* screen)
{
    return screen->view->editorTop + BAR;
}

static s32 bodyHeight(const WikiScreen* screen)
{
    return TIC80_HEIGHT - bodyTop(screen);
}

// Moves a part of the screen; true when a press on it was a press, and not the
// end of a drag.
static bool scrollTick(WikiScreen* screen, WikiScroll* scroll, s32 height)
{
    const tic_rect body = {0, bodyTop(screen), TIC80_WIDTH, bodyHeight(screen)};
    MouseState* mouse = &screen->deps.mouse[tic_mouse_left];
    const s32 y = tic_api_mouse(screen->tic).y;
    bool press = false;

    if(over(screen, body) && screen->tic->ram->input.mouse.scrolly)
        scroll->pos -= screen->tic->ram->input.mouse.scrolly > 0 ? WHEEL : -WHEEL;

    if(pointer(screen) && mouse_down(mouse, &body))
    {
        if(!scroll->held)
        {
            scroll->held = true;
            scroll->dragged = false;
            scroll->grabbed = scroll->pos;
        }

        if(abs(y - mouse->start.y) >= DRAG)
            scroll->dragged = true;

        if(scroll->dragged)
            scroll->pos = scroll->grabbed + mouse->start.y - y;
    }
    else
    {
        press = clicked(screen, body) && !scroll->dragged;
        scroll->held = scroll->dragged = false;
    }

    scroll->pos = CLAMP(scroll->pos, 0, MAX(0, height - bodyHeight(screen)));
    return press;
}

static void drawScroll(const WikiScreen* screen, const WikiScroll* scroll, s32 height)
{
    const s32 room = bodyHeight(screen);

    const s32 rest = height - room;

    if(rest <= 0 || height <= 0)
        return;

    const s32 size = MAX(room * room / height, 6);
    tic_api_rect(screen->tic, TIC80_WIDTH - 2, bodyTop(screen) + (room - size) * scroll->pos / rest, 2, size, tic_color_grey);
}

// --- The page ---------------------------------------------------------------------

// The language of a block: the one its code asks for, or the one it is said to be.
static void languageOf(const WikiBlock* block, char name[WIKI_LANG])
{
    static const char Tag[] = "script:";
    const char* tag = strstr(block->text, Tag);

    if(tag)
        tag += sizeof Tag - 1, tag += strspn(tag, " ");
    else
        tag = block->lang;

    snprintf(name, WIKI_LANG, "%.*s", (s32)strcspn(tag, " \n"), tag);
}

static const tic_script* scriptOf(const WikiBlock* block)
{
    char name[WIKI_LANG];
    languageOf(block, name);

    // the fork's Lua, as `new lua`
    if(strcmp(name, "lua") == 0)
        snprintf(name, sizeof name, "lua55");

    FOREACH_LANG(script)
    if(strcmp(script->name, name) == 0)
        return script;

    return NULL;
}

// Whether the code is a cart by itself, and not a piece of one.
static bool isCart(const WikiBlock* block)
{
    return strstr(block->text, "script:") && strstr(block->text, "TIC") && scriptOf(block);
}

static void addTarget(WikiScreen* screen, WikiTargetKind kind, s32 index, tic_rect rect)
{
    screen->target[screen->targets++] = (WikiTarget){kind, index, rect};
}

// Where each line goes, and what there is to press.
static void placeLines(WikiScreen* screen)
{
    const WikiDoc* doc = screen->doc;
    s32 y = MARGIN;

    screen->top = malloc(sizeof(s32) * (size_t)MAX(doc->lines, 1));
    screen->target = malloc(sizeof(WikiTarget) * (size_t)(doc->links + doc->blocks * 2 + 1));
    screen->targets = 0;

    for(s32 i = 0; i < doc->lines; i++)
    {
        const WikiLine* line = &doc->line[i];
        const bool code = line->block >= 0;

        if(code && doc->block[line->block].line == i)
        {
            s32 x = TIC80_WIDTH - MARGIN - BUTTON;
            const tic_rect copy = {x, y, BUTTON, HEAD - 2};

            if(isCart(&doc->block[line->block]))
            {
                x -= BUTTON + 2;
                addTarget(screen, WIKI_TO_RUN, line->block, (tic_rect){x, y, BUTTON, HEAD - 2});
            }

            addTarget(screen, WIKI_TO_COPY, line->block, copy);
            y += HEAD;
        }

        screen->top[i] = y;

        for(s32 s = 0; s < line->spans; s++)
        {
            const WikiSpan* span = &doc->span[line->span + s];
            const WikiTarget* last = screen->targets ? &screen->target[screen->targets - 1] : NULL;

            if(span->link >= 0 && !(last && last->kind == WIKI_TO_LINK && last->index == span->link))
                addTarget(screen, WIKI_TO_LINK, span->link, (tic_rect){MARGIN + span->x, y - 1, span->width, LINE});
        }

        y += code ? CODE : line->level ? TITLE
                       : line->spans   ? LINE
                                       : BLANK;

        if(code && (i + 1 == doc->lines || doc->line[i + 1].block != line->block))
            y += 3;
    }

    screen->height = y + MARGIN;
}

static void dropPage(WikiScreen* screen)
{
    if(!screen->doc)
        return;

    for(s32 i = 0; i < screen->doc->blocks; i++)
        free(screen->colors[i]);

    free(screen->colors);
    free(screen->top);
    free(screen->target);
    wiki_free(screen->doc);
    screen->doc = NULL;
}

static void showPage(WikiScreen* screen, s32 page)
{
    if(page == screen->page && screen->doc)
        return;

    dropPage(screen);

    const WikiMetrics metrics = {
        .width = WIDTH,
        .space = SPACE,
        .indent = INDENT,
        .code = TIC_FONT_WIDTH,
        .narrow = TIC_ALTFONT_WIDTH,
        .measure = measure,
        .data = screen,
    };

    screen->page = page;
    screen->doc = wiki_layout(screen->pages[page].text, &metrics);
    screen->colors = calloc((size_t)MAX(screen->doc->blocks, 1), sizeof *screen->colors);
    screen->copied = -1;
    placeLines(screen);

    for(s32 i = 0; i < screen->doc->blocks; i++)
    {
        const WikiBlock* block = &screen->doc->block[i];
        const tic_script* script = scriptOf(block);
        const s32 size = (s32)strlen(block->text) + 1;

        if(script && (screen->colors[i] = calloc((size_t)size, sizeof(CodeState))))
            text_syntax(script, block->text, screen->colors[i], size);
    }
}

static void moveTo(WikiScreen* screen, s32 pos)
{
    screen->scroll = (WikiScroll){.pos = CLAMP(pos, 0, MAX(0, screen->height - bodyHeight(screen)))};
    screen->focus = -1;
    screen->list.open = false;
}

// Goes to a page, at the line that has `source`, or the part called `anchor`.
static void go(WikiScreen* screen, s32 page, s32 source, const char* anchor)
{
    if(screen->doc)
    {
        if(screen->backs == WIKI_HISTORY)
            memmove(screen->back, screen->back + 1, sizeof(WikiPlace) * --screen->backs);

        screen->back[screen->backs++] = (WikiPlace){screen->page, screen->scroll.pos};
    }

    showPage(screen, page);

    const s32 line = anchor ? wiki_anchor(screen->doc, anchor) : source ? wiki_line_at(screen->doc, source)
                                                                        : 0;

    moveTo(screen, line > 0 ? screen->top[line] - MARGIN : 0);
}

static void goBack(WikiScreen* screen)
{
    if(!screen->backs)
    {
        screen->deps.leave(screen->deps.host);
        return;
    }

    const WikiPlace place = screen->back[--screen->backs];
    showPage(screen, place.page);
    moveTo(screen, place.pos);
}

static void openLink(WikiScreen* screen, const char* target)
{
    if(strstr(target, "://"))
    {
        if(screen->deps.openPage)
            screen->deps.openPage(screen->deps.host, target);

        return;
    }

    char name[WIKI_TARGET];
    const char* anchor = strchr(target, '#');
    snprintf(name, sizeof name, "%.*s", (s32)strcspn(target, "#"), target);

    const s32 page = *name ? wiki_page(screen->pages, screen->count, name) : screen->page;

    if(page >= 0)
        go(screen, page, 0, anchor ? anchor + 1 : NULL);
}

static void activate(WikiScreen* screen, const WikiTarget* target)
{
    const WikiBlock* block = &screen->doc->block[target->index];

    switch(target->kind)
    {
        case WIKI_TO_LINK:
        {
            // the page of the link goes when another comes
            char to[WIKI_TARGET];
            snprintf(to, sizeof to, "%s", screen->doc->link[target->index].target);
            openLink(screen, to);
            break;
        }

        case WIKI_TO_COPY:
            tic_sys_clipboard_set(block->text);
            screen->copied = target->index;
            screen->copiedTicks = COPIED;
            break;

        case WIKI_TO_RUN:
            screen->deps.run(screen->deps.host, scriptOf(block), block->text);
            break;
    }
}

// The next thing to press, from what is on the screen.
static void moveFocus(WikiScreen* screen, s32 step)
{
    const s32 room = bodyHeight(screen);
    s32 next = screen->focus;

    if(!screen->targets || !screen->target)
        return;

    const tic_rect* now = next >= 0 ? &screen->target[next].rect : NULL;

    if(now && now->y + now->h > screen->scroll.pos && now->y < screen->scroll.pos + room)
        next += step;
    else
    {
        next = step > 0 ? 0 : screen->targets - 1;

        while(next >= 0 && next < screen->targets &&
              (step > 0 ? screen->target[next].rect.y < screen->scroll.pos : screen->target[next].rect.y + LINE > screen->scroll.pos + room))
            next += step;
    }

    screen->focus = (next + screen->targets) % screen->targets;

    const tic_rect* rect = &screen->target[screen->focus].rect;

    if(rect->y < screen->scroll.pos)
        screen->scroll.pos = rect->y - LINE;
    else if(rect->y + rect->h > screen->scroll.pos + room)
        screen->scroll.pos = rect->y + rect->h + LINE - room;
}

static void drawButton(const WikiScreen* screen, const char* text, tic_rect rect, u8 color, bool lit)
{
    tic_api_rect(screen->tic, rect.x, rect.y, rect.w, rect.h, color);

    if(lit)
        tic_api_rectb(screen->tic, rect.x, rect.y, rect.w, rect.h, tic_color_white);

    const s32 width = measure((void*)screen, text, (s32)strlen(text));
    label(screen, text, rect.x + (rect.w - width + 1) / 2, rect.y + (rect.h - TIC_FONT_HEIGHT + 1) / 2, tic_color_white);
}

static void drawCode(const WikiScreen* screen, const WikiLine* line, s32 y)
{
    const WikiDoc* doc = screen->doc;
    const WikiBlock* block = &doc->block[line->block];
    const CodeTheme* theme = &screen->view->theme;
    const u8* palette = (const u8*)theme;
    const CodeState* colors = screen->colors[line->block];
    const s32 letter = block->narrow ? TIC_ALTFONT_WIDTH : TIC_FONT_WIDTH;

    if(!line->spans)
        return;

    const WikiSpan* span = &doc->span[line->span];
    const char* text = doc->text + span->text;
    const s32 from = line->source - block->source;

    for(s32 at = 0; at < span->size;)
    {
        s32 end = at + 1;

        while(end < span->size && (!colors || colors[from + end].syntax == colors[from + at].syntax))
            end++;

        print(screen, text + at, end - at, MARGIN + at * letter, y, colors ? palette[colors[from + at].syntax] : theme->FG, true, block->narrow);
        at = end;
    }
}

static u8 spanColor(const WikiSpan* span, bool lit)
{
    switch(span->style)
    {
        case WIKI_STRONG: return tic_color_white;
        case WIKI_CODE: return tic_color_light_green;
        case WIKI_LINK: return lit ? tic_color_yellow : tic_color_light_blue;
        case WIKI_TITLE: return tic_color_yellow;
        case WIKI_FAINT: return tic_color_grey;
        default: return tic_color_light_grey;
    }
}

static void drawPage(WikiScreen* screen, bool press)
{
    tic_mem* tic = screen->tic;
    const WikiDoc* doc = screen->doc;
    const CodeTheme* theme = &screen->view->theme;
    const s32 top = bodyTop(screen) - screen->scroll.pos;
    const tic_point start = screen->deps.mouse[tic_mouse_left].start;
    const WikiTarget* pressedOn = NULL;

    // the ground of the examples, with their buttons
    for(s32 i = 0; i < doc->blocks; i++)
    {
        const WikiBlock* block = &doc->block[i];
        const s32 y = top + screen->top[block->line] - HEAD;
        const s32 height = HEAD + block->lines * CODE + 1;

        if(y < TIC80_HEIGHT && y + height > 0)
        {
            tic_api_rect(tic, 1, y - 1, TIC80_WIDTH - 4, height + 2, theme->BG);
            tic_api_rectb(tic, 1, y - 1, TIC80_WIDTH - 4, height + 2, tic_color_dark_grey);

            char name[WIKI_LANG];
            languageOf(block, name);
            tiny(screen, name, MARGIN, y + 2, theme->COMMENT);
        }
    }

    for(s32 i = 0; i < screen->targets; i++)
    {
        const WikiTarget* target = &screen->target[i];

        if(target->kind == WIKI_TO_LINK)
            continue;

        tic_rect rect = target->rect;
        rect.y += top;

        const bool run = target->kind == WIKI_TO_RUN;
        const bool copied = !run && screen->copied == target->index;

        drawButton(screen, run ? "RUN" : copied ? "COPIED"
                                                : "COPY",
                   rect, run ? tic_color_green : copied ? tic_color_dark_green
                                                        : tic_color_grey,
                   over(screen, rect) || screen->focus == i);

        if(press && start.x >= rect.x && start.x < rect.x + rect.w && start.y >= rect.y && start.y < rect.y + rect.h)
            pressedOn = target;
    }

    for(s32 i = 0; i < doc->lines; i++)
    {
        const WikiLine* line = &doc->line[i];
        const s32 y = top + screen->top[i];

        if(y < -LINE || y >= TIC80_HEIGHT)
            continue;

        if(line->block >= 0)
        {
            drawCode(screen, line, y);
            continue;
        }

        for(s32 s = 0; s < line->spans; s++)
        {
            const WikiSpan* span = &doc->span[line->span + s];
            const s32 x = MARGIN + span->x;
            const tic_rect rect = {x - 1, y - 2, span->width + 2, LINE};
            bool lit = false;

            if(span->link >= 0)
            {
                const WikiTarget* focus = screen->focus >= 0 ? &screen->target[screen->focus] : NULL;
                lit = over(screen, rect) || (focus && focus->kind == WIKI_TO_LINK && focus->index == span->link);
                tic_api_rect(tic, x, y + TIC_FONT_HEIGHT, span->width - 1, 1, lit ? tic_color_yellow : tic_color_blue);

                if(press && start.x >= rect.x && start.x < rect.x + rect.w && start.y >= rect.y && start.y < rect.y + rect.h)
                    for(s32 t = 0; t < screen->targets; t++)
                        if(screen->target[t].kind == WIKI_TO_LINK && screen->target[t].index == span->link)
                            pressedOn = &screen->target[t];
            }

            print(screen, doc->text + span->text, span->size, x, y, spanColor(span, lit), false, false);
        }

        if(line->level && line->level <= 2)
            tic_api_rect(tic, MARGIN, y + TIC_FONT_HEIGHT + 1, WIDTH, 1, tic_color_dark_grey);
    }

    drawScroll(screen, &screen->scroll, screen->height);

    // last: the page may be another one after it
    if(pressedOn)
        activate(screen, pressedOn);
}

static void pageTick(WikiScreen* screen)
{
    const s32 room = bodyHeight(screen);
    const bool shift = tic_api_key(screen->tic, tic_key_shift);
    s32* pos = &screen->scroll.pos;

    if(keys(screen))
    {
        // held, it goes on with no wait
        if(tic_api_key(screen->tic, tic_key_up))
            *pos -= STEP / 2;
        else if(tic_api_key(screen->tic, tic_key_down))
            *pos += STEP / 2;
        else if(pressed(screen, tic_key_pageup))
            *pos -= room - LINE;
        else if(pressed(screen, tic_key_pagedown))
            *pos += room - LINE;
        else if(pressed(screen, tic_key_home))
            *pos = 0;
        else if(pressed(screen, tic_key_end))
            *pos = screen->height;
        else if(pressed(screen, tic_key_tab))
            moveFocus(screen, shift ? -1 : 1);
    }

    const bool press = scrollTick(screen, &screen->scroll, screen->height);

    tic_api_clip(screen->tic, 0, bodyTop(screen), TIC80_WIDTH, room);
    drawPage(screen, press);
    tic_api_clip(screen->tic, 0, 0, TIC80_WIDTH, TIC80_HEIGHT);

    // drawn already: these change the page
    if(keys(screen) && !screen->list.open)
    {
        if(screen->focus >= 0 && keyboard_enter(screen->tic, KEYBOARD_HOLD, KEYBOARD_PERIOD))
            activate(screen, &screen->target[screen->focus]);
        else if(pressed(screen, tic_key_backspace))
            goBack(screen);
    }
}

// --- The list ---------------------------------------------------------------------

static void addRow(WikiScreen* screen, s32 page, s32 hit, s32 height)
{
    screen->list.row[screen->list.rows++] = (WikiRow){page, hit, screen->list.height, height};
    screen->list.height += height;
}

static void fillList(WikiScreen* screen)
{
    const bool all = !screen->list.query[strspn(screen->list.query, " ")];

    screen->list.rows = 0;
    screen->list.height = 2;
    screen->list.selected = 0;
    screen->list.scroll = (WikiScroll){0};

    if(all)
    {
        for(s32 i = 0; i < screen->count; i++)
        {
            if(screen->pages[i].group)
                addRow(screen, i, -1, GROUP_ROW);

            if(i == screen->page)
                screen->list.selected = screen->list.rows;

            addRow(screen, i, i, PAGE_ROW);
        }

        screen->list.hits = 0;
        return;
    }

    screen->list.hits = wiki_search(screen->pages, screen->count, screen->list.query, screen->list.hit, WIKI_HITS);

    for(s32 i = 0; i < screen->list.hits; i++)
        addRow(screen, screen->list.hit[i].page, i, HIT_ROW);
}

static void openList(WikiScreen* screen, const char* query)
{
    snprintf(screen->list.query, sizeof screen->list.query, "%s", query);
    screen->list.open = true;
    fillList(screen);
}

static void take(WikiScreen* screen, s32 row)
{
    const WikiRow* chosen = &screen->list.row[row];

    if(chosen->hit < 0)
        return;

    go(screen, chosen->page, screen->list.hits ? screen->list.hit[chosen->hit].source : 0, NULL);
}

static void moveSelected(WikiScreen* screen, s32 step)
{
    s32 next = screen->list.selected + step;

    while(next >= 0 && next < screen->list.rows && screen->list.row[next].hit < 0)
        next += step;

    if(next < 0 || next >= screen->list.rows)
        return;

    screen->list.selected = next;

    // the name of its group too
    const WikiRow* row = &screen->list.row[next];
    const s32 top = next && row[-1].hit < 0 ? row[-1].y : row->y;
    s32* pos = &screen->list.scroll.pos;

    if(top < *pos)
        *pos = top - 2;
    else if(row->y + row->height > *pos + bodyHeight(screen))
        *pos = row->y + row->height + 2 - bodyHeight(screen);
}

static void editQuery(WikiScreen* screen)
{
    char* query = screen->list.query;
    const size_t size = strlen(query);
    const char c = keys(screen) ? keyboard_text(screen->tic) : '\0';

    if(c && (u8)c >= ' ' && (u8)c < 127)
    {
        if(size + 1 < sizeof screen->list.query)
        {
            query[size] = c;
            query[size + 1] = '\0';
            fillList(screen);
        }
    }
    else if(pressed(screen, tic_key_backspace))
    {
        if(size)
        {
            query[size - 1] = '\0';
            fillList(screen);
        }
        else
            screen->list.open = false;
    }
}

static void drawRow(const WikiScreen* screen, const WikiRow* row, s32 y, bool lit)
{
    const WikiPage* page = &screen->pages[row->page];

    if(row->hit < 0)
    {
        tiny(screen, page->group, MARGIN, y + 4, tic_color_grey);
        return;
    }

    if(lit)
        tic_api_rect(screen->tic, 0, y, TIC80_WIDTH - 3, row->height, tic_color_dark_grey);

    if(!screen->list.hits)
    {
        label(screen, page->name, MARGIN + INDENT, y + 2, row->page == screen->page ? tic_color_yellow : tic_color_white);
        return;
    }

    const WikiHit* hit = &screen->list.hit[row->hit];
    label(screen, hit->text, MARGIN, y + 2, hit->kind != WIKI_HIT_LINE ? tic_color_yellow : tic_color_white);

    const s32 width = tiny(screen, hit->kind == WIKI_HIT_PAGE ? "the whole page" : page->name, MARGIN, y + 10, tic_color_light_blue);

    if(*hit->part)
        tiny(screen, hit->part, MARGIN + width + 5, y + 10, tic_color_light_grey);
}

static void listTick(WikiScreen* screen)
{
    const s32 top = bodyTop(screen);
    s32 taken = -1;

    if(pressed(screen, tic_key_up))
        moveSelected(screen, -1);
    else if(pressed(screen, tic_key_down))
        moveSelected(screen, 1);
    else if(keys(screen) && keyboard_enter(screen->tic, KEYBOARD_HOLD, KEYBOARD_PERIOD) && screen->list.rows)
        taken = screen->list.selected;

    const bool press = scrollTick(screen, &screen->list.scroll, screen->list.height);
    const s32 start = screen->deps.mouse[tic_mouse_left].start.y - top + screen->list.scroll.pos;

    tic_api_clip(screen->tic, 0, top, TIC80_WIDTH, bodyHeight(screen));

    for(s32 i = 0; i < screen->list.rows; i++)
    {
        const WikiRow* row = &screen->list.row[i];
        const s32 y = top + row->y - screen->list.scroll.pos;

        if(y + row->height > top && y < TIC80_HEIGHT)
            drawRow(screen, row, y, screen->list.selected == i);

        if(press && row->hit >= 0 && start >= row->y && start < row->y + row->height)
            taken = i;
    }

    if(!screen->list.rows)
        label(screen, "nothing found", MARGIN, top + MARGIN, tic_color_grey);

    drawScroll(screen, &screen->list.scroll, screen->list.height);
    tic_api_clip(screen->tic, 0, 0, TIC80_WIDTH, TIC80_HEIGHT);

    if(taken >= 0)
        take(screen, taken);
}

// --- The frame --------------------------------------------------------------------

static void barTick(WikiScreen* screen)
{
    tic_mem* tic = screen->tic;
    const s32 y = screen->view->editorTop;
    const tic_rect back = {0, y, 14, BAR - 1};
    const tic_rect list = {TIC80_WIDTH - 36, y, 36, BAR - 1};
    const tic_rect title = {back.w, y, list.x - back.w, BAR - 1};
    const u8 backColor = over(screen, back) ? tic_color_yellow : tic_color_white;

    tic_api_rect(tic, 0, y, TIC80_WIDTH, BAR - 1, tic_color_dark_grey);

    for(s32 i = 0; i < 4; i++)
        tic_api_rect(tic, 4 + i, y + 4 - i, 2, 1 + i * 2, i == 3 ? tic_color_dark_grey : backColor);

    if(screen->list.open)
    {
        const char* query = screen->list.query;
        tic_api_rect(tic, title.x, y + 1, title.w - 2, BAR - 3, tic_color_black);
        s32 x = title.x + 3;

        x += *query ? label(screen, query, x, y + 2, tic_color_white) : 0;

        if(screen->ticks / 16 % 2 == 0)
            tic_api_rect(tic, x, y + 2, 1, TIC_FONT_HEIGHT, tic_color_white);

        if(!*query)
            label(screen, "type to search", x + 3, y + 2, tic_color_grey);
    }
    else
        label(screen, screen->pages[screen->page].name, title.x + 1, y + 2, over(screen, title) ? tic_color_yellow : tic_color_white);

    label(screen, screen->list.open ? "CLOSE" : "PAGES", list.x + 3, y + 2, over(screen, list) ? tic_color_yellow : tic_color_light_grey);

    if(clicked(screen, back))
    {
        if(screen->list.open)
            screen->list.open = false;
        else
            goBack(screen);
    }
    else if(clicked(screen, list) || (!screen->list.open && clicked(screen, title)))
    {
        if(screen->list.open)
            screen->list.open = false;
        else
            openList(screen, "");
    }
}

void wikiscreen_tick(WikiScreen* screen)
{
    if(!screen->view)
        return;

    wikiscreen_enter(screen);
    tic_api_cls(screen->tic, tic_color_black);

    if(screen->copiedTicks && --screen->copiedTicks == 0)
        screen->copied = -1;

    const bool typing = screen->list.open;

    // a letter opens the search with it, and is not typed again in it
    if(!screen->list.open && keys(screen) && !tic_api_key(screen->tic, tic_key_ctrl) && !tic_api_key(screen->tic, tic_key_alt))
    {
        const char text[] = {keyboard_text(screen->tic), '\0'};

        if(text[0] > ' ' && (u8)text[0] < 127)
            openList(screen, text);
    }
    else if(!screen->list.open && keys(screen))
        keyboard_text(screen->tic);

    if(typing)
        editQuery(screen);

    if(screen->list.open)
        listTick(screen);
    else
        pageTick(screen);

    barTick(screen);
    screen->ticks++;
}

void wikiscreen_enter(WikiScreen* screen)
{
    if(!screen->reference && screen->deps.reference && (screen->reference = screen->deps.reference(screen->deps.host)))
        wiki_set_reference(screen->reference);

    if(!screen->doc)
    {
        showPage(screen, 0);
        moveTo(screen, 0);
    }
}

bool wikiscreen_escape(WikiScreen* screen)
{
    const bool open = screen->list.open;
    screen->list.open = false;
    return open;
}

void wikiscreen_open(WikiScreen* screen, const char* text)
{
    char name[WIKI_TARGET];
    const char* anchor = strchr(text, '#');
    WikiHit hit;

    wikiscreen_enter(screen);
    snprintf(name, sizeof name, "%.*s", (s32)strcspn(text, "#"), text);

    const s32 page = wiki_page(screen->pages, screen->count, name);

    if(page >= 0 && anchor)
        go(screen, page, 0, anchor + 1);
    else if(wiki_lookup(screen->pages, screen->count, text, &hit))
        go(screen, hit.page, hit.source, NULL);
    else
        openList(screen, text);
}

void wikiscreen_set_view(WikiScreen* screen, const WikiView* view)
{
    screen->view = view;
}

void initWikiScreen(WikiScreen* screen, const WikiDeps* deps)
{
    *screen = (WikiScreen){.deps = *deps, .tic = deps->tic, .page = -1, .focus = -1, .copied = -1};
    screen->pages = wiki_pages(&screen->count);
    screen->list.row = calloc((size_t)MAX(2 * screen->count, WIKI_HITS), sizeof(WikiRow));
}

void freeWikiScreen(WikiScreen* screen)
{
    dropPage(screen);
    wiki_set_reference("");
    free(screen->reference);
    free(screen->list.row);
    free(screen);
}
