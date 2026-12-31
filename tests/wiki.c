// The wiki inside the program: a page laid out in lines, the search, the screen
// with a fake host, and every page of wiki/, whose links have to go somewhere.

#if defined(NDEBUG)
#undef NDEBUG
#endif

#include "api.h"
#include "core/core.h"
#include "script.h"
#include "studio/layout.h"
#include "studio/screens/wikiscreen.h"
#include "studio/system.h"
#include "tools.h"

#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --- The layout, with letters of 6 pixels -------------------------------------------

static s32 letters(void* data, const char* text, s32 size)
{
    (void)data;
    (void)text;
    return size * 6;
}

static const WikiMetrics Metrics = {.width = 120, .space = 6, .indent = 12, .code = 6, .narrow = 4, .measure = letters};

static WikiDoc* layout(const char* markdown)
{
    return wiki_layout(markdown, &Metrics);
}

// A line of a page, its words with one space between them.
static const char* lineText(const WikiDoc* doc, s32 line)
{
    static char text[256];
    text[0] = '\0';

    for(s32 i = 0; i < doc->line[line].spans; i++)
    {
        const WikiSpan* span = &doc->span[doc->line[line].span + i];
        const bool gap = i && span->x > span[-1].x + span[-1].width;

        if(gap)
            strcat(text, " ");

        strncat(text, doc->text + span->text, (size_t)span->size);
    }

    return text;
}

static void expectLines(const char* markdown, const char* const* lines)
{
    WikiDoc* doc = layout(markdown);
    s32 count = 0;

    for(; lines[count]; count++)
    {
        assert(count < doc->lines);

        if(strcmp(lineText(doc, count), lines[count]) != 0)
        {
            fprintf(stderr, "line %d is \"%s\" and not \"%s\"\n", count, lineText(doc, count), lines[count]);
            abort();
        }
    }

    assert(doc->lines == count);

    // nothing goes over the edge
    for(s32 i = 0; i < doc->spans; i++)
        assert(doc->span[i].x >= 0 && doc->span[i].x + doc->span[i].width <= Metrics.width);

    wiki_free(doc);
}

#define EXPECT(markdown, ...) expectLines(markdown, (const char* const[]){__VA_ARGS__, NULL})

static void testLayout(void)
{
    // 20 letters a line
    EXPECT("one two three four five", "one two three four", "five");
    EXPECT("one\ntwo\n\n\nthree", "one two", "", "three");
    EXPECT("abcdefghijklmnopqrstuvwxyz", "abcdefghijklmnopqrst", "uvwxyz");
    EXPECT("## A title\ntext", "A title", "", "text");
    EXPECT("- one\n- two two two two two\n\nend", "- one", "- two two two two", "two", "", "end");
    EXPECT("a **bold** `code`, *it*", "a bold code, it");
    EXPECT("**[[Home]]**. 2 * 3 * 4 \\* \\[", "Home. 2 * 3 * 4 * [");
    EXPECT("[[the text|Page]] [site](https://a.b)!", "the text site!");
    EXPECT("one<br>two", "one", "two");

    // a table with room for its columns, one with a long second column, and one
    // that has room for none
    EXPECT("| A | B |\n|---|---|\n| 1 | 2 |\n| `x\\|y` | |\nend", "A B", "1 2", "x|y", "", "end");
    EXPECT("| | |\n|---|---|\n| abc | one two three four |", "abc one two three", "four");
    EXPECT("| Name | What | Why |\n|---|---|---|\n| abcdefgh | ijklmno | pqrstuv |\n| b | c | |", "abcdefgh", "What: ijklmno", "Why: pqrstuv", "", "b",
           "What: c");

    // a block of code is as it was written; one with a long line has the small
    // letters, and one longer than that goes on under it
    WikiDoc* doc = layout("a\n\n```lua\nx = 1\n\n  y  = 2\n```\nb\n```\n0123456789012345678901234567890123456789\n```\n");
    assert(doc->blocks == 2 && doc->lines == 10);
    assert(strcmp(doc->block[0].lang, "lua") == 0 && strcmp(doc->block[0].text, "x = 1\n\n  y  = 2\n") == 0);
    assert(doc->block[0].line == 2 && doc->block[0].lines == 3 && !doc->block[0].narrow);
    assert(strcmp(lineText(doc, 4), "  y  = 2") == 0 && doc->line[4].block == 0 && doc->line[5].block == -1);
    assert(doc->block[1].narrow && doc->block[1].lines == 2 && doc->block[1].lang[0] == '\0');
    assert(strcmp(lineText(doc, 9), "0123456789") == 0);
    wiki_free(doc);

    // a fence that never ends, and a page with nothing
    wiki_free(layout("```c\nint a;"));
    doc = layout("");
    assert(doc->lines == 0);
    wiki_free(doc);

    // the links, with the parts of a page by their anchors
    doc = layout("[[Files in a cart]] [x](Clock#spending-less)\n\n## Where `it` is, now\n\nthe words of a long line");
    assert(doc->links == 2);
    assert(strcmp(doc->link[0].target, "Files in a cart") == 0 && strcmp(doc->link[1].target, "Clock#spending-less") == 0);
    assert(doc->span[0].link == 0 && doc->span[4].link == 1);

    const s32 title = wiki_anchor(doc, "where-it-is-now");
    assert(title > 0 && doc->line[title].level == 2 && wiki_anchor(doc, "nowhere") == -1);
    assert(wiki_line_at(doc, doc->line[title].source) == title);
    assert(strcmp(lineText(doc, wiki_line_at(doc, 1 << 20)), "the words of a long") == 0);
    wiki_free(doc);
}

static void testSearch(void)
{
    static const WikiPage Few[] = {
        {.name = "Home", .text = "The start. Nothing on the map of it.\n"},
        {.name = "Lua 5.5", .text = "## Print more\n\nUse `print` here.\n\n| F | |\n|---|---|\n| `print(text)` | puts **letters** |\n| `map(x y)` | [the map](x) |\n"},
        {.name = "Game menu", .text = "A menu.\n"},
    };
    const s32 count = COUNT_OF(Few);
    WikiHit hits[4];

    assert(wiki_page(Few, count, "game-menu") == 2 && wiki_page(Few, count, "GAME MENU") == 2 && wiki_page(Few, count, "lua-5.5") == 1);
    assert(wiki_page(Few, count, "game") == -1 && wiki_page(Few, count, "") == -1);

    // the function, then the part, then the line
    assert(wiki_search(Few, count, "print", hits, 4) == 3);
    assert(strcmp(hits[0].text, "print(text) - puts letters") == 0 && strcmp(hits[0].part, "Print more") == 0);
    assert(hits[1].kind == WIKI_HIT_PART && strcmp(hits[2].text, "Use print here.") == 0);

    // every word, whatever the case, and no more than there is room for
    assert(wiki_search(Few, count, "  START nothing ", hits, 4) == 1 && hits[0].page == 0);
    assert(wiki_search(Few, count, "start print", hits, 4) == 0 && wiki_search(Few, count, "   ", hits, 4) == 0);
    assert(wiki_search(Few, count, "e", hits, 2) == 2);
    assert(wiki_search(Few, count, "menu", hits, 4) == 2 && hits[0].kind == WIKI_HIT_PAGE && hits[0].page == 2);

    // a name of the code
    WikiHit hit;
    assert(wiki_lookup(Few, count, "map", &hit) && hit.page == 1 && strncmp(Few[1].text + hit.source, "| `map(", 7) == 0);
    assert(wiki_lookup(Few, count, "home", &hit) && hit.page == 0 && !wiki_lookup(Few, count, "ma", &hit) && !wiki_lookup(Few, count, "", &hit));
}

// --- The pages of the program -------------------------------------------------------

static bool hasScript(const char* name)
{
    FOREACH_LANG(script)
    if(strcmp(script->name, name) == 0)
        return true;

    return false;
}

static void testPages(void)
{
    s32 count = 0, broken = 0;
    const WikiPage* pages = wiki_pages(&count);

    assert(count > 15 && strcmp(pages[0].name, "Home") == 0);

    for(s32 i = 0; i < count; i++)
    {
        const bool reference = strcmp(pages[i].name, "Reference") == 0;
        assert(reference || strlen(pages[i].text) > 100);
        assert(wiki_page(pages, count, pages[i].name) == i);

        WikiDoc* doc = layout(pages[i].text);

        for(s32 link = 0; link < doc->links; link++)
        {
            const char* target = doc->link[link].target;
            const char* anchor = strchr(target, '#');
            char name[WIKI_TARGET];

            if(strncmp(target, "https://", 8) == 0)
                continue;

            snprintf(name, sizeof name, "%.*s", (s32)strcspn(target, "#"), target);

            const s32 page = *name ? wiki_page(pages, count, name) : i;
            bool there = page >= 0;

            // the parts of the reference come from the console
            if(there && anchor && strcmp(pages[page].name, "Reference") != 0)
            {
                WikiDoc* other = layout(pages[page].text);
                there = wiki_anchor(other, anchor + 1) >= 0;
                wiki_free(other);
            }

            if(!there)
            {
                fprintf(stderr, "wiki/%s: a link to \"%s\", which is not there\n", pages[i].name, target);
                broken++;
            }
        }

        wiki_free(doc);
    }

    assert(broken == 0);
}

// --- The screen ---------------------------------------------------------------------

static WikiScreen* Screen;
static WikiView View = {.editorTop = STUDIO_BAR_HEIGHT};
static tic_mem* Tic;
static MouseState Mouse[3];

static char Clipboard[4096];
static char Opened[128];
static char RunCode[4096];
static const tic_script* RunScript;
static s32 Leaves;

static char Typed;
static bool TypedOwned;

bool tic_sys_keyboard_text(char* text)
{
    if(!TypedOwned)
        return false;

    *text = Typed;
    Typed = '\0';
    TypedOwned = false;
    return true;
}

void tic_sys_clipboard_set(const char* text)
{
    snprintf(Clipboard, sizeof Clipboard, "%s", text);
}

bool tic_sys_clipboard_has()
{
    return false;
}

char* tic_sys_clipboard_get()
{
    return NULL;
}

void tic_sys_clipboard_free(const char* text)
{
    (void)text;
}

static void openPage(void* host, const char* url)
{
    (void)host;
    snprintf(Opened, sizeof Opened, "%s", url);
}

static void run(void* host, const tic_script* script, const char* code)
{
    (void)host;
    RunScript = script;
    snprintf(RunCode, sizeof RunCode, "%s", code);
}

static void leave(void* host)
{
    (void)host;
    Leaves++;
}

static char* reference(void* host)
{
    static const char Text[] = "## API functions\n\n| Function | |\n|---|---|\n| `spr(id x y)` | Draws a sprite. |\n\n## Fill patterns\n\nThey are ten.\n";

    (void)host;
    char* text = malloc(sizeof Text);
    memcpy(text, Text, sizeof Text);
    return text;
}

static void frame(void)
{
    wikiscreen_tick(Screen);
    tic_core_tick_start(Tic);
    tic_core_tick_io(Tic);
    tic_core_tick_end(Tic);
}

static void keyFrame(tic_key key)
{
    memset(&Tic->ram->input.keyboard, 0, sizeof Tic->ram->input.keyboard);
    Tic->ram->input.keyboard.keys[0] = key;
    frame();
    Tic->ram->input.keyboard.keys[0] = tic_key_unknown;
    frame();
}

static void type(const char* text)
{
    for(; *text; text++)
    {
        Typed = *text;
        TypedOwned = true;
        frame();
    }
}

static void point(s32 x, s32 y)
{
    Tic->ram->input.mouse.x = (u8)(x + TIC80_OFFSET_LEFT);
    Tic->ram->input.mouse.y = (u8)(y + TIC80_OFFSET_TOP);
}

static void tap(s32 x, s32 y)
{
    const tic_point at = {x, y};

    point(x, y);
    Mouse[tic_mouse_left] = (MouseState){.down = true, .start = at};
    frame();
    Mouse[tic_mouse_left] = (MouseState){.click = true, .start = at, .end = at};
    frame();
    Mouse[tic_mouse_left] = (MouseState){0};
    Tic->ram->input.mouse.x = Tic->ram->input.mouse.y = 0;
    frame();
}

// A finger from one place to another.
static void drag(s32 x, s32 from, s32 to)
{
    const tic_point start = {x, from}, end = {x, to};

    for(s32 y = from, step = to > from ? 1 : -1; y != to + step; y += step)
    {
        point(x, y);
        Mouse[tic_mouse_left] = (MouseState){.down = true, .start = start};
        frame();
    }

    Mouse[tic_mouse_left] = (MouseState){.click = true, .start = start, .end = end};
    frame();
    Mouse[tic_mouse_left] = (MouseState){0};
    frame();
}

static const char* page(void)
{
    return Screen->pages[Screen->page].name;
}

static void tapTarget(WikiTargetKind kind, s32 index)
{
    for(s32 i = 0; i < Screen->targets; i++)
        if(Screen->target[i].kind == kind && Screen->target[i].index == index)
        {
            const tic_rect* rect = &Screen->target[i].rect;
            Screen->scroll.pos = CLAMP(rect->y - 30, 0, MAX(0, Screen->height - TIC80_HEIGHT + STUDIO_BAR_HEIGHT + 11));
            frame();
            tap(rect->x + rect->w / 2, rect->y + rect->h / 2 - Screen->scroll.pos + STUDIO_BAR_HEIGHT + 11);
            return;
        }

    assert(false);
}

static void tapLink(const char* target)
{
    for(s32 i = 0; i < Screen->doc->links; i++)
        if(strcmp(Screen->doc->link[i].target, target) == 0)
        {
            tapTarget(WIKI_TO_LINK, i);
            return;
        }

    assert(false);
}

static void testScreen(void)
{
    frame();
    assert(strcmp(page(), "Home") == 0 && Screen->scroll.pos == 0);

    // by touch: a link, and back to where it was
    tapLink("vVPU");
    assert(strcmp(page(), "vVPU") == 0 && Screen->scroll.pos == 0);
    tap(5, STUDIO_BAR_HEIGHT + 4);
    assert(strcmp(page(), "Home") == 0 && Screen->scroll.pos > 0 && Leaves == 0);

    // with nowhere to go back to, out of it
    tap(5, STUDIO_BAR_HEIGHT + 4);
    assert(Leaves == 1);

    // a finger moves the page, and presses nothing where it ends
    wikiscreen_open(Screen, "Home");
    const s32 backs = Screen->backs;

    for(s32 x = 20; x < TIC80_WIDTH; x += 40)
    {
        Screen->scroll.pos = 0;
        drag(x, 100, 40);
        assert(Screen->scroll.pos == 60 && strcmp(page(), "Home") == 0 && Screen->backs == backs);
    }

    drag(20, 40, 130);
    assert(Screen->scroll.pos == 0);

    // by the keys
    keyFrame(tic_key_end);
    assert(Screen->scroll.pos > 0 && Screen->focus == -1);
    keyFrame(tic_key_home);
    keyFrame(tic_key_tab);
    assert(Screen->scroll.pos == 0 && Screen->focus == 0);
    keyFrame(tic_key_return);
    assert(strncmp(Opened, "https://", 8) == 0 && strcmp(page(), "Home") == 0);

    // the list has every page, and a tap opens one
    tap(TIC80_WIDTH - 10, STUDIO_BAR_HEIGHT + 4);
    assert(Screen->list.open && Screen->list.rows > Screen->count);
    tap(40, STUDIO_BAR_HEIGHT + 11 + Screen->list.row[1].y + 4);
    assert(!Screen->list.open && Screen->page == 1);
    keyFrame(tic_key_backspace);
    assert(strcmp(page(), "Home") == 0);

    // a letter opens the search: the function is first
    type("spr");
    assert(Screen->list.open && strcmp(Screen->list.query, "spr") == 0 && Screen->list.hits > 1);
    keyFrame(tic_key_return);
    assert(!Screen->list.open && strcmp(page(), "Reference") == 0);

    // where the letters come from the keys, one press is one letter
    keyFrame(tic_key_q);
    assert(Screen->list.open && strcmp(Screen->list.query, "q") == 0);
    assert(wikiscreen_escape(Screen));

    type("zzzz");
    assert(Screen->list.open && Screen->list.rows == 0);
    keyFrame(tic_key_return);
    assert(Screen->list.open && wikiscreen_escape(Screen) && !Screen->list.open && !wikiscreen_escape(Screen));

    // from the console and from the code
    wikiscreen_open(Screen, "game menu");
    assert(strcmp(page(), "Game menu") == 0);
    wikiscreen_open(Screen, "reference#fill-patterns");
    assert(strcmp(page(), "Reference") == 0);
    wikiscreen_open(Screen, "batches of vectors");
    assert(Screen->list.open && Screen->list.hits);

    // the first example of the vVPU, copied and running; a piece of code only
    // goes to the clipboard
    wikiscreen_open(Screen, "vvpu");
    assert(strcmp(page(), "vVPU") == 0 && Screen->doc->blocks > 1);
    tapTarget(WIKI_TO_COPY, 0);
    assert(strstr(Clipboard, "function TIC()") && !RunScript);
    tapTarget(WIKI_TO_RUN, 0);
    assert(RunScript && strcmp(RunScript->name, "lua55") == 0 && strcmp(RunCode, Clipboard) == 0);

    for(s32 i = 0; i < Screen->targets; i++)
        assert(Screen->target[i].kind != WIKI_TO_RUN || strstr(Screen->doc->block[Screen->target[i].index].text, "script:"));

    // every page is drawn from its top to its end
    for(s32 i = 0; i < Screen->count; i++)
    {
        wikiscreen_open(Screen, Screen->pages[i].name);
        assert(Screen->page == i);
        frame();
        keyFrame(tic_key_end);
        frame();
    }

    // more places than it keeps
    for(s32 i = 0; i < WIKI_HISTORY * 2; i++)
        wikiscreen_open(Screen, i % 2 ? "Home" : "Clock");

    assert(Screen->backs == WIKI_HISTORY);

    // the keys are the menu's while it is open
    View.frame.captured = true;
    const s32 now = Screen->page;
    keyFrame(tic_key_backspace);
    assert(Screen->page == now);
    View.frame.captured = false;
}

int main(void)
{
    testLayout();
    testSearch();
    testPages();

    Tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);

    const WikiDeps deps = {.tic = Tic, .mouse = Mouse, .openPage = openPage, .run = run, .leave = leave, .reference = reference};

    Screen = calloc(1, sizeof *Screen);
    initWikiScreen(Screen, &deps);
    wikiscreen_set_view(Screen, &View);

    // the examples are in Lua 5.5, which a build may not have
    if(hasScript("lua55"))
        testScreen();

    freeWikiScreen(Screen);
    tic_core_close(Tic);

    printf("wiki: ok\n");
    return 0;
}
