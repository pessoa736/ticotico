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

#include "console.h"
#include "studio/ccompile.h"
#include "studio/keyboard.h"
#include "studio/mouse.h"
#include "studio/ui.h"
#include "start.h"
#include "tools.h"
#include "tilesheet.h"
#include "studio/embed.h"
#include "studio/fs.h"
#include "studio/net.h"
#include "studio/paths.h"
#if !defined(__EMSCRIPTEN__)
#include "studio/account.h"
#endif
#include "ext/png.h"
#include "ext/json.h"
#include "studio/helptext.h"
#include "studio/wiki.h"
#include "studio/typecheck.h"
#include "studio/typeckfiles.h"
#include "studio/cartdir.h"
#include "zip.h"
#include "retro_endianness.h"
#include "runtime_versions.h"
#include "script.h"
#include "fontmap.h"

#if defined(TIC80_PRO)
#include "studio/project.h"
#else
#include "cart.h"
#endif

#include <ctype.h>
#include <string.h>
#include <time.h>

#if !defined(__TIC_MACOSX__)
#include <malloc.h>
#endif

#include <sys/stat.h>

#if defined(__TIC_WINDOWS__)
// msvc keeps chmod in io.h; sys/stat.h has the mode macros alone
#include <io.h>
#endif

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

#define CONSOLE_CURSOR_COLOR        tic_color_red
#define CONSOLE_INPUT_COLOR         tic_color_white
#define CONSOLE_BACK_TEXT_COLOR     tic_color_grey
#define CONSOLE_FRONT_TEXT_COLOR    tic_color_light_grey
#define CONSOLE_ERROR_TEXT_COLOR    tic_color_red
#define CONSOLE_LINK_TEXT_COLOR     tic_color_light_blue
#define CONSOLE_CURSOR_BLINK_PERIOD TIC80_FRAMERATE
#define CONSOLE_CURSOR_DELAY        (TIC80_FRAMERATE / 2)
// The pairing's link opens where the platform has a browser; the code copies
// everywhere. The notice of a newer version is only for these too: the others
// are updated some other way, and a page is as new as its site.
#if defined(__TIC_WINDOWS__) || defined(__TIC_LINUX__) || defined(__TIC_MACOSX__) || defined(__TIC_ANDROID__)
#define CAN_OPEN_URL 1
#else
#define CAN_OPEN_URL 0
#endif
#define CONSOLE_BUFFER_WIDTH   (STUDIO_TEXT_BUFFER_WIDTH)
#define CONSOLE_BUFFER_HEIGHT  (STUDIO_TEXT_BUFFER_HEIGHT)
#define CONSOLE_BUFFER_SCREENS 64
#define CONSOLE_BUFFER_SCREEN  (CONSOLE_BUFFER_WIDTH * CONSOLE_BUFFER_HEIGHT)
#define CONSOLE_BUFFER_SIZE    (CONSOLE_BUFFER_SCREEN * CONSOLE_BUFFER_SCREENS)
// Tab-complete options outgrow one screen; the hint wraps in the console.
#define CONSOLE_OPTIONS_SIZE 4096
#define CONSOLE_BUFFER_ROWS  (CONSOLE_BUFFER_SIZE / CONSOLE_BUFFER_WIDTH)
#define CONSOLE_ERROR_UNSET  (-CONSOLE_BUFFER_SIZE - 1)

// With it, a cell's color is behind the symbol and not the symbol's.
#define CONSOLE_CELL_FILLED 0x10
#define DEFAULT_CHMOD       0755
// Slot 0 draws the ─ glyph, while a cell of 0 is the empty one: the console
// keeps the line under a byte no slot uses.
#define CONSOLE_CELL_LINE 0xFF

// clang-format off
#define IMPORT_CMD_LIST(macro)  \
    macro(binary)               \
    macro(tiles)                \
    macro(sprites)              \
    macro(map)                  \
    macro(code)                 \
    macro(screen)
// clang-format on

// clang-format off
#define IMPORT_KEYS_LIST(macro) \
    macro(bank)                 \
    macro(x)                    \
    macro(y)                    \
    macro(w)                    \
    macro(h)                    \
    macro(vbank)                \
    macro(bpp)
// clang-format on

#if defined(TIC80_PRO)
#define ALONE_KEY(macro) macro(alone)
#else
#define ALONE_KEY(macro)
#endif

// clang-format off
#define EXPORT_KEYS_LIST(macro) \
    macro(bank)                 \
    macro(vbank)                \
    macro(id)                   \
    ALONE_KEY(macro)
// clang-format on

static const char* WelcomeText =
    "Ticotico is a fantasy computer for making, playing and sharing tiny games, based on TIC-80.\n\n"
    "It has built-in tools for development: code, sprites, maps, sound editors and the command line, "
    "which is enough to create a mini retro game.\n"
    "In the end, you will get a cartridge file, which can be stored and played on the website.\n\n"
    "Also, the game can be packed into a player that works on all popular platforms and distributed as you wish.\n"
    "To make a retro-style game, the whole creation process takes place under some technical limitations: "
    "240x136 pixels display, 16 color palette, 256 8x8 color sprites, 4 channel sound, etc.";

static const struct SpecRow
{
    const char* section;
    const char* info;
} SpecText1[] =
    {
        {"DISPLAY", "240x136 pixels, 16 colors palette."},
        {"INPUT", "4 gamepads with 8 buttons / mouse / keyboard."},
        {"SPRITES", "256 8x8 tiles and 256 8x8 sprites."},
        {"MAP", "240x136 cells, 1920x1088 pixels."},
        {"SOUND", "4 channels with configurable waveforms."},
        {"CODE", "64KB of $LANG_NAMES$, in one file or several."},
        {"VPU", "64KB of vectors, moved and drawn thousands at a time."},
        {"CLOCK", "Free, or 3.58 MHz for the code and 10.7 MHz for the VPU with a \"clock: 3.58\" line."},
};

static const struct HotkeysRowGeneral
{
    const char* section;
    const char* info;
} HotkeysTextGeneral[] =
    {
        {"CTRL+R/ENTER", "Run current project."},
        {"CTRL+S", "Save cart."},
        {"CTRL+X/C/V", "Cut/copy/paste in the editors."},
        {"CTRL+Z/Y", "Undo/redo changes in the editors."},
        {"F6", "Toggle CRT filter."},
        {"F7", "Assign cover image while in game."},
        {"F8", "Take a screenshot."},
        {"F9", "Start/stop GIF video recording."},
        {"F10", "Focus the menu bar, or show the clock and memory in use while in game."},
        {"F11/ALT+ENTER", "Fullscreen/window mode."},
        {
            "CTRL+Q",
            "Quit the application.",
        },
};

static const struct HotkeysRowNavigation
{
    const char* section;
    const char* info;
} HotkeysTextNavigation[] =
    {
        {"ESC", "Switch console/editor or open menu while in game."},
        {"ESC+F1", "Switch to code editor while in game."},
        {"ALT+~", "Show console."},
        {"ALT+1/F1", "Show code editor."},
        {"ALT+2/F2", "Show sprite editor."},
        {"ALT+3/F3", "Show map editor."},
        {"ALT+4/F4", "Show sfx editor."},
        {"ALT+5/F5", "Show music editor."},
        {"ALT+6", "Show the card of the cart's files."},
#if defined(TIC_BUILD_WITH_GIT)
        {"ALT+7", "Show the git screen."},
#endif
        {
            "CTRL+PGUP/PGDOWN",
            "Switch to previous/next editor mode.",
        },
};

static const struct HotkeysRowCodeEditor
{
    const char* section;
    const char* info;
} HotkeysTextCodeEditor[] =
    {
        {"CTRL+F", "Find."},
        {"CTRL+H", "Find and replace. TAB changes the field, UP/DOWN go through the matches, ENTER replaces one and SHIFT+ENTER all. With lines selected, only in them."},
        {"CTRL+G", "Go to line."},
        {"ALT+D/CTRL+CLICK", "Go to where the name under the caret is made, in any file of the cart. ALT+D again goes back."},
        {"CTRL+P/N", "Move to previous/next line."},
        {"ALT/CTRL+LEFT", "Move to previous word."},
        {"ALT/CTRL+RIGHT", "Move to next word."},
        {"ALT/CTRL+BACKSPACE", "Delete previous word."},
        {"ALT/CTRL+DELETE", "Delete next word."},
        {"CTRL+K", "Delete end of line."},
        {"CTRL+D", "Duplicate current line."},
        {"CTRL+J", "Newline."},
        {"CTRL+A", "Select all."},
        {"CTRL+F1", "Insert or remove a bookmark line."},
        {"F1", "Move to next bookmark line."},
        {"SHIFT+F1", "Move to previous bookmark line."},
        {"CTRL+B", "Show bookmark list."},
        {"CTRL+O", "Show code outline and navigate functions."},
        {"CTRL+TAB", "Indent line."},
        {"CTRL+SHIFT+TAB", "Unindent line."},
        {"CTRL+/", "Comment/Uncomment line."},
        {"ALT+H", "Open the wiki at the name under the caret."},
        {"ALT+C", "Open the character map."},
        {"CTRL+SPACE", "Open the box of names under the caret. UP/DOWN choose, TAB/ENTER take, ESC closes. EDITOR > SUGGEST turns it off."},
        {
            "UTF-8",
            "The editor and console show one glyph per character. print() takes UTF-8 in every language; ALT+C inserts the character.",
        },
        {"RIGHT CLICK", "Drag."},
        {"SCROLL WHEEL", "Vertical scrolling."},
        {"SHIFT+SCROLL WHEEL", "Horizontal scrolling."},
        {
            "CTRL+L",
            "Center screen on cursor.",
        },
};

static const struct HotkeysRowSpriteEditor
{
    const char* section;
    const char* info;
} HotkeysTextSpriteEditor[] =
    {
        {"TAB", "Switch tiles/sprites."},
        {"CTRL+SHIFT+LEFT/RIGHT", "Switch sheet page."},
        {"CTRL+ARROWS", "Move the cursor by the canvas size."},
        {"LEFT/RIGHT", "Move the cursor; at the page edge it crosses to the next/previous page (2bpp/1bpp)."},
        {"HOME/END", "Move the cursor to the page's left/right edge."},
        {"PAGEUP/PAGEDOWN", "Move the cursor to the page's top/bottom."},
        {"CTRL+RIGHT CLICK", "Pick the color under the pointer (brush tool)."},
        {"CTRL+C/X/V", "Copy, cut or paste the selection; the right-click color stays empty."},
        {"[]", "Choose previous/next palette color."},
        {"-/=", "Change brush size."},
        {"SCROLL", "Change the canvas size (8x8, 16x16, 32x32, 64x64)."},
        {"1", "Select brush."},
        {"2", "Select color picker."},
        {"3", "Select selection tool."},
        {"4", "Select filling tool."},
        {"5", "Flip horizontally."},
        {"6", "Flip vertically."},
        {"7", "Rotate."},
        {
            "8/DELETE",
            "Erase.",
        },
        {
            "H",
            "Toggle horizontal symmetry.",
        },
        {
            "V",
            "Toggle vertical symmetry.",
        },
        {"P", "Play the selected sprite and the next ones as an animation."},
        {", .", "Fewer/more frames in the animation; with SHIFT, faster/slower."},
};

static const struct HotkeysRowMapEditor
{
    const char* section;
    const char* info;
} HotkeysTextMapEditor[] =
    {
        {"SHIFT", "Show tilesheet."},
        {"CTRL+CLICK", "Replace all identical tiles (when the Fill tool [4] is selected)."},
        {"`", "Show/hide grid."},
        {"TAB/SCROLL", "Switch to full world map."},
        {"1", "Select draw."},
        {"2", "Select drag map."},
        {"3", "Select selection tool."},
        {
            "4",
            "Select filling tool.",
        },
};

static const struct HotkeysRowSFXEditor
{
    const char* section;
    const char* info;
} HotkeysTextSFXEditor[] =
    {
        {"SPACE", "Play last played note."},
        {"Z,X,C,V,B,N,M", "Play notes corresponding to one octave (bottom row of QWERTY layout)."},
        {
            "S,D,G,H,J",
            "Play notes corresponding to sharps and flats (home row of QWERTY layout).",
        },
};

static const struct HotkeysRowMusicEditor
{
    const char* section;
    const char* info;
} HotkeysTextMusicEditor[] =
    {
        {"SHIFT+ENTER", "Play pattern from cursor position in the music editor."},
        {"ENTER", "Play frame."},
        {"SPACE", "Play track."},
        {"SHIFT+SPACE", "Reset track."},
        {"CTRL+F", "Follow."},
        {"Z,X,C,V,B,N,M", "Play notes corresponding to one octave (bottom row of QWERTY layout) in tracker mode."},
        {"S,D,G,H,J", "Play notes corresponding to sharps and flats (home row of QWERTY layout) in tracker mode."},
        {"A", "Insert note break (or 'stop')."},
        {"DELETE", "Delete selection / selected row."},
        {"BACKSPACE", "Delete the row above."},
        {"INSERT", "Insert rows below."},
        {"CTRL+F1", "Decrease notes by Semitone."},
        {"CTRL+F2", "Increase notes by Semitone."},
        {"CTRL+F3", "Decrease octaves."},
        {"CTRL+F4", "Increase octaves."},
        {"CTRL+RIGHT", "Jump forward one frame."},
        {"CTRL+LEFT", "Jump backward one frame."},
        {"TAB", "Go to next channel."},
        {"SHIFT+TAB", "Go to previous channel."},
        {"+", "Next pattern."},
        {"-", "Previous pattern."},
        {"CTRL+UP", "Next instrument."},
        {"CTRL+DOWN", "Previous instrument."},
        {
            "F5",
            "Switch piano/tracker mode.",
        },
};

static const char* TermsText =
    "## Terms of Use\n"
    "- All cartridges posted on the " TIC_WEBSITE " website are the property of their authors.\n"
    "- Do not redistribute the cartridge without permission, directly from the author.\n"
    "- By uploading cartridges to the site, you grant Nesbox the right to freely use and distribute them. "
    "All other rights by default remain with the author.\n"
    "- Do not post material that violates copyright, obscenity or any other laws.\n"
    "- Nesbox reserves the right to remove or filter any material without prior notice.\n\n"
    "## Privacy Policy\n"
    "We store only the user's email and password in encrypted form and will not transfer any personal "
    "information to third parties without explicit permission.";

static const char* LicenseText =
    "## MIT License\n"
    "\n"
    "Copyright (c) 2017-" TIC_VERSION_YEAR " Vadim Grigoruk @nesbox // grigoruk@gmail.com\n"
    "\n"
    "Permission is hereby granted, free of charge, to any person obtaining a copy "
    "of this software and associated documentation files (the 'Software'), to deal "
    "in the Software without restriction, including without limitation the rights "
    "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell "
    "copies of the Software, and to permit persons to whom the Software is "
    "furnished to do so, subject to the following conditions: "
    "The above copyright notice and this permission notice shall be included in all "
    "copies or substantial portions of the Software.\n"
    "\n"
    "THE SOFTWARE IS PROVIDED 'AS IS', WITHOUT WARRANTY OF ANY KIND, EXPRESS OR "
    "IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, "
    "FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE "
    "AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER "
    "LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, "
    "OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE "
    "SOFTWARE."
#if defined(TIC_BUILD_WITH_GIT)
    "\n\n"
    "## libgit2\n"
    "\n"
    "The git screen uses libgit2, Copyright (C) the libgit2 contributors, under "
    "the GNU GPL version 2 with a linking exception: a program linked to it keeps "
    "its own license. Its source is at https://github.com/libgit2/libgit2, and the "
    "whole text in THIRD_PARTY_LICENSES.md."
#endif
#if defined(TIC_BUILD_WITH_RHAI)
    "\n\n"
    "## Rhai\n"
    "\n"
    "The rhai language is Rhai, by the Rhai contributors, under the MIT license or "
    "Apache-2.0. It uses smartstring, Copyright Bodil Stokke, under the Mozilla Public "
    "License 2.0, whose source is at https://github.com/bodil/smartstring. The rest is "
    "in THIRD_PARTY_LICENSES.md."
#endif
    ;

static const struct StartupOption
{
    const char* name;
    const char* help;
} StartupOptions[] =
    {
#define CMD_PARAMS_DEF(name, ctype, type, post, help) {#name post, help},
        CMD_PARAMS_LIST(CMD_PARAMS_DEF)
#undef CMD_PARAMS_DEF
};

struct CommandDesc
{
    char* command;

    struct Param
    {
        char* key;
        char* val;
    }* params;

    s32 count;

    char* src;
};

static const char* PngExt = PNG_EXT;

#if defined(__EMSCRIPTEN__) || (defined(__ANDROID__) && defined(BUILD_SOKOL))
#define CAN_ADDGET_FILE 1
#endif

// You must free the result if result is non-NULL. TODO: find a better place for this function?
char* str_replace(const char* orig, char* rep, char* with)
{
    char* result;    // the return string
    const char* ins; // the next insert point
    char* tmp;       // varies
    s32 len_rep;     // length of rep (the string to remove)
    s32 len_with;    // length of with (the string to replace rep with)
    s32 len_front;   // distance between rep and end of last rep
    s32 count;       // number of replacements

    // sanity checks and initialization
    if(!orig || !rep)
        return NULL;
    len_rep = (s32)(strlen(rep));
    if(len_rep == 0)
        return NULL; // empty rep causes infinite loop during count
    if(!with)
        with = "";
    len_with = (s32)(strlen(with));

    // count the number of replacements needed
    ins = orig;
    for(count = 0; (tmp = strstr(ins, rep)); ++count)
    {
        ins = tmp + len_rep;
    }

    tmp = result = malloc(strlen(orig) + (len_with - len_rep) * count + 1);

    if(!result)
        return NULL;

    // first time through the loop, all the variable are set correctly
    // from here on,
    //    tmp points to the end of the result string
    //    ins points to the next occurrence of rep in orig
    //    orig points to the remainder of orig after "end of rep"
    while(count--)
    {
        ins = strstr(orig, rep);
        len_front = (s32)(ins - orig);
        tmp = strncpy(tmp, orig, len_front) + len_front;
        tmp = strcpy(tmp, with) + len_with;
        orig += len_front + len_rep; // move to next "end of rep"
    }
    strcpy(tmp, orig);
    return result;
}

static char* replaceHelpTokens(const char* text)
{
    char langnames[TICNAME_MAX] = {0};
    char langextensions[TICNAME_MAX] = {0};
    char langnamesspaced[TICNAME_MAX] = {0};

    for(const tic_script** it = tic_scripts(); *it; ++it)
    {
        bool isLast = *(it + 1) == NULL;
        bool isSecondToLast = *(it + 2) == NULL;

        strcat(langnames, (*it)->name);
        if(!isLast)
            strcat(langnames, isSecondToLast ? " or " : ", ");

        // Lua 5.3 and 5.5 have the same one
        char extension[TICNAME_MAX];
        snprintf(extension, sizeof extension, "%s ", (*it)->fileExtension);

        if(!strstr(langextensions, extension))
            strcat(langextensions, extension);

        strcat(langnamesspaced, (*it)->name);
        if(!isLast)
            strcat(langnamesspaced, " ");
    }

    char* replaced1 = str_replace(text, "$LANG_NAMES$", langnames);
    char* replaced2 = str_replace(replaced1, "$LANG_EXTENSIONS$", langextensions);
    char* replaced3 = str_replace(replaced2, "$LANG_NAMES_SPACED$", langnamesspaced);
    char* replaced4 = str_replace(replaced3, "$FILL_PATTERNS$", "`help fill`");
    free(replaced3);
    free(replaced2);
    free(replaced1);
    return replaced4;
}

static void scrollBuffer(char* buffer)
{
    memmove(buffer, buffer + CONSOLE_BUFFER_WIDTH, CONSOLE_BUFFER_SIZE - CONSOLE_BUFFER_WIDTH);
    memset(buffer + CONSOLE_BUFFER_SIZE - CONSOLE_BUFFER_WIDTH, 0, CONSOLE_BUFFER_WIDTH);
}

static void scrollErrorLinks(Console* console)
{
    for(s32 i = 0; i < console->errors.count;)
    {
        ConsoleErrorLink* link = &console->errors.items[i];
        const bool capturing = console->errors.capture.line && i == console->errors.capture.index;

        // The captured link's size is not final yet and its block may still be
        // unset; shift it, but leave the drop to the end of the print.
        if(link->block != CONSOLE_ERROR_UNSET)
            link->block -= CONSOLE_BUFFER_WIDTH;

        if(!capturing && link->block + link->size <= 0)
        {
            if(console->errors.capture.line && console->errors.capture.index > i)
                console->errors.capture.index--;

            memmove(link, link + 1, sizeof(ConsoleErrorLink) * (console->errors.count - i - 1));
            console->errors.count--;
        }
        else
            i++;
    }

    console->errors.hover = -1;
}

static void scrollConsole(Console* console)
{
    while(console->cursor.pos.y >= CONSOLE_BUFFER_HEIGHT * CONSOLE_BUFFER_SCREENS)
    {
        scrollBuffer(console->text);
        scrollBuffer((char*)console->color);
        scrollErrorLinks(console);
        console->release.block -= CONSOLE_BUFFER_WIDTH;

        console->cursor.pos.y--;
    }

    size_t inputLines = (console->cursor.pos.x + console->input.pos) / CONSOLE_BUFFER_WIDTH;
    s32 minScroll = (s32)(console->cursor.pos.y + inputLines - CONSOLE_BUFFER_HEIGHT + 1);
    if(console->scroll.pos < minScroll)
        console->scroll.pos = minScroll;
}

static void setSymbol(Console* console, char sym, u8 color, s32 offset)
{
    console->text[offset] = sym;
    console->color[offset] = color;
}

static s32 cursorOffset(Console* console)
{
    return console->cursor.pos.x + console->cursor.pos.y * CONSOLE_BUFFER_WIDTH;
}

static tic_point cursorPos(Console* console)
{
    s32 offset = (s32)(cursorOffset(console) + console->input.pos);
    return (tic_point){
        offset % CONSOLE_BUFFER_WIDTH,
        offset / CONSOLE_BUFFER_WIDTH};
}

// Where the next symbol lands: the input's cursor while it is being typed,
// the output's own head otherwise.
static s32 printOffset(Console* console)
{
    return cursorOffset(console) + (s32)console->input.pos;
}

static s32 printColumn(Console* console)
{
    return printOffset(console) % CONSOLE_BUFFER_WIDTH;
}

static void nextLine(Console* console)
{
    console->cursor.pos.x = 0;
    console->cursor.pos.y++;
}

// The wrap cells are the blanks and the bar; a collection slot is a glyph,
// so the cell byte alone cannot classify it.
static bool iswrap(char sym, u32 codepoint)
{
    if(sym == ' ')
        return true;

    return codepoint == '\n' || sym == '|';
}

// The glyph slot of a code point: ASCII stays itself, a mapped character its
// slot, an unknown one '?', slot 0 (─) CONSOLE_CELL_LINE. Returns the
// character's byte length and its code point.
static s32 consoleCell(const char* text, char* symbol, u32* codepoint)
{
    u32 code = 0;
    const s32 length = tic_font_utf8_next(text, 4, &code);

    if(code == '\n')
        *symbol = '\n';
    else if(code < 0x20 || code == 0x7F || code == 0xFE0E || code == 0xFE0F)
        *symbol = ' ';
    else if(code < 0x80)
        *symbol = (char)code;
    else
    {
        const u8 slot = tic_font_slot(code);
        *symbol = slot == TIC_FONT_SLOT_NONE ? '?' : (char)(slot ? slot : CONSOLE_CELL_LINE);
    }

    *codepoint = code;
    return length;
}

static void consolePrintOffset(Console* console, const char* text, u8 color, s32 wrapLineOffset)
{
#ifndef BAREMETALPI
    printf("%s", text);
#endif

    console->cursor.pos = cursorPos(console);

    // A run as wide as the line or wider cannot fit on a fresh one either: let
    // the line's edge wrap it, keeping its pieces together.
    bool inRun = false;
    bool longRun = false;

    for(const char* ptr = text; *ptr;)
    {
        char symbol = 0;
        u32 codepoint = 0;
        const s32 length = consoleCell(ptr, &symbol, &codepoint);

        scrollConsole(console);

        if(codepoint == '\n')
        {
            nextLine(console);
            inRun = false;
        }
        else
        {
            if(iswrap(symbol, codepoint))
                inRun = false;
            else
            {
                if(!inRun)
                {
                    const char* cur = ptr;
                    s32 run = 0;

                    while(*cur)
                    {
                        char cell = 0;
                        u32 code = 0;
                        const s32 cellLength = consoleCell(cur, &cell, &code);

                        if(iswrap(cell, code))
                            break;

                        run++;
                        cur += cellLength;
                    }

                    longRun = run >= CONSOLE_BUFFER_WIDTH;
                    inRun = true;
                }

                if(!longRun)
                {
                    const char* cur = ptr;
                    s32 len = CONSOLE_BUFFER_WIDTH;

                    while(*cur && len > 0)
                    {
                        char cell = 0;
                        u32 code = 0;
                        const s32 cellLength = consoleCell(cur, &cell, &code);

                        if(iswrap(cell, code))
                            break;

                        len--;
                        cur += cellLength;
                    }

                    if(len > 0 && len <= console->cursor.pos.x)
                    {
                        nextLine(console);
                        console->cursor.pos.x = wrapLineOffset;

                        // The wrap may pass the buffer's last row: scroll before
                        // the symbol lands, or it is written out of bounds.
                        scrollConsole(console);
                    }
                }
            }

            s32 offset = cursorOffset(console);

            if(console->errors.capture.line && console->errors.capture.index >= 0)
            {
                ConsoleErrorLink* link = &console->errors.items[console->errors.capture.index];

                if(link->block == CONSOLE_ERROR_UNSET)
                    link->block = offset;
            }

            setSymbol(console, symbol, iswrap(symbol, codepoint) ? tic_color_dark_grey : color, offset);

            console->cursor.pos.x++;

            if(console->cursor.pos.x >= CONSOLE_BUFFER_WIDTH)
            {
                nextLine(console);
                console->cursor.pos.x = wrapLineOffset;
            }
        }

        ptr += length;
    }

    console->input.text = console->text + cursorOffset(console);
    console->input.pos = 0;
}

static void consolePrint(Console* console, const char* text, u8 color)
{
    consolePrintOffset(console, text, color, 0);
}

static void printBack(Console* console, const char* text)
{
    consolePrint(console, text, CONSOLE_BACK_TEXT_COLOR);
}

static void printFront(Console* console, const char* text)
{
    consolePrint(console, text, CONSOLE_FRONT_TEXT_COLOR);
}

#if !defined(TIC80_PRO)
// The PRO build points at the text editor it already has instead of a link.
static void printLink(Console* console, const char* text)
{
    consolePrint(console, text, CONSOLE_LINK_TEXT_COLOR);
}
#endif

static void printError(Console* console, const char* text)
{
    console->failed = true;
    consolePrint(console, text, CONSOLE_ERROR_TEXT_COLOR);
}

static void printLine(Console* console)
{
    consolePrint(console, "\n", 0);
}

// Ends the current line only if it has something on it: an async flow may
// already have ended it, and a second newline is a blank one.
static void printNewLine(Console* console)
{
    if(printColumn(console))
        printLine(console);
}

static void clearSelection(Console* console)
{
    ZEROMEM(console->select);
}

static void commandDoneLine(Console* console, bool newLine)
{
    console->progressLine = -1;
    console->fsPending = false;

    if(console->counting)
    {
        console->counting = false;
        console->commands.current++;
    }

    if(!console->args.cli)
    {
        if(newLine)
            printLine(console);

        char dir[TICNAME_MAX];
        tic_fs_dir(console->fs, dir);
        snprintf(console->promptDir, sizeof console->promptDir, "%s", dir);

        if(strlen(dir))
            printBack(console, dir);

        printFront(console, ">");
    }

    console->active = true;

    clearSelection(console);

    FREE(console->desc->src);
    FREE(console->desc->command);
    FREE(console->desc->params);

    memset(console->desc, 0, sizeof(CommandDesc));
}

static void commandDone(Console* console)
{
    commandDoneLine(console, true);
}

// One filesystem operation per command: the next command waits for its answer.
static void fsBegin(Console* console)
{
    console->fsPending = true;
}

// A login in progress holds the next command until the pairing answers.
static bool commandPending(const Console* console)
{
#if !defined(__EMSCRIPTEN__)
    return console->loginPending;
#else
    (void)console;
    return false;
#endif
}

// The one result renderer: a session that ended points at signing in.
static void printFsError(Console* console, fs_result result)
{
    printError(console, "\n");

    if(result.code == FS_SESSION)
#if defined(__EMSCRIPTEN__)
        printError(console, "sign in on tic80.com");
#else
        printError(console, "the session ended, please sign in");
#endif
    else
        printError(console, result.message ? result.message : "the operation failed");

    printLine(console);
}

static void printFsUsage(Console* console, const fs_usage* usage)
{
    if(usage && usage->has_usage)
    {
        char used[32], limit[32];
        char line[96];
        snprintf(line, sizeof line, "\n%d/%d carts, %s/%s", usage->count, usage->max_count,
                 tic_fs_size_text(usage->bytes, used, sizeof used),
                 tic_fs_size_text(usage->max_bytes, limit, sizeof limit));
        printBack(console, line);
    }
}

// The console reports what it wants and the host serves it after the tick; what
// runs when the answer comes is the flow that asked, picking itself up.
static void askStart(Console* console, ConsoleAskKind kind, void (*onAnswer)(Console*, const ConsoleAnswer*))
{
    console->ask = (ConsoleAsk){.kind = kind};
    console->onAnswer = onAnswer;
}

// What a move the console asked for ends with: the command's own tail.
static void onMoved(Console* console, const ConsoleAnswer* answer)
{
    (void)answer;
    commandDone(console);
}

// The cart the console just loaded, made or section-replaced: the host takes
// its name — or is told it has none — and refreshes what it keeps about it.
static void askCart(Console* console, const char* name, bool clear, void (*onAnswer)(Console*, const ConsoleAnswer*))
{
    console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_CART_LOADED, .name = name, .clear = clear};
    console->onAnswer = onAnswer;
}

// The console's cells are glyph slots; print takes the character a slot draws.
static inline void drawChar(tic_mem* tic, char symbol, s32 x, s32 y, u8 color, bool alt)
{
    char text[8] = {0};
    const u32 codepoint = (u8)symbol == CONSOLE_CELL_LINE
                              ? 0x2500
                              : tic_font_codepoint((u8)symbol);

    if(codepoint)
        tic_font_utf8_encode(codepoint, text);
    else
        text[0] = '?';

    tic_api_print(tic, text, x, y, color, true, 1, alt);
}

static void drawCursor(Console* console)
{
    if(!console->active)
        return;

    tic_point pos = cursorPos(console);
    pos.x *= STUDIO_TEXT_WIDTH;
    pos.y -= console->scroll.pos;
    pos.y *= STUDIO_TEXT_HEIGHT;

    u8 symbol = console->input.text[console->input.pos];

    // The end of the input is the empty cell, not a glyph.
    if(!symbol)
        symbol = ' ';

    bool inverse = console->cursor.delay || console->tickCounter % CONSOLE_CURSOR_BLINK_PERIOD < CONSOLE_CURSOR_BLINK_PERIOD / 2;

    if(inverse)
        tic_api_rect(console->tic, pos.x - 1, pos.y - 1, TIC_FONT_WIDTH + 1, TIC_FONT_HEIGHT + 1, CONSOLE_CURSOR_COLOR);

    drawChar(console->tic, symbol, pos.x, pos.y, inverse ? TIC_COLOR_BG : CONSOLE_INPUT_COLOR, false);
}

static void drawConsoleText(Console* console)
{
    tic_mem* tic = console->tic;
    const char* ptr = console->text + console->scroll.pos * CONSOLE_BUFFER_WIDTH;
    const u8* colorPointer = console->color + console->scroll.pos * CONSOLE_BUFFER_WIDTH;

    const char* end = ptr + CONSOLE_BUFFER_SCREEN;
    tic_point pos = {0};

    struct
    {
        const char* start;
        const char* end;
    } select =
        {
            console->select.start,
            console->select.end};

    if(select.start > select.end)
        SWAP(select.start, select.end, const char*);

    const ConsoleErrorLink* hovered = console->errors.hover >= 0
                                          ? &console->errors.items[console->errors.hover]
                                          : NULL;

    while(ptr < end)
    {
        const char* current = ptr++;
        char symbol = *current;
        const u8 cell = *colorPointer++;
        const bool filled = cell & CONSOLE_CELL_FILLED;
        const u8 color = cell & (CONSOLE_CELL_FILLED - 1);
        bool hasSymbol = symbol && symbol != ' ';
        bool drawSelection = ptr > select.start && ptr <= select.end;
        s32 offset = (s32)(current - console->text);
        bool inverted = hovered && offset >= hovered->block && offset < hovered->block + hovered->size;
        bool inverse = drawSelection || inverted || filled;
        s32 x = pos.x * STUDIO_TEXT_WIDTH;
        s32 y = pos.y * STUDIO_TEXT_HEIGHT;

        if(drawSelection)
            tic_api_rect(tic, x, y - 1, STUDIO_TEXT_WIDTH, STUDIO_TEXT_HEIGHT, hasSymbol ? color : CONSOLE_INPUT_COLOR);
        else if(inverted)
            tic_api_rect(tic, x, y - 1, STUDIO_TEXT_WIDTH, STUDIO_TEXT_HEIGHT, CONSOLE_ERROR_TEXT_COLOR);
        else if(filled)
            tic_api_rect(tic, x, y - 1, STUDIO_TEXT_WIDTH, STUDIO_TEXT_HEIGHT, color);

        if(hasSymbol)
            drawChar(console->tic, symbol, x, y, inverse ? TIC_COLOR_BG : color, false);

        if(++pos.x == CONSOLE_BUFFER_WIDTH)
        {
            pos.y++;
            pos.x = 0;
        }
    }
}

static void processConsoleHome(Console* console)
{
    console->input.pos = 0;
}

static void processConsoleEnd(Console* console)
{
    console->input.pos = strlen(console->input.text);
}

static s32 getInputOffset(Console* console)
{
    return (s32)((console->input.text - console->text) + console->input.pos);
}

static void deleteText(Console* console, s32 start, s32 end)
{
    s32 offset = (s32)(console->input.text - console->text);
    s32 size = CONSOLE_BUFFER_SIZE - offset - end;
    memmove(console->input.text + start, console->input.text + end, size);

    u8* color = console->color + offset;
    memmove(color + start, color + end, size);
}

static void processConsoleDel(Console* console)
{
    deleteText(console, (s32)(console->input.pos), (s32)(console->input.pos + 1));
}

static void processConsoleBackspace(Console* console)
{
    if(console->input.pos > 0)
    {
        console->input.pos--;

        processConsoleDel(console);
    }
}

static void onHelpCommand(Console* console);

static void onExitCommand(Console* console)
{
    askStart(console, CONSOLE_ASK_EXIT, onMoved);
}

static void onEditCommand(Console* console)
{
    askStart(console, CONSOLE_ASK_CODE, onMoved);
}

static char* getDemoCartPath(char* path, const tic_script* script)
{
    strcpy(path, TIC_LOCAL_VERSION "default_");

    if(script && script->name)
        strcat(path, script->name);

    strcat(path, ".tic");

    return path;
}

static void* getDemoCart(Console* console, const tic_script* script, s32* size)
{
    char path[1024];
    getDemoCartPath(path, script);

    {
        void* data = tic_fs_loadroot(console->fs, path, size);

        if(data && *size)
            return data;
    }

    u8* data = calloc(1, TIC_CART_SAVE_SIZE);

    if(data)
    {
        *size = tic_tool_unzip(data, TIC_CART_SAVE_SIZE, script->demo.data, script->demo.size);

        if(*size)
            tic_fs_saveroot(console->fs, path, data, *size, false);
    }

    return data;
}

static void onDemoLoaded(Console* console, const ConsoleAnswer* answer)
{
    printBack(console, "\ncart ");
    printFront(console, answer->name);
    printBack(console, " loaded!\n");

    commandDone(console);
}

static void onLoadDemoCommandConfirmed(Console* console, const void* data)
{
    const tic_script* script = data;

    void* cart = NULL;
    s32 size = 0;

    char path[1024];
    getDemoCartPath(path, script);
    const char* name = tic_tool_cart_name(path);

    cart = getDemoCart(console, script, &size);
    tic_cart_load(&console->tic->cart, cart, size);
    tic_api_reset(console->tic);
    free(cart);

    askCart(console, name, false, onDemoLoaded);
}

static void printCartLoaded(Console* console, const char* name)
{
    printBack(console, "\ncart ");
    printFront(console, name);
    printBack(console, " loaded!\nuse ");
    printFront(console, "RUN");
    printBack(console, " command to run it\n");

    if(tic_fs_is_old_cart(name) && fs_exists(tic_fs_path(console->fs, name)))
    {
        printBack(console, "a .tic: ");
        printFront(console, "CONVERT");
        printBack(console, " makes a .tico of it\n");
    }
}

static void onLoaded(Console* console, const ConsoleAnswer* answer)
{
    printCartLoaded(console, answer->name);

    // The host gives the cart its name: the load is over here, not where it
    // asked.
    commandDone(console);
}

static void printSectionLoaded(Console* console, const char* section)
{
    printBack(console, "\n");
    printFront(console, section);
    printBack(console, " loaded!\n");
}

static void onSectionLoaded(Console* console, const ConsoleAnswer* answer)
{
    (void)answer;
    commandDone(console);
}

static void onCartLoaded(Console* console, const char* name, const char* section)
{
    tic_api_reset(console->tic);

    // Replacing one section keeps the cart's name; a whole cart takes one.
    if(section)
    {
        printSectionLoaded(console, section);
        askCart(console, NULL, false, onSectionLoaded);
    }
    else
        askCart(console, name, false, onLoaded);
}

static inline tic_cartridge* newCart()
{
    return malloc(sizeof(tic_cartridge));
}

static void onProjectConfirmed(Console* console, const void* data);

typedef struct
{
    Console* console;
    char name[TICNAME_MAX];    // the cart name the console derived
    char param[TICNAME_MAX];   // the name as typed
    char section[TICNAME_MAX]; // the section to replace, empty for a whole cart
    bool retried;              // the second name was tried after the derived one
} LoadCartData;

static void onLoadDone(const char* name, const u8* bytes, s32 size, fs_result result, void* data)
{
    LoadCartData* load = data;
    Console* console = load->console;
    const char* section = *load->section ? load->section : NULL;

    if(result.code != FS_OK)
    {
        // A typed PNG/project extension gets its own try, as before one call.
        if(!load->retried && strcmp(load->param, load->name) != 0 &&
           (tic_tool_has_ext(load->param, PngExt) || tic_tool_is_project(load->param)))
        {
            load->retried = true;
            tic_fs_load(console->fs, load->param, onLoadDone, load);
            return;
        }

        // A name typed bare is a .tico, or else the .tic of the same name.
        if(!load->retried && result.code == FS_NOT_FOUND && strcmp(load->param, load->name) != 0)
        {
            load->retried = true;
            snprintf(load->name, sizeof load->name, "%.*s" OLD_CART_EXT,
                     (s32)(sizeof load->name - sizeof OLD_CART_EXT), load->param);
            tic_fs_load(console->fs, load->name, onLoadDone, load);
            return;
        }

        // A folder with a cart in it opens whole: a section is one file there.
        if(result.code == FS_NOT_FOUND && !section && cartdir_is(tic_fs_path(console->fs, load->param)))
        {
            snprintf(console->loadedName, sizeof console->loadedName, "%s", load->param);
            free(load);
            onProjectConfirmed(console, NULL);
            return;
        }

        printFsError(console, result);
        commandDone(console);
        free(load);
        return;
    }

    tic_cartridge* cart = newCart();

    if(cart)
    {
        bool loaded = false;

        if(tic_tool_has_ext(name, PngExt))
        {
            tic_cartridge* png = loadPngCart((png_buffer){(u8*)bytes, size});

            if(png)
            {
                memcpy(cart, png, sizeof(tic_cartridge));
                free(png);
                loaded = true;
            }
            else
            {
                printError(console, "\npng cart loading error");
                printLine(console);
            }
        }
#if defined(TIC80_PRO)
        else if(tic_tool_is_project(name))
        {
            loaded = tic_project_load(name, (const char*)bytes, size, cart);

            if(!loaded)
            {
                printError(console, "\nproject loading error");
                printLine(console);
            }
        }
#else
        else if(tic_tool_is_project(name))
        {
            printError(console, "\nproject loading error");
            printFront(console, "\nThis version only supports binary .png, .tico or .tic cartridges.");
            printLine(console);
            printFront(console, "\nTIC-80 ");
            consolePrint(console, "PRO", tic_color_light_blue);
            printFront(console, " is needed for text files.");
            printLine(console);
            printFront(console, "\nLearn more:\n");
            printLink(console, "https://tic80.com/pro");
        }
#endif
        else
        {
            tic_cart_load(cart, bytes, size);
            loaded = true;
        }

        if(loaded)
        {
            // The ask outlives the answer: the name is the console's own now.
            snprintf(console->loadedName, sizeof console->loadedName, "%s", name);

            tic_tool_load_section(console->tic, cart, section);
            onCartLoaded(console, console->loadedName, section);
        }

        free(cart);

        if(!loaded)
            commandDone(console);
    }
    else
    {
        printFsError(console, result);
        commandDone(console);
    }

    free(load);
}

static bool printUsage(Console* console, const char* command);

static void onLoadCommandConfirmed(Console* console, const void* data)
{
    (void)data;

    if(console->desc->count > 0)
    {
        const char* param = console->desc->params->key;
        const char* name = tic_tool_cart_name(param);
        const char* section = console->desc->count > 1 ? console->desc->params[1].key : NULL;

        if(section)
        {
            static const char* Sections[] =
                {
                    "code",
#define SECTION_DEF(name, ...) #name,
                    TIC_SYNC_LIST(SECTION_DEF)
#undef SECTION_DEF
                };

            bool found = false;
            for(const char **it = Sections, **end = it + COUNT_OF(Sections); it != end; ++it)
                if(strcmp(*it, section) == 0)
                {
                    found = true;
                    break;
                }

            if(!found)
            {
                printError(console, "\nunknown section: ");
                printError(console, section);
                printLine(console);
                printUsage(console, console->desc->command);
                commandDone(console);
                return;
            }
        }

        {
            LoadCartData* load = calloc(1, sizeof(LoadCartData));

            if(!load)
            {
                printError(console, "\nout of memory");
                printLine(console);
                commandDone(console);
                return;
            }

            load->console = console;
            strcpy(load->name, name);
            strcpy(load->param, param);
            if(section)
                strcpy(load->section, section);

            // The config is app storage, not a mount's file.
            if(strcmp(name, CONFIG_TIC_PATH) == 0)
            {
                s32 size = 0;
                void* bytes = tic_fs_loadroot(console->fs, name, &size);

                if(bytes) SCOPE(free(bytes))
                    {
                        tic_cartridge* cart = newCart();

                        SCOPE(free(cart))
                        {
                            snprintf(console->loadedName, sizeof console->loadedName, "%s", name);
                            tic_cart_load(cart, bytes, size);
                            tic_tool_load_section(console->tic, cart, section);
                            onCartLoaded(console, console->loadedName, section);
                        }
                    }
                else
                {
                    printError(console, "\nfile not found");
                    printLine(console);
                    commandDone(console);
                }

                free(load);
                return;
            }

            // One command, one outstanding load: nothing starts until it answers.
            fsBegin(console);
            tic_fs_load(console->fs, name, onLoadDone, load);
        }

        return;
    }

    console->failed = true;
    printUsage(console, console->desc->command);
    commandDone(console);
}

typedef void (*ConsoleConfirmCallback)(Console* console, const void* data);

// The dialog belongs to the host; the console only says which of its flows a
// "yes" continues, and picks that flow up from the answer.
static void onConfirmed(Console* console, const ConsoleAnswer* answer)
{
    if(answer->yes)
        console->confirm.yes(console, console->confirm.data);
    else
        commandDone(console);
}

static void confirmCommand(Console* console, const char** text, s32 rows, ConsoleConfirmCallback callback, const void* data)
{
    if(console->args.cli)
    {
        for(s32 i = 0; i < rows; i++)
        {
            printError(console, text[i]);
            printLine(console);
        }

        commandDone(console);
    }
    else
    {
        console->confirm.yes = callback;
        console->confirm.data = data;

        askStart(console, CONSOLE_ASK_CONFIRM, onConfirmed);
        console->ask.rows = text;
        console->ask.rowsCount = rows;
    }
}

static const char* LoadWarningRows[] =
    {
        "WARNING!",
        "You have unsaved changes",
        "Do you really want to load cart?",
};

static void onLoadDemoCommand(Console* console, const tic_script* script)
{
    if(console->view->cartChanged)
    {
        confirmCommand(console, LoadWarningRows, COUNT_OF(LoadWarningRows), onLoadDemoCommandConfirmed, script);
    }
    else
    {
        onLoadDemoCommandConfirmed(console, script);
    }
}

static void onLoadCommand(Console* console)
{
    if(console->view->cartChanged)
    {
        confirmCommand(console, LoadWarningRows, COUNT_OF(LoadWarningRows), onLoadCommandConfirmed, NULL);
    }
    else
    {
        onLoadCommandConfirmed(console, NULL);
    }
}

bool console_new_cart(Console* console, const tic_script* script)
{
    s32 size = 0;
    u8* data = getDemoCart(console, script, &size);

    if(data)
    {
        tic_cart_load(&console->tic->cart, data, size);
        tic_core_add_clock_line(console->tic->cart.code.data, sizeof console->tic->cart.code.data, script);
        tic_api_reset(console->tic);

        free(data);
    }

    return data;
}

static void loadDemo(Console* console, const tic_script* script)
{
    console_new_cart(console, script);
    askCart(console, NULL, true, NULL);
}

static void onNewCommandConfirmed(Console* console, const void* data)
{
    (void)data;
    bool done = false;

    s32 count = 0;
    FOREACH_LANG(_)
    {
        (void)_;
        count++;
    }

    if(count == 0)
    {
        printError(console, "\nerror: not found any language.");
    }
    else if(count == 1)
    {
        loadDemo(console, tic_get_script(console->tic));
        done = true;
    }
    else if(console->desc->count)
    {
        const char* param = console->desc->params->key;

        FOREACH_LANG(ln)
        {
            if(strcmp(param, ln->name) == 0)
            {
                // This fork starts a Lua cart on Lua 5.5: its demo carries the
                // "-- lua: 5.5" line, and deleting that line goes back to 5.3.
                const tic_script* script = ln;

                if(strcmp(ln->name, "lua") == 0)
                {
                    FOREACH_LANG(version)
                    if(strcmp(version->name, "lua55") == 0)
                        script = version;
                }

                loadDemo(console, script);
                done = true;
            }
        }

        if(!done)
        {
            printError(console, "\nunknown parameter: ");
            printError(console, param);
            commandDone(console);
            return;
        }
    }
    else
    {
        printError(console, "\nerror: choose a language for the new cart.");
        printUsage(console, console->desc->command);
    }

    if(done)
    {
        printBack(console, "\nnew cart has been created");

        // it runs, as it comes with its module, and would go on running that
        const tic_cartridge* cart = &console->tic->cart;
        const CLanguage language = ccompile_language(cart, tic_get_script(console->tic));

        if(language != CLanguage_None && !ccompile_available(language))
        {
            printError(console, "\nwarning: changes to its code won't show here. ");
            printError(console, ccompile_needs(language));
        }
    }
    else
        printError(console, "\ncart not created");

    commandDone(console);
}

static void onNewCommand(Console* console)
{
    if(console->view->cartChanged)
    {
        static const char* Rows[] =
            {
                "WARNING!",
                "You have unsaved changes",
                "Do you really want to create new cart?",
            };

        confirmCommand(console, Rows, COUNT_OF(Rows), onNewCommandConfirmed, NULL);
    }
    else
    {
        onNewCommandConfirmed(console, NULL);
    }
}

static void insertInputText(Console* console, const char* text)
{
    s32 size = (s32)(strlen(text));
    s32 offset = getInputOffset(console);
    s32 room = CONSOLE_BUFFER_SIZE - offset;

    if(room > 0)
    {
        char* pos = console->text + offset;
        u8* color = console->color + offset;
        s32 len = (s32)(strlen(pos));

        // The moved tail and its terminator must stay inside the buffer.
        if(size + len < room)
        {
            memmove(pos + size, pos, len);
            memmove(color + size, color, len);

            memcpy(pos, text, size);
            memset(color, CONSOLE_INPUT_COLOR, size);

            console->input.pos += size;
        }
    }

    clearSelection(console);
}

typedef struct
{
    Console* console;
    char* incompleteWord; // Original word that's being completed.
    char* options;        // Options to show to the user.
    char* commonPrefix;   // Common prefix of all options.
} TabCompleteData;

static void addTabCompleteOption(TabCompleteData* data, const char* option)
{
    if(strstr(option, data->incompleteWord) == option)
    {
        // Possibly reduce the common prefix of all possible options.
        if(strlen(data->options) == 0)
        {
            // This is the first option to be added. Initialize the prefix.
            strncpy(data->commonPrefix, option, CONSOLE_OPTIONS_SIZE);
            // strncpy does not null-terminate if the source string is too long so
            // null terminate in the end just to be sure
            data->commonPrefix[CONSOLE_OPTIONS_SIZE - 1] = 0;
        }
        else
        {
            // Only leave the longest common prefix.
            char* tmpCommonPrefix = data->commonPrefix;
            char* tmpOption = (char*)option;

            while(*tmpCommonPrefix && *tmpOption && *tmpCommonPrefix == *tmpOption)
            {
                tmpCommonPrefix++;
                tmpOption++;
            }

            *tmpCommonPrefix = 0;
        }

        // The option matches the incomplete word, add it to the list.
        // the last parameter of strcat is the maximum number of characters to be
        // copied, and it adds a null terminator in the end. data->options having
        // capacity CONSOLE_OPTIONS_SIZE, we can append CONSOLE_OPTIONS_SIZE -
        // strlen(data->options) - 1 characters to its end at most
        strncat(data->options, option, CONSOLE_OPTIONS_SIZE - strlen(data->options) - 1);
        strncat(data->options, " ", CONSOLE_OPTIONS_SIZE - strlen(data->options) - 1);
    }
}

// Used to show tab-complete options, for example.
static void provideHint(Console* console, const char* hint)
{
    const s32 length = (s32)strlen(console->input.text);
    char* input = malloc(length + 1);
    memcpy(input, console->input.text, length + 1);

    printLine(console);
    printBack(console, hint);
    commandDone(console);
    insertInputText(console, input);

    free(input);
}

static void finishTabComplete(const TabCompleteData* data)
{
    bool anyOptions = strlen(data->options) > 0;
    if(anyOptions)
    {
        // Adding one at the right because all options end with a space.
        bool justOneOptionLeft = strlen(data->options) == strlen(data->commonPrefix) + 1;

        if(strlen(data->commonPrefix) == strlen(data->incompleteWord) && !justOneOptionLeft)
        {
            provideHint(data->console, data->options);
        }
        processConsoleEnd(data->console);
        insertInputText(data->console, data->commonPrefix + strlen(data->incompleteWord));

        if(justOneOptionLeft)
        {
            insertInputText(data->console, " ");
        }
    }

    free(data->options);
    free(data->commonPrefix);
}

static void tabCompleteLanguages(TabCompleteData* data)
{
    FOREACH_LANG(ln)
    {
        addTabCompleteOption(data, ln->name);
    }

    finishTabComplete(data);
}

static void tabCompleteExport(TabCompleteData* data)
{
#define EXPORT_CMD_DEF(name, label) addTabCompleteOption(data, #name);
    EXPORT_CMD_LIST(EXPORT_CMD_DEF)
#undef EXPORT_CMD_DEF
    finishTabComplete(data);
}

static void tabCompleteImport(TabCompleteData* data)
{
#define IMPORT_CMD_DEF(name) addTabCompleteOption(data, #name);
    IMPORT_CMD_LIST(IMPORT_CMD_DEF)
#undef IMPORT_CMD_DEF
    finishTabComplete(data);
}

static bool addFileAndDirToTabComplete(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)dir;
    (void)hash;
    (void)id;
    (void)title;
    addTabCompleteOption(data, name);

    return true;
}

static bool addFilenameToTabComplete(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)hash;
    (void)id;
    (void)title;
    if(!dir)
        addTabCompleteOption(data, name);

    return true;
}

static bool addDirToTabComplete(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)hash;
    (void)id;
    (void)title;
    if(dir)
        addTabCompleteOption(data, name);

    return true;
}

static void finishTabCompleteAndFreeData(void* data)
{
    finishTabComplete((const TabCompleteData*)data);
    free(data);
}

static void tabCompleteFiles(TabCompleteData* data)
{
    tic_fs_enum(data->console->fs, addFilenameToTabComplete, finishTabCompleteAndFreeData, MOVE(*data));
}

static bool addOldCartToTabComplete(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)hash;
    (void)id;
    (void)title;
    if(!dir && tic_fs_is_old_cart(name))
        addTabCompleteOption(data, name);

    return true;
}

static void tabCompleteConvert(TabCompleteData* data)
{
    addTabCompleteOption(data, "all");
    tic_fs_enum(data->console->fs, addOldCartToTabComplete, finishTabCompleteAndFreeData, MOVE(*data));
}

static void tabCompleteDirs(TabCompleteData* data)
{
    tic_fs_enum(data->console->fs, addDirToTabComplete, finishTabCompleteAndFreeData, MOVE(*data));
}

static void tabCompleteFilesAndDirs(TabCompleteData* data)
{
    tic_fs_enum(data->console->fs, addFileAndDirToTabComplete, finishTabCompleteAndFreeData, MOVE(*data));
}

static void tabCompleteConfig(TabCompleteData* data)
{
    addTabCompleteOption(data, "reset");
    addTabCompleteOption(data, "default");
    finishTabComplete(data);
}

typedef struct
{
    const char* name;
    bool dir;
} FileItem;

typedef struct
{
    Console* console;
    FileItem* items;
    s32 count;
} PrintFileNameData;

static bool printFilename(const fs_item* item, void* ctx)
{
    PrintFileNameData* data = ctx;

    data->items = realloc(data->items, (data->count + 1) * sizeof *data->items);
    data->items[data->count++] = (FileItem){strdup(item->name), item->dir};

    return true;
}

static s32 casecmp(const char* str1, const char* str2)
{
    while(*str1 && *str2)
    {
        if(tolower((u8)*str1) != tolower((u8)*str2))
            break;

        ++str1;
        ++str2;
    }

    return (s32)((u8)tolower((u8)(*str1)) - (u8)tolower((u8)(*str2)));
}

static inline int itemcmp(const void* a, const void* b)
{
    const FileItem* item1 = a;
    const FileItem* item2 = b;

    if(item1->dir != item2->dir)
        return item1->dir ? -1 : 1;

    return casecmp(item1->name, item2->name);
}

static void onDirDone(const fs_usage* usage, fs_result result, void* ctx)
{
    PrintFileNameData* data = ctx;
    Console* console = data->console;

    if(result.code != FS_OK)
    {
        printFsError(console, result);
        free(ctx);
        commandDone(console);
        return;
    }

    qsort(data->items, data->count, sizeof *data->items, itemcmp);

    for(const FileItem *item = data->items, *end = item + data->count; item < end; item++)
    {
        printLine(console);

        if(item->dir)
        {
            printBack(console, "[");
            printBack(console, item->name);
            printBack(console, "]");
        }
        else
            printFront(console, item->name);

        free((void*)item->name);
    }

    // The demo writes the working directory's files directly: only a local folder takes it.
    if(data->count == 0 && fs_isdir(tic_fs_path(console->fs, "")))
    {
        printBack(console, "\n\nuse ");
        printFront(console, "DEMO");
        printBack(console, " command to install demo carts");
    }

    free(data->items);

    printFsUsage(console, usage);

    printLine(console);
    commandDone(console);

    free(ctx);
}

typedef struct
{
    Console* console;
    char* name;
    bool absolute;
} ChangeDirData;

static void onChangeDirectoryDone(const fs_item* item, fs_result result, void* data)
{
    ChangeDirData* changeDirData = data;
    Console* console = changeDirData->console;

    if(result.code != FS_OK)
        printFsError(console, result);
    else if(!item->dir)
        printError(console, "\nnot a folder");
    else
    {
        // An absolute name enters a mount: the cwd is the root, then the name.
        if(changeDirData->absolute)
            tic_fs_homedir(console->fs);

        tic_fs_changedir(console->fs, changeDirData->name);
    }

    free(changeDirData->name);
    free(changeDirData);

    commandDone(console);
}

static void onChangeDirectory(Console* console)
{
    if(console->desc->count)
    {
        const char* param = console->desc->params->key;

        if(strcmp(param, "/") == 0)
        {
            tic_fs_homedir(console->fs);
        }
        else if(strcmp(param, "..") == 0)
        {
            tic_fs_dirback(console->fs);
        }
        else
        {
            ChangeDirData* data = malloc(sizeof(ChangeDirData));

            if(!data)
            {
                printError(console, "\nout of memory");
                printLine(console);
                commandDone(console);
                return;
            }

            bool absolute = param[0] == '/';
            const char* name = absolute ? param + 1 : param;

            *data = (ChangeDirData){console, strdup(name), absolute};
            fsBegin(console);

            // The stat sees the absolute spelling: the mount name is root-level.
            tic_fs_stat(console->fs, absolute ? param : name, onChangeDirectoryDone, data);
            return;
        }
    }
    else
    {
        tic_fs_homedir(console->fs);
    }

    commandDone(console);
}

typedef struct
{
    Console* console;
    char name[TICNAME_MAX];
} MakeDirData;

static void onMakeDirectoryDone(fs_result result, void* data)
{
    MakeDirData* mkdir = data;
    Console* console = mkdir->console;

    if(result.code == FS_OK)
    {
        char msg[TICNAME_MAX + sizeof "\ncreated [] folder :)"];
        sprintf(msg, "\ncreated [%s] folder :)", mkdir->name);
        printBack(console, msg);
    }
    else
        printFsError(console, result);

    free(mkdir);
    commandDone(console);
}

static void onMakeDirectory(Console* console)
{
    if(console->desc->count)
    {
        MakeDirData* data = malloc(sizeof(MakeDirData));

        if(!data)
        {
            printError(console, "\nout of memory");
            printLine(console);
            commandDone(console);
            return;
        }

        *data = (MakeDirData){.console = console};
        snprintf(data->name, sizeof data->name, "%s", console->desc->params->key);

        fsBegin(console);
        tic_fs_mkdir(console->fs, data->name, onMakeDirectoryDone, data);
        return;
    }

    printError(console, "\ninvalid dir name");
    commandDone(console);
}

static void onDirCommand(Console* console)
{
    printLine(console);

    PrintFileNameData data = {.console = console};
    fsBegin(console);
    tic_fs_list(console->fs, "", printFilename, onDirDone, MOVE(data));
}

static void onFolderDone(fs_result result, void* data)
{
    Console* console = data;

    if(result.code != FS_OK)
        printFsError(console, result);

    commandDone(console);
}

static void onFolderCommand(Console* console)
{

    printBack(console, "\nStorage path:\n");
    printFront(console, tic_fs_pathroot(console->fs, ""));

    fsBegin(console);
    tic_fs_openfolder(console->fs, "", onFolderDone, console);
}

static void onClsCommand(Console* console)
{
    memset(console->text, 0, CONSOLE_BUFFER_SIZE);
    memset(console->color, TIC_COLOR_BG, CONSOLE_BUFFER_SIZE);

    console_clear_errors(console);

    ZEROMEM(console->scroll);
    ZEROMEM(console->cursor);
    ZEROMEM(console->input);

    printf("\r");

    commandDoneLine(console, false);
}

static void onInstallDemosCommand(Console* console)
{
    tic_fs* fs = console->fs;
    u8* data = malloc(TIC_CART_SAVE_SIZE);

    SCOPE(free(data))
    {
        printBack(console, "\nadded carts:\n\n");

        FOREACH_LANG(ln)
        {
            for(const struct tic_demo* demo = ln->demos; demo && demo->data; demo++)
            {
                fs_write(tic_fs_path(fs, demo->name), data, tic_tool_unzip(data, TIC_CART_SAVE_SIZE, demo->data, demo->size));
                printFront(console, demo->name);
                printLine(console);
            }
        }

        static const char* Bunny = "bunny";

        tic_fs_makedir(fs, Bunny);
        tic_fs_changedir(fs, Bunny);

        FOREACH_LANG(ln)
        {
            // having a Mark is not mandatory
            if(ln->mark.data != NULL)
            {
                fs_write(tic_fs_path(fs, ln->mark.name), data, tic_tool_unzip(data, TIC_CART_SAVE_SIZE, ln->mark.data, ln->mark.size));
                printFront(console, Bunny);
                printFront(console, "/");
                printFront(console, ln->mark.name);
                printLine(console);
            }
        }

        tic_fs_dirback(fs);
    }

    commandDone(console);
}

// Text on a color, on what is left of the line.
static void printFilled(Console* console, const char* text, u8 color)
{
#ifndef BAREMETALPI
    printf("%s", text);
#endif

    for(; *text && console->cursor.pos.x < CONSOLE_BUFFER_WIDTH; text++, console->cursor.pos.x++)
        setSymbol(console, *text, color | CONSOLE_CELL_FILLED, cursorOffset(console));

    if(console->cursor.pos.x == CONSOLE_BUFFER_WIDTH)
        nextLine(console);

    scrollConsole(console);
}

static void printNewsRow(Console* console, const HelpNewsRow* row)
{
    enum
    {
        Indent = STRLEN(" NEW ") + 1
    };

    printLine(console);
    printFilled(console, row->fix ? " FIX " : " NEW ", row->fix ? tic_color_light_green : tic_color_orange);

    char text[TICNAME_MAX];
    snprintf(text, sizeof text, " %s\n", row->title);
    consolePrint(console, text, tic_color_white);

    snprintf(text, sizeof text, "%*s%s", Indent, "", row->text);
    consolePrintOffset(console, text, CONSOLE_FRONT_TEXT_COLOR, Indent);
}

static void onNewsCommand(Console* console)
{
    const bool all = console->desc->count && strcmp(console->desc->params->key, "all") == 0;

    if(console->desc->count && !all)
    {
        printError(console, "\nunknown parameter:\n");
        printError(console, console->desc->params->key);
        commandDone(console);
        return;
    }

    for(const HelpNewsRow* row = HelpNews; row < HelpNews + HelpNewsCount; row++)
    {
        if(row->first)
        {
            if(row != HelpNews && !all)
                break;

            char title[CONSOLE_BUFFER_WIDTH + 1];
            char line[CONSOLE_BUFFER_WIDTH + 1];

            snprintf(title, sizeof title, " new in " TIC_NAME " %s", row->version ? row->version : TIC_VERSION_DATE);
            snprintf(line, sizeof line, "%-*s", CONSOLE_BUFFER_WIDTH, title);

            // a blank line between two versions
            if(row != HelpNews)
                printLine(console);

            printLine(console);
            printFilled(console, line, tic_color_red);
            console->input.text = console->text + cursorOffset(console);
        }

        printNewsRow(console, row);
    }

    commandDone(console);
}

static void tabCompleteNews(TabCompleteData* data)
{
    addTabCompleteOption(data, "all");
    finishTabComplete(data);
}

static void onGameMenuCommand(Console* console)
{
    askStart(console, CONSOLE_ASK_MENU, onMoved);
}

#if defined(BUILD_SURF)
static void onSurfCommand(Console* console)
{
    // The browser takes the console's place; nothing of the command is left to
    // finish, which is why this one ends where it is asked.
    askStart(console, CONSOLE_ASK_SURF, NULL);
}
#endif

#if defined(TIC_BUILD_WITH_GIT)
// What the git command does, and how many words follow each.
static const struct
{
    const char* name;
    s32 least;
    s32 most;
} GitVerbs[] =
    {
        {"branch", 0, INT32_MAX},
        {"clone", 1, 1},
        {"commit", 1, INT32_MAX},
        {"merge", 1, 1},
        {"pull", 0, 0},
        {"push", 0, 0},
        {"switch", 1, 1},
};

static void onGitCommandConfirmed(Console* console, const void* data)
{
    askStart(console, CONSOLE_ASK_GIT, onMoved);
    console->ask.name = data;
}

static void onGitCommand(Console* console)
{
    // what follows the command, as it was typed: a message has spaces, and an
    // address may have a "="
    char* text = console->desc->src + strcspn(console->desc->src, " ");
    text += strspn(text, " ");

    // TAB leaves one after the word it completes
    for(size_t size = strlen(text); size && text[size - 1] == ' ';)
        text[--size] = '\0';

    const char* verb = console->desc->count ? console->desc->params->key : "";
    const s32 words = console->desc->count - 1;
    bool ok = !*verb;

    for(s32 i = 0; i < COUNT_OF(GitVerbs); i++)
        if(strcmp(verb, GitVerbs[i].name) == 0)
            ok = words >= GitVerbs[i].least && words <= GitVerbs[i].most;

    if(!ok)
    {
        printError(console, "\nerror: invalid parameters.");
        printUsage(console, console->desc->command);
        commandDone(console);
    }
    else if(console->args.cli)
    {
        printError(console, "\ngit needs the editor's screen");
        commandDone(console);
    }
    else if(strcmp(verb, "clone") == 0 && console->view->cartChanged)
        confirmCommand(console, LoadWarningRows, COUNT_OF(LoadWarningRows), onGitCommandConfirmed, text);
    else
        onGitCommandConfirmed(console, text);
}

static void tabCompleteGit(TabCompleteData* data)
{
    for(s32 i = 0; i < COUNT_OF(GitVerbs); i++)
        addTabCompleteOption(data, GitVerbs[i].name);

    finishTabComplete(data);
}
#endif

static void onWikiCommand(Console* console)
{
    // the name of a page has spaces
    char* text = console->desc->src + strcspn(console->desc->src, " ");
    text += strspn(text, " ");

    for(size_t size = strlen(text); size && text[size - 1] == ' ';)
        text[--size] = '\0';

    askStart(console, CONSOLE_ASK_WIKI, onMoved);
    console->ask.name = text;
}

static void tabCompleteWiki(TabCompleteData* data)
{
    s32 count = 0;
    const WikiPage* pages = wiki_pages(&count);

    // a space would start another word: a page is found with a dash there too
    for(s32 i = 0; i < count; i++)
    {
        char name[WIKI_NAME];
        snprintf(name, sizeof name, "%s", pages[i].name);

        for(char* c = name; *c; c++)
            *c = *c == ' ' ? '-' : (char)tolower((u8)*c);

        addTabCompleteOption(data, name);
    }

    finishTabComplete(data);
}

static void onConfigCommand(Console* console)
{
    if(console->desc->count)
    {
        if(strcmp(console->desc->params->key, "reset") == 0)
        {
            askStart(console, CONSOLE_ASK_CONFIG_RESET, NULL);
            printBack(console, "\nconfiguration reset :)");
        }
        else if(strcmp(console->desc->params->key, "default") == 0)
        {
            // The demo load finishes on the host's answer, where the prompt is
            // printed: none of it is left for this command to end.
            if(console->desc->count == 1)
            {
                onLoadDemoCommand(console, tic_get_script(console->tic));
                return;
            }

            FOREACH_LANG(script)
            {
                if(strcmp(console->desc->params[1].key, script->name) == 0)
                {
                    onLoadDemoCommand(console, script);
                    return;
                }
            }

            printError(console, "\nunknown parameter:\n");
            printError(console, console->desc->params[1].key);
        }
        else
        {
            printError(console, "\nunknown parameter:\n");
            printError(console, console->desc->params->key);
        }
    }
    else
    {
        CommandDesc desc =
            {
                .params = malloc(sizeof *desc.params),
                .count = 1,
            };

        *desc.params = (struct Param){.key = strdup(CONFIG_TIC_PATH)};
        *console->desc = desc;

        onLoadCommand(console);

        return;
    }

    commandDone(console);
}

typedef struct
{
#define IMPORT_KEYS_DEF(key) s32 key;
    IMPORT_KEYS_LIST(IMPORT_KEYS_DEF)
#undef IMPORT_KEYS_DEF
} ImportParams;

static void onFileImported(Console* console, const char* filename, bool result)
{
    printNewLine(console);

    if(result)
    {
        printBack(console, filename);
        printBack(console, " imported :)");
    }
    else
    {
        char buf[TICNAME_MAX + 64];
        snprintf(buf, sizeof buf, "error: %s not imported :(", filename);
        printError(console, buf);
    }

    commandDone(console);
}

static inline tic_bank* getBank(Console* console, s32 bank)
{
    return &console->tic->cart.banks[bank];
}

static inline const tic_palette* getPalette(Console* console, s32 bank, s32 vbank)
{
    return vbank
               ? &getBank(console, bank)->palette.vbank1
               : &getBank(console, bank)->palette.vbank0;
}

static void onImportTilesBase(Console* console, const char* name, const void* buffer, s32 size, tic_tile* base, ImportParams params)
{
    png_buffer png = {(u8*)buffer, size};
    bool error = true;
    s32 bpp = params.bpp ? params.bpp : 4;
    switch(bpp)
    {
        case 1:
        case 2:
        case 4:
            break;
        default:
            // not real!
            goto exit;
    }

    png_img img = png_read(png, NULL);

    if(img.data) SCOPE(free(img.data))
        {
            const tic_palette* pal = getPalette(console, params.bank, params.vbank);

            s32 bpp_scale = 1;
            switch(bpp)
            {
                case 1:
                    bpp_scale = 4;
                    break;
                case 2:
                    bpp_scale = 2;
                    break;
                default:
                    break;
            }
            u32 color1, color2, color3, color4, color;

            for(s32 j = 0, y = params.y, h = y + (params.h ? params.h : img.height); y < h; ++y, ++j)
                for(s32 i = 0, x = params.x, w = x + ((params.w ? params.w : img.width) / bpp_scale); x < w; ++x, i += bpp_scale)
                    if(x >= 0 && x < TIC_SPRITESHEET_SIZE && y >= 0 && y < TIC_SPRITESHEET_SIZE)
                        switch(bpp)
                        {
                            case 4:
                                tic_tilesheet_setflatpix(base, x, y, (u8)tic_nearest_color(pal->colors, (tic_rgb*)(img.pixels + i + j * img.width), TIC_PALETTE_SIZE));
                                break;
                            case 2:
                                color1 = tic_nearest_color(pal->colors, (tic_rgb*)(img.pixels + i + j * img.width), 4);
                                color2 = tic_nearest_color(pal->colors, (tic_rgb*)(img.pixels + i + 1 + j * img.width), 4);
                                // adding them together caused issues with squashing??? no idea why this isn't the case
                                // for bpp 1
                                color = (color2 << 2) | color1;
                                tic_tilesheet_setflatpix(base, x, y, (u8)(color));
                                break;
                            case 1:
                                color1 = tic_nearest_color(pal->colors, (tic_rgb*)(img.pixels + i + j * img.width), 2);
                                color2 = tic_nearest_color(pal->colors, (tic_rgb*)(img.pixels + i + 1 + j * img.width), 2);
                                color3 = tic_nearest_color(pal->colors, (tic_rgb*)(img.pixels + i + 2 + j * img.width), 2);
                                color4 = tic_nearest_color(pal->colors, (tic_rgb*)(img.pixels + i + 3 + j * img.width), 2);
                                color = (color4 << 3) | (color3 << 2) | (color2 << 1) | color1;
                                tic_tilesheet_setflatpix(base, x, y, (u8)(color));
                                break;
                        }

            error = false;
        }

exit:
    onFileImported(console, name, !error);
}

static void onImport_tiles(Console* console, const char* name, const void* buffer, s32 size, ImportParams params)
{
    onImportTilesBase(console, name, buffer, size, getBank(console, params.bank)->tiles.data, params);
}

static void onImport_binary(Console* console, const char* name, const void* buffer, s32 size, ImportParams params)
{
    (void)params;
    bool ok = name && buffer && size <= TIC_BINARY_SIZE;

    if(ok)
    {
        tic_binary* binary = &console->tic->cart.binary;
        binary->size = size;
        memcpy(binary->data, buffer, size);
    }

    onFileImported(console, name, ok);
}

static void onImport_sprites(Console* console, const char* name, const void* buffer, s32 size, ImportParams params)
{
    onImportTilesBase(console, name, buffer, size, getBank(console, params.bank)->sprites.data, params);
}

static void onImport_map(Console* console, const char* name, const void* buffer, s32 size, ImportParams params)
{
    bool ok = name && buffer && size >= 0 && size <= (s32)sizeof(tic_map);

    if(ok)
    {
        enum
        {
            Size = sizeof(tic_map)
        };

        tic_map* map = &getBank(console, params.bank)->map;
        memset(map, 0, Size);
        memcpy(map, buffer, MIN(size, Size));
    }

    onFileImported(console, name, ok);
}

static void onImport_code(Console* console, const char* name, const void* buffer, s32 size, ImportParams params)
{
    (void)params;
    tic_mem* tic = console->tic;
    bool error = false;

    if(name && buffer && size >= 0 && size <= (s32)sizeof(tic_code))
    {
        enum
        {
            Size = sizeof(tic_code)
        };

        memset(tic->cart.code.data, 0, Size);
        memcpy(tic->cart.code.data, buffer, MIN(size, Size));

        // The code came back to what it was saved as: no name changes, and the
        // host's idea of the cart is simply refreshed.
        askCart(console, NULL, false, NULL);
    }
    else
        error = true;

    onFileImported(console, name, !error);
}

static void onImport_screen(Console* console, const char* name, const void* buffer, s32 size, ImportParams params)
{
    png_buffer png = {(u8*)buffer, size};
    png_img img = png_read(png, NULL);

    if(!img.data)
    {
        char msg[TICNAME_MAX + 64];
        snprintf(msg, sizeof msg, "error: %s is not a valid PNG file", name);
        printNewLine(console);
        printError(console, msg);
        commandDone(console);
        return;
    }

    if(img.width != TIC80_WIDTH || img.height != TIC80_HEIGHT)
    {
        char msg[TICNAME_MAX + 64];
        snprintf(msg, sizeof msg, "error: %s is %dx%d, need %dx%d", name, img.width, img.height, TIC80_WIDTH, TIC80_HEIGHT);
        printNewLine(console);
        printError(console, msg);
        commandDone(console);
        free(img.data);
        return;
    }

    tic_bank* bank = getBank(console, params.bank);
    const tic_palette* pal = getPalette(console, params.bank, params.vbank);

    s32 i = 0;
    for(const png_rgba *pix = img.pixels, *end = pix + (TIC80_WIDTH * TIC80_HEIGHT); pix < end; pix++)
        tic_tool_poke4(bank->screen.data, i++, (u8)(tic_nearest_color(pal->colors, (tic_rgb*)pix, TIC_PALETTE_SIZE)));

    free(img.data);

    onFileImported(console, name, true);
}

static void onImportCommand(Console* console)
{
    bool error = true;

    if(console->desc->count > 1)
    {
        ImportParams params = {0};

        for(const struct Param *it = console->desc->params, *end = it + console->desc->count; it < end; ++it)
        {
#define IMPORT_KEYS_DEF(name) \
    if(it->val && strcmp(it->key, #name) == 0) params.name = atoi(it->val);
            IMPORT_KEYS_LIST(IMPORT_KEYS_DEF)
#undef IMPORT_KEYS_DEF
        }

        const char* filename = console->desc->params[1].key;
        s32 size = 0;
        const void* data = fs_read(tic_fs_path(console->fs, filename), &size);

        if(data) SCOPE(free((void*)data))
            {
                static const struct Handler
                {
                    const char* section;
                    void (*handler)(Console*, const char*, const void*, s32, ImportParams);
                } Handlers[] =
                    {
#define IMPORT_CMD_DEF(name) {#name, onImport_##name},
                        IMPORT_CMD_LIST(IMPORT_CMD_DEF)
#undef IMPORT_CMD_DEF
                    };

                const char* section = console->desc->params[0].key;
                FOR(const struct Handler*, ptr, Handlers)
                if(strcmp(section, ptr->section) == 0)
                {
                    ptr->handler(console, filename, data, size, params);
                    error = false;
                    break;
                }
            }
        else
        {
            char msg[TICNAME_MAX + 64];
            snprintf(msg, sizeof msg, "\nerror, %s file not loaded", filename);
            printError(console, msg);
            commandDone(console);
            return;
        }
    }

    if(error)
    {
        printError(console, "\nerror: invalid parameters.");
        printUsage(console, console->desc->command);

        commandDone(console);
    }
}

// An export that writes over a cartridge destroys it on disk: a .tico or a .tic
// is one, and so is the file the console loaded, a PNG cart included (#2508).
static bool isCartTarget(Console* console, const char* name)
{
    if(*console->loadedName && casecmp(name, console->loadedName) == 0)
        return true;

    const char* ext = strrchr(name, '.');

    return ext && (casecmp(ext, CART_EXT) == 0 || casecmp(ext, OLD_CART_EXT) == 0);
}

// Exports and demos write the working directory's file directly, outside the
// editor's asynchronous save.
static bool saveWorkingFile(Console* console, const char* name, const void* data, s32 size)
{
    // The final name, after the handler's own extension: a sprites export
    // named `game` writes `game.png`, the loaded PNG cart (#2508).
    if(isCartTarget(console, name))
    {
        char message[TICNAME_MAX * 2];
        snprintf(message, sizeof message, "\nerror: %s is a cartridge, not an export target.", name);
        printError(console, message);
        return false;
    }

    return fs_write(tic_fs_path(console->fs, name), data, size);
}

static void onFileExported(Console* console, const char* filename, bool result)
{
    // The export may have waited on the network: its own line is where this
    // one starts, and it is already ended then.
    printNewLine(console);

    if(result)
    {
        printBack(console, filename);
        printBack(console, " exported :)");
    }
    else
    {
        char buf[TICNAME_MAX + 64];
        snprintf(buf, sizeof buf, "error: %s not exported :(", filename);
        printError(console, buf);
    }

    commandDone(console);
}

typedef struct
{
#define EXPORT_KEYS_DEF(key) s32 key;
    EXPORT_KEYS_LIST(EXPORT_KEYS_DEF)
#undef EXPORT_KEYS_DEF
} ExportParams;

static void exportSprites(Console* console, const char* filename, tic_tile* base, ExportParams params)
{

    png_img img = {.width = TIC_SPRITESHEET_SIZE, .height = TIC_SPRITESHEET_SIZE, .pixels = malloc(TIC_SPRITESHEET_SIZE * TIC_SPRITESHEET_SIZE * sizeof(png_rgba))};

    SCOPE(free(img.data))
    {
        const tic_palette* pal = getPalette(console, params.bank, params.vbank);

        for(s32 i = 0; i < TIC_SPRITESHEET_SIZE * TIC_SPRITESHEET_SIZE; i++)
            img.values[i] = tic_rgba(&pal->colors[tic_tilesheet_getflatpix(base, i % TIC_SPRITESHEET_SIZE, i / TIC_SPRITESHEET_SIZE)]);

        png_buffer png = png_write(img, (png_buffer){NULL, 0});

        SCOPE(free(png.data))
        {
            onFileExported(console, filename, saveWorkingFile(console, filename, png.data, png.size));
        }
    }
}

#define EXPORT_ATTEMPTS 3

typedef struct
{
    Console* console;
    char filename[TICNAME_MAX];
    char url[TICNAME_MAX];     // the request a failure repeats
    net_get_callback callback; // its callback, the stage the export is on
    s32 attempts;
    const char* player; // the player's name in the zip that arrives; NULL when it comes bare
    void* stub;         // the stub zip, held until the export page arrives
    s32 stubSize;
} GameExportData;

// The players of a version, as prerelease.yml names them, and the program in
// each zip. An html one is packed as it is.
static const struct
{
    const char* system;
    const char* zip;
    const char* player;
} Players[] =
    {
        {"win", "ticotico-windows.zip", "ticotico.exe"},
        {"linux", "ticotico-linux.zip", "ticotico"},
        {"linuxarm", "ticotico-linux-arm64.zip", "ticotico"},
        {"mac", "ticotico-macos-arm64.zip", "ticotico"},
        {"macintel", "ticotico-macos-intel.zip", "ticotico"},
        {"html", "ticotico-html.zip", NULL},
};

static const char HtmlPage[] = "index.html";

// A download failure is often sporadic: repeat the same request, and report
// the error only when the attempts are spent.
static bool retryExport(GameExportData* data)
{
    if(data->attempts >= EXPORT_ATTEMPTS)
        return false;

    data->attempts++;
    tic_net_get(data->console->net, data->url, data->callback, data);
    return true;
}

// The file without the site's address, which would wrap the line.
static const char* withoutSite(const char* url)
{
    static const char* const Sites[] = {TIC_PLAYERS, TIC_ASSETS};

    for(s32 i = 0; i < COUNT_OF(Sites); i++)
        if(strncmp(url, Sites[i], strlen(Sites[i])) == 0)
            return url + strlen(Sites[i]);

    return url;
}

// How much of a file has arrived: the GET line, drawn again in its place, as a
// fetch reports every chunk and a line for each would bury the result.
static void printDownload(Console* console, const char* name, const net_get_data* data)
{
    // A trailing newline can leave the cursor on the row past the
    // buffer: scroll before measuring, or the row would be outside it.
    scrollConsole(console);

    // The first report marks its row.
    if(console->progressLine < 0)
        console->progressLine = printOffset(console) / CONSOLE_BUFFER_WIDTH * CONSOLE_BUFFER_WIDTH;

    console->cursor.pos = (tic_point){0, console->progressLine / CONSOLE_BUFFER_WIDTH};
    console->input.text = console->text + console->progressLine;
    console->input.pos = 0;
    memset(console->input.text, 0, CONSOLE_BUFFER_WIDTH);

    printf("\r");
    printBack(console, "GET ");
    printFront(console, name);

    // a server may not say how much there is
    if(data->progress.total > 0)
    {
        char buf[16];
        snprintf(buf, sizeof buf, " [%i%%]", (s32)((s64)data->progress.size * 100 / data->progress.total));
        printBack(console, buf);
    }
}

static void onExportGet(const net_get_data* data)
{
    GameExportData* exportData = (GameExportData*)data->calldata;
    Console* console = exportData->console;

    switch(data->type)
    {
        case net_get_progress:
            printDownload(console, withoutSite(data->url), data);
            break;
        case net_get_error:
            if(retryExport(exportData))
                break;

            printNewLine(console);
            printError(console, "file downloading error :(");
            commandDone(console);
            free(exportData);
            break;
        default:
            break;
    }
}

// A cart whose files can be joined into one script (tic_core_flatten) is
// packed joined: what is taken out of the game then runs on TIC-80 too.
// joinedCodeDone puts the code back. The original code, or NULL when nothing
// changed. Any other cart is packed as it is, for Ticotico's own player; TIC-80's
// (`own` is false) does not run it, and that is a warning.
static char* joinCodeForExport(Console* console, bool own)
{
    tic_mem* tic = console->tic;
    const char* reason = NULL;

    // a cart with C or Rust packs the module of the source it has now
    if(ccompile_needed(&tic->cart, tic_get_script(tic), true))
    {
        const CLanguage language = ccompile_language(&tic->cart, tic_get_script(tic));
        const bool old = ccompile_needed(&tic->cart, tic_get_script(tic), false);
        static char output[16 * 1024];

        if(!ccompile_available(language))
        {
            // the module of a run is right too, only larger
            if(old)
            {
                snprintf(output, sizeof output, "\nwarning: the %s changed since its module was made, and there is no %s here", ccompile_name(language), ccompile_compiler(language));
                printError(console, output);
            }
        }
        else if(!ccompile_run(&tic->cart, tic_get_script(tic), true, output, sizeof output))
        {
            char warning[128];
            snprintf(warning, sizeof warning, "\nwarning: the %s does not compile, its last module is packed\n", ccompile_name(language));
            printError(console, warning);
            printError(console, output);
        }
    }

    char* flat = tic_core_flatten(tic->cart.code.data, tic_get_script(tic), &reason);

    if(reason && !own)
    {
        printError(console, "\nwarning: this cart runs only on Ticotico's player, ");
        printError(console, reason);
    }

    if(!flat)
        return NULL;

    char* original = NULL;

    if(strlen(flat) < sizeof tic->cart.code.data && (original = strdup(tic->cart.code.data)))
        snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", flat);
    else if(!own)
        printError(console, "\nwarning: the joined code does not fit in the cart, packed as it is");

    free(flat);
    return original;
}

static void joinedCodeDone(Console* console, char* original)
{
    if(original)
    {
        tic_mem* tic = console->tic;
        snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", original);
        free(original);
    }
}

// A file of a zip in memory, on the heap; NULL when the zip has no such file.
static void* unzipFile(const void* data, s32 size, const char* name, s32* fileSize)
{
    struct zip_t* zip = zip_stream_open(data, size, 0, 'r');
    void* file = NULL;

    if(!zip)
        return NULL;

    SCOPE(zip_stream_close(zip))
    {
        if(zip_entry_open(zip, name) == 0)
        {
            size_t length = 0;

            if(zip_entry_read(zip, &file, &length) < 0)
            {
                free(file);
                file = NULL;
            }

            *fileSize = (s32)length;
            zip_entry_close(zip);
        }
    }

    return file;
}

// The cart in a copy of the player, a file that runs.
static bool packNativeGame(Console* console, const char* filename, const void* player, s32 size, bool own)
{
    const char* path = tic_fs_path(console->fs, filename);

    char* original = joinCodeForExport(console, own);
    void* buf = embed_cart(console->tic, player, &size);
    joinedCodeDone(console, original);

    const bool done = buf && fs_write(path, buf, size);

    if(done)
        chmod(path, DEFAULT_CHMOD);

    free(buf);
    return done;
}

static void onNativeExportGet(const net_get_data* data)
{
    switch(data->type)
    {
        case net_get_done:
        {
            GameExportData* exportData = (GameExportData*)data->calldata;
            Console* console = exportData->console;

            char filename[TICNAME_MAX];
            strcpy(filename, exportData->filename);

            const char* name = exportData->player;
            free(exportData);

            printNewLine(console);

            if(name)
            {
                s32 size = 0;
                void* player = unzipFile(data->done.data, data->done.size, name, &size);

                onFileExported(console, filename, player && packNativeGame(console, filename, player, size, true));
                free(player);
            }
            else
                onFileExported(console, filename, packNativeGame(console, filename, data->done.data, data->done.size, false));
        }
        break;
        default:
            onExportGet(data);
    }
}

#if defined(TIC_TYPECHECK)
typedef struct
{
    Console* console;
    s32 attempts;
} InstallData;

static void onInstallGet(const net_get_data* data)
{
    InstallData* install = data->calldata;
    Console* console = install->console;

    if(data->type == net_get_progress)
    {
        printDownload(console, "TypeScript " TYPECK_VERSION, data);
        return;
    }

    if(data->type == net_get_error && install->attempts < EXPORT_ATTEMPTS)
    {
        install->attempts++;
        tic_net_get(console->net, TYPECK_PACKAGE, onInstallGet, install);
        return;
    }

    free(install);
    printNewLine(console);

    const char* problem = data->type == net_get_error
                              ? "file downloading error :("
                              : typeck_install(tic_fs_pathroot(console->fs, ""), data->done.data, data->done.size);

    if(problem)
    {
        printError(console, problem);
        commandDone(console);
        return;
    }

    printBack(console, "TypeScript " TYPECK_VERSION " is here :)\nThe code editor checks the types of a TypeScript cart from now on.");

    // the editor looked for it when it opened
    askStart(console, CONSOLE_ASK_TYPESCRIPT, onMoved);
}

static void onInstallCommand(Console* console)
{
    const char* what = console->desc->count ? console->desc->params->key : NULL;
    char path[TYPECK_PATH];

    if(!what || strcmp(what, "typescript") != 0)
    {
        printError(console, what ? "\nunknown parameter:\n" : "\nusage: install typescript");

        if(what)
            printError(console, what);

        commandDone(console);
        return;
    }

    if(typeck_find(tic_fs_pathroot(console->fs, ""), path, sizeof path))
    {
        printBack(console, "\nTypeScript is already here:\n");
        printFront(console, path);
        commandDone(console);
        return;
    }

    InstallData* install = calloc(1, sizeof(InstallData));

    if(!install)
    {
        commandDone(console);
        return;
    }

    install->console = console;
    install->attempts = 1;

    printLine(console);
    tic_net_get(console->net, TYPECK_PACKAGE, onInstallGet, install);
}

static void tabCompleteInstall(TabCompleteData* data)
{
    addTabCompleteOption(data, "typescript");
    finishTabComplete(data);
}
#endif

static void exportGame(Console* console, const char* name, const char* system, net_get_callback callback, ExportParams params)
{
    (void)params;
    printLine(console);
    GameExportData data = {.console = console, .callback = callback, .attempts = 1};
    strcpy(data.filename, name);

    char url[TICNAME_MAX] = "";

#if defined(TIC80_PRO)
    // The directory TIC-80's site keeps the players of this line in.
    if(params.alone)
        snprintf(url, sizeof url, "%s/export/%s/%s%s", TIC_ASSETS, TIC_VERSION_DIR, system, tic_get_script(console->tic)->name);
#endif

    for(s32 i = 0; i < COUNT_OF(Players) && !*url; i++)
        if(strcmp(Players[i].system, system) == 0)
        {
            snprintf(url, sizeof url, "%s%s", TIC_PLAYERS, Players[i].zip);
            data.player = Players[i].player;
        }

    strcpy(data.url, url);
    tic_net_get(console->net, url, callback, MOVE(data));
}

static bool canExportNativeFromLocalTemplate(const char* system)
{
#if defined(__TIC_WINDOWS__) && (defined(_M_X64) || defined(__x86_64__))
    // Ticotico's program is not signed. If it ever is, this one cannot be a
    // template: appending the cart invalidates the signature.
    return strcmp(system, "win") == 0;
#elif defined(__TIC_LINUX__) && defined(__x86_64__)
    return strcmp(system, "linux") == 0;
#elif defined(__TIC_LINUX__) && defined(__aarch64__)
    return strcmp(system, "linuxarm") == 0;
#elif defined(__TIC_MACOSX__)
    // A signed bundle cannot be a template: appending the cart invalidates
    // its signature. macOS native exports always come from the server.
    (void)system;
    return false;
#else
    (void)system;
    return false;
#endif
}

// Same-platform native export prefers the local executable template.
// If the local template is not applicable or unavailable, caller falls back to server export.
static bool tryExportNativeFromLocalTemplate(Console* console, const char* name, const char* system)
{
    if(!canExportNativeFromLocalTemplate(system))
        return false;

    const char* appPath = fs_apppath();

    if(!appPath)
        return false;

    s32 appSize = 0;
    u8* app = fs_read(appPath, &appSize);

    if(!app)
        return false;

    if(appSize <= 0)
    {
        free(app);
        return false;
    }

    bool success = false;

    SCOPE(free(app))
    {
        success = packNativeGame(console, name, app, appSize, true);

        if(success)
        {
            printNewLine(console);
            printBack(console, "using local native template...");
            onFileExported(console, name, true);
        }
    }

    return success;
}

static inline void exportNativeGame(Console* console, const char* name, const char* system, ExportParams params)
{
#if defined(TIC80_PRO)
    // alone=1 wants an editorless player, and the local template is this very
    // client, editors and all: only the server keeps editorless stubs.
    bool local = !params.alone;
#else
    bool local = true;
#endif

    if(local && tryExportNativeFromLocalTemplate(console, name, system))
        return;

    if(local && canExportNativeFromLocalTemplate(system))
    {
        printNewLine(console);
        printBack(console, "local native template failed, using server template...");
    }

    exportGame(console, name, system, onNativeExportGet, params);
}

// The export page is the player's own page, in its zip (or, for a PRO alone=1,
// on the site, fetched after the stub) and rewritten here: the title becomes the export's name, and the arguments
// marker becomes the cartridge — that is what makes the loader preload it
// (main.c emsStart reads argv[1]) instead of opening its file picker. One
// page in the tree is the point: a second, export-only copy had already
// drifted from the player's, and mobile lost its touch controls in the
// meantime.
// The title comes from a file name, so the characters that would close the
// element or open markup are escaped: a cart called `a<b>tic` is legal on
// Linux and used to produce broken markup.
static void htmlEscape(char* dst, s32 size, const char* src)
{
    s32 i = 0;

    for(; *src && i < size - 6; src++)
    {
        switch(*src)
        {
            case '<':
                memcpy(dst + i, "&lt;", 4);
                i += 4;
                break;
            case '>':
                memcpy(dst + i, "&gt;", 4);
                i += 4;
                break;
            case '&':
                memcpy(dst + i, "&amp;", 5);
                i += 5;
                break;
            default: dst[i++] = *src; break;
        }
    }

    dst[i] = '\0';
}

static bool patchHtmlTitle(char* page, const char* title)
{
    // from <head>: the argument patch anchors at the Module object for the
    // same reason — a comment above the real tag must not take the patch
    char* head = strstr(page, "<head>");
    char* open = strstr(head ? head : page, "<title>");
    char* close = open ? strstr(open, "</title>") : NULL;

    if(!close) return false;

    char* inner = open + strlen("<title>");
    s32 len = (s32)strlen(title);

    memmove(inner + len, close, strlen(close) + 1);
    memcpy(inner, title, len);

    return true;
}

static bool patchHtmlArgument(char* page)
{
    static const char find[] = "arguments: []";
    static const char repl[] = "arguments: ['cart.tic']";

    // anchored at the Module object, not the first match anywhere: a comment
    // that happens to spell the marker out would otherwise take the patch,
    // the real argument list would stay empty, and the export would open the
    // player instead of the game with nothing reported as wrong.
    char* module = strstr(page, "var Module");
    char* at = strstr(module ? module : page, find);

    if(!at) return false;

    char* tail = at + strlen(find);

    memmove(at + strlen(repl), tail, strlen(tail) + 1);
    memcpy(at, repl, strlen(repl));

    return true;
}

// The zip of a game: the player's, with its page rewritten and the cart.
// Takes exportData, its stub included.
static void packHtmlGame(GameExportData* exportData, const void* source, s32 sourceSize, bool own)
{
    Console* console = exportData->console;
    tic_mem* tic = console->tic;

    char filename[TICNAME_MAX];
    strcpy(filename, exportData->filename);

    char title[TICNAME_MAX];
    strcpy(title, filename);

    {
        char* ext = strrchr(title, '.');
        if(ext) *ext = '\0';
    }

    // the page plus the room the injected title and argument need: an
    // escaped title is up to six bytes per character
    char* page = malloc(sourceSize + TICNAME_MAX * 6 + 64);
    memcpy(page, source, sourceSize);
    page[sourceSize] = '\0';

    // a page that no longer carries the markers is not worth shipping: the
    // export would open the picker instead of the game
    char escaped[TICNAME_MAX * 6];
    htmlEscape(escaped, sizeof escaped, title);

    bool errorOccurred = !patchHtmlTitle(page, escaped) || !patchHtmlArgument(page);

    const char* zipPath = tic_fs_path(console->fs, filename);

    // Only a file this run has written may be removed below. The zip is
    // replaced in place, so the path can hold an earlier export of the same
    // game: a run that fails before its first byte — the page no longer
    // carrying the markers, or a write that cannot even start, which leaves
    // the old file untouched — must not take that game away with it.
    bool wrote = false;

    if(!errorOccurred)
        errorOccurred = !(wrote = fs_write(zipPath, exportData->stub, exportData->stubSize));

    if(!errorOccurred)
    {
        if(own)
        {
            // the player's page leaves the zip: the game's takes its name
            struct zip_t* old = zip_open(zipPath, 0, 'd');
            char player[] = "index.html";
            char* names[] = {player};

            errorOccurred = !old || zip_entries_delete(old, names, COUNT_OF(names)) != COUNT_OF(names);

            if(old)
                zip_close(old);
        }

        struct zip_t* zip = errorOccurred ? NULL : zip_open(zipPath, ZIP_DEFAULT_COMPRESSION_LEVEL, 'a');

        if(zip) SCOPE(zip_close(zip))
            {
                // every entry call is checked: an unchecked one reports a
                // disk-full append to the member as a successful export
                if(zip_entry_open(zip, HtmlPage) != 0 || zip_entry_write(zip, page, strlen(page)) != 0 || zip_entry_close(zip) != 0)
                    errorOccurred = true;

                void* cart = malloc(TIC_CART_SAVE_SIZE);

                SCOPE(free(cart))
                {
                    char* original = joinCodeForExport(console, own);
                    s32 cartSize = tic_cart_save(&tic->cart, cart);
                    joinedCodeDone(console, original);

                    if(cartSize)
                    {
                        if(zip_entry_open(zip, "cart.tic") != 0 || zip_entry_write(zip, cart, cartSize) != 0 || zip_entry_close(zip) != 0)
                            errorOccurred = true;
                    }
                    else
                        errorOccurred = true;
                }
            }
        else
            errorOccurred = true;
    }

    // a half-written zip is not a game: whoever picks it up would ship a page
    // with no cartridge in it
    if(errorOccurred && wrote) remove(zipPath);

    free(page);
    free(exportData->stub);
    free(exportData);

    onFileExported(console, filename, !errorOccurred);
}

static void onHtmlPageGet(const net_get_data* data)
{
    GameExportData* exportData = (GameExportData*)data->calldata;
    Console* console = exportData->console;

    // onExportGet frees exportData on its error branch, so the error is
    // handled here: delegating and then freeing would free it twice and read
    // the freed struct (a 404 on the page, or an offline run, is enough).
    if(data->type == net_get_error)
    {
        if(retryExport(exportData))
            return;

        printNewLine(console);
        printError(console, "file downloading error :(");
        commandDone(console);
        free(exportData->stub); // set by the stub stage; free(NULL) is fine
        free(exportData);
        return;
    }

    if(data->type == net_get_progress)
    {
        onExportGet(data);
        return;
    }

    packHtmlGame(exportData, data->done.data, data->done.size, false);
}

static void onHtmlExportGet(const net_get_data* data)
{
    switch(data->type)
    {
        case net_get_done:
        {
            GameExportData* exportData = (GameExportData*)data->calldata;
            Console* console = exportData->console;

            // the net layer frees its buffer as soon as this callback returns
            exportData->stub = malloc(data->done.size);
            memcpy(exportData->stub, data->done.data, data->done.size);
            exportData->stubSize = data->done.size;

            if(strncmp(exportData->url, TIC_ASSETS, STRLEN(TIC_ASSETS)) != 0)
            {
                s32 size = 0;
                void* page = unzipFile(data->done.data, data->done.size, HtmlPage, &size);

                // without a page, what arrived is not a player: an empty one
                // has no markers, and the export says that it failed
                packHtmlGame(exportData, page ? page : "", size, true);
                free(page);
                break;
            }

            // TIC-80's stub has no page: it is the site's, in the player's
            // directory, /js/<dir>/.
            char url[TICNAME_MAX] = TIC_ASSETS "/js/" TIC_VERSION_DIR "/index.html";
            strcpy(exportData->url, url);
            exportData->callback = onHtmlPageGet;
            exportData->attempts = 1;
            tic_net_get(console->net, url, onHtmlPageGet, exportData);
        }
        break;
        default:
            onExportGet(data);
    }
}

static const char* getFilename(const char* filename, const char* ext)
{
    if(tic_tool_has_ext(filename, ext))
        return filename;

    static char Name[TICNAME_MAX];
    strcpy(Name, filename);
    strcat(Name, ext);

    return Name;
}

static void onExport_win(Console* console, const char* param, const char* filename, ExportParams params)
{
    exportNativeGame(console, getFilename(filename, ".exe"), param, params);
}

static void onExport_linux(Console* console, const char* param, const char* filename, ExportParams params)
{
    exportNativeGame(console, filename, param, params);
}

static void onExport_linuxarm(Console* console, const char* param, const char* filename, ExportParams params)
{
    (void)param;
    exportNativeGame(console, filename, "linuxarm", params);
}

static void onExport_mac(Console* console, const char* param, const char* filename, ExportParams params)
{
    (void)param;
    // arm64 is the default mac target now; the legacy x64 build is macintel.
    // The local template is gone on macOS, so an Intel client asks the server
    // for the x64 stub it used to append to itself.
#if defined(__TIC_MACOSX__) && defined(__x86_64__)
    exportNativeGame(console, filename, "macintel", params);
#else
    exportNativeGame(console, filename, "mac", params);
#endif
}

static void onExport_macintel(Console* console, const char* param, const char* filename, ExportParams params)
{
    (void)param;
    exportNativeGame(console, filename, "macintel", params);
}

#if defined(TIC_BUILD_WITH_RHAI)
// The web player has every language but Rhai, so a cart with a file in it
// would only open there to show an error.
static bool usesRhai(tic_mem* tic)
{
    const tic_script* main = tic_get_script(tic);

    if(strcmp(main->name, "rhai") == 0)
        return true;

    for(const char* line = tic->cart.code.data; line; line = strchr(line, '\n'))
    {
        line += *line == '\n';

        s32 size = 0;
        const char* name = tic_script_file_line(line, &size);
        const tic_script* script = name ? tic_script_for_file(name, size, main, name + size) : NULL;

        if(script && strcmp(script->name, "rhai") == 0)
            return true;
    }

    return false;
}
#endif

static void onExport_html(Console* console, const char* param, const char* filename, ExportParams params)
{
#if defined(TIC_BUILD_WITH_RHAI)
    if(usesRhai(console->tic))
    {
        printError(console, "\nthe web player doesn't have Rhai yet");
        commandDone(console);
        return;
    }
#endif

    exportGame(console, getFilename(filename, ".zip"), param, onHtmlExportGet, params);
}

static void onExport_tiles(Console* console, const char* param, const char* filename, ExportParams params)
{
    (void)param;
    exportSprites(console, getFilename(filename, PngExt), getBank(console, params.bank)->tiles.data, params);
}

static void onExport_binary(Console* console, const char* param, const char* path, ExportParams params)
{
    (void)param;
    (void)params;
    const char* filename = getFilename(path, ".binary");

    tic_binary* binary = &console->tic->cart.binary;
    // TODO: do we need this buffer at all, could we just handle `binary.data` directly to `tic_fs_save`?
    void* buffer = malloc(binary->size);

    SCOPE(free(buffer))
    {
        memcpy(buffer, binary->data, binary->size);

        onFileExported(console, filename, saveWorkingFile(console, filename, buffer, binary->size));
    }
}

static void onExport_sprites(Console* console, const char* param, const char* filename, ExportParams params)
{
    (void)param;
    exportSprites(console, getFilename(filename, PngExt), getBank(console, params.bank)->sprites.data, params);
}

static void onExport_map(Console* console, const char* param, const char* path, ExportParams params)
{
    (void)param;
    enum
    {
        Size = sizeof(tic_map)
    };
    const char* filename = getFilename(path, ".map");

    void* buffer = malloc(Size);

    SCOPE(free(buffer))
    {
        tic_map* map = &getBank(console, params.bank)->map;
        memcpy(buffer, map->data, Size);

        onFileExported(console, filename, saveWorkingFile(console, filename, buffer, Size));
    }
}

static void onExport_mapimg(Console* console, const char* param, const char* path, ExportParams params)
{
    (void)param;
    const char* filename = getFilename(path, ".png");

    enum
    {
        Width = TIC_MAP_WIDTH * TIC_SPRITESIZE,
        Height = TIC_MAP_HEIGHT * TIC_SPRITESIZE
    };

    png_img img = {.width = Width, .height = Height, .pixels = malloc(Width * Height * sizeof(png_rgba))};

    SCOPE(free(img.data))
    {
        {
            tic_mem* tic = console->tic;

            tic_api_sync(tic, (u32)-1, params.bank, false);

            for(s32 r = 0; r < TIC_MAP_ROWS; r++)
                for(s32 c = 0; c < TIC_MAP_COLS; c++)
                {
                    tic_api_map(tic, c * TIC_MAP_SCREEN_WIDTH, r * TIC_MAP_SCREEN_HEIGHT,
                                TIC_MAP_SCREEN_WIDTH, TIC_MAP_SCREEN_HEIGHT, 0, 0, NULL, 0, 1, NULL, NULL);

                    tic_core_blit(tic);

                    for(s32 j = 0; j < TIC80_HEIGHT; j++)
                        for(s32 i = 0; i < TIC80_WIDTH; i++)
                            img.values[(i + c * TIC80_WIDTH) + (j + r * TIC80_HEIGHT) * Width] =
                                tic->product.screen[(i + TIC80_MARGIN_LEFT) + (j + TIC80_MARGIN_TOP) * TIC80_FULLWIDTH];
                }
        }

        png_buffer png = png_write(img, (png_buffer){NULL, 0});

        SCOPE(free(png.data))
        {
            onFileExported(console, filename, saveWorkingFile(console, filename, png.data, png.size));
        }
    }
}

static void onExported(Console* console, const ConsoleAnswer* answer)
{
    onFileExported(console, console->exportName, answer->ok);
}

static void onExport_sfx(Console* console, const char* param, const char* name, ExportParams params)
{
    (void)param;
    const char* filename = getFilename(name, ".wav");

    if(params.id >= 0 && params.id < SFX_COUNT)
    {
        strcpy(console->exportName, filename);

        console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_EXPORT_SFX, .name = console->exportName, .index = params.id};
        console->onAnswer = onExported;
    }
    else
        onFileExported(console, filename, false);
}

static void onExport_music(Console* console, const char* type, const char* name, ExportParams params)
{
    (void)type;
    const char* filename = getFilename(name, ".wav");

    if(params.id >= 0 && params.id < MUSIC_TRACKS)
    {
        strcpy(console->exportName, filename);

        console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_EXPORT_MUSIC, .name = console->exportName, .index = params.id, .bank = params.bank};
        console->onAnswer = onExported;
    }
    else
        onFileExported(console, filename, false);
}

static void onExport_screen(Console* console, const char* param, const char* name, ExportParams params)
{
    (void)param;
    const char* filename = getFilename(name, ".png");

    png_img img = {.width = TIC80_WIDTH, .height = TIC80_HEIGHT, .pixels = malloc(TIC80_WIDTH * TIC80_HEIGHT * sizeof(png_rgba))};

    SCOPE(free(img.data))
    {
        const tic_palette* pal = getPalette(console, params.bank, params.vbank);

        tic_bank* bank = getBank(console, params.bank);
        for(s32 i = 0; i < TIC80_WIDTH * TIC80_HEIGHT; i++)
            img.values[i] = tic_rgba(&pal->colors[tic_tool_peek4(bank->screen.data, i)]);

        png_buffer png = png_write(img, (png_buffer){NULL, 0});

        SCOPE(free(png.data))
        {
            onFileExported(console, filename, saveWorkingFile(console, filename, png.data, png.size));
        }
    }
}

static void onExport_help(Console* console, const char* param, const char* name, ExportParams params);

static void onExportCommand(Console* console)
{
    if(console->desc->count > 1)
    {
        ExportParams params = {0};

        for(const struct Param *it = console->desc->params, *end = it + console->desc->count; it < end; ++it)
        {
#define EXPORT_KEYS_DEF(name) \
    if(it->val && strcmp(it->key, #name) == 0) params.name = atoi(it->val);
            EXPORT_KEYS_LIST(EXPORT_KEYS_DEF)
#undef EXPORT_KEYS_DEF
        }

        const char* filename = console->desc->params[1].key;

        if(isCartTarget(console, filename))
        {
            char message[TICNAME_MAX * 2];
            snprintf(message, sizeof message, "\nerror: %s is a cartridge, not an export target.", filename);
            printError(console, message);
            commandDone(console);
            return;
        }

        static const struct Handler
        {
            const char* type;
            void (*handler)(Console*, const char*, const char*, ExportParams);
        } Handlers[] =
            {
#define EXPORT_CMD_DEF(name, label) {#name, onExport_##name},
                EXPORT_CMD_LIST(EXPORT_CMD_DEF)
#undef EXPORT_CMD_DEF
            };

        const char* type = console->desc->params[0].key;

        FOR(const struct Handler*, ptr, Handlers)
        if(strcmp(type, ptr->type) == 0)
        {
            ptr->handler(console, type, filename, params);
            return;
        }
    }

    {
        printError(console, "\nerror: invalid parameters.");
        printUsage(console, console->desc->command);
        commandDone(console);
    }
}

const char* readMetatag(const char* code, const char* tag, const char* comment);

static void onSaved(Console* console, const ConsoleAnswer* answer)
{
    if(answer->result.code == FS_OK)
    {
        printBack(console, "\ncart ");
        printFront(console, answer->name);
        printBack(console, " saved!\n");

        // The shelf answers its status and the account's usage with the save.
        if(answer->result.message)
        {
            printBack(console, answer->result.message);
            printLine(console);
        }
    }
    else
        printFsError(console, answer->result);

    commandDone(console);
}

static void askSave(Console* console, const char* name)
{
    console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_CART_SAVE, .name = name};
    console->onAnswer = onSaved;
}

static void onSaveCommandConfirmed(Console* console, const void* data)
{
    (void)data;
    askSave(console, console->desc->count ? console->desc->params->key : NULL);
}

typedef struct
{
    Console* console;
    char param[TICNAME_MAX];
    char cart[TICNAME_MAX];
    bool checkedCart;
} SaveCheckData;

static void onSaveChecked(const fs_item* item, fs_result result, void* data)
{
    (void)item;

    SaveCheckData* check = data;
    Console* console = check->console;

    if(result.code == FS_OK)
    {
        static const char* Rows[] =
            {
                "WARNING!",
                "The cart already exists",
                "Do you want to overwrite it?",
            };

        confirmCommand(console, Rows, COUNT_OF(Rows), onSaveCommandConfirmed, NULL);
        free(check);
        return;
    }

    // A mount without the stat operation cannot answer the overwrite
    // question; the server's answer reports create versus replace.
    if(result.code == FS_UNSUPPORTED)
    {
        askSave(console, console->desc->count ? console->desc->params->key : NULL);
        free(check);
        return;
    }

    if(result.code == FS_NOT_FOUND && !check->checkedCart && strcmp(check->param, check->cart) != 0)
    {
        check->checkedCart = true;
        tic_fs_stat(console->fs, check->cart, onSaveChecked, check);
        return;
    }

    if(result.code == FS_NOT_FOUND)
        askSave(console, console->desc->count ? console->desc->params->key : NULL);
    else
    {
        printFsError(console, result);
        commandDone(console);
    }

    free(check);
}

static void onSaveCommand(Console* console)
{
    const char* param = console->desc->count ? console->desc->params->key : NULL;

    if(param && strlen(param))
    {
        SaveCheckData* check = calloc(1, sizeof(SaveCheckData));

        if(!check)
        {
            printError(console, "\nout of memory");
            printLine(console);
            commandDone(console);
            return;
        }

        check->console = console;
        snprintf(check->param, sizeof check->param, "%s", param);
        snprintf(check->cart, sizeof check->cart, "%s", tic_tool_cart_name(param));

        fsBegin(console);
        tic_fs_stat(console->fs, check->param, onSaveChecked, check);
        return;
    }

    onSaveCommandConfirmed(console, NULL);
}

static void convertFree(Console* console)
{
    for(s32 i = 0; i < console->convert.count; i++)
        free(console->convert.names[i]);

    free(console->convert.names);
    ZEROMEM(console->convert);
}

static void onConverted(Console* console, const ConsoleAnswer* answer)
{
    if(answer->result.code == FS_OK)
    {
        printBack(console, "\ncart ");
        printFront(console, answer->name);
        printBack(console, " created!\nthe .tic stays as it was\n");
    }
    else
        printFsError(console, answer->result);

    commandDone(console);
}

static void askConvert(Console* console, const char* name, void (*onAnswer)(Console*, const ConsoleAnswer*))
{
    console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_CART_CONVERT, .name = name};
    console->onAnswer = onAnswer;
}

static void onConvertedOne(Console* console, const ConsoleAnswer* answer)
{
    const char* name = console->convert.names[console->convert.next++];

    printLine(console);
    printFront(console, name);

    if(answer->result.code == FS_OK)
    {
        console->convert.made++;
        printBack(console, " ok");
    }
    else
    {
        printBack(console, ": ");

        // One made before is no failure of this run.
        const char* message = answer->result.message ? answer->result.message : "not converted";
        answer->result.code == FS_EXISTS ? printBack(console, message) : printError(console, message);
    }

    if(console->convert.next < console->convert.count)
    {
        askConvert(console, console->convert.names[console->convert.next], onConvertedOne);
        return;
    }

    char text[64];
    snprintf(text, sizeof text, "\n\n%i of %i converted, the .tic files stay\n",
             console->convert.made, console->convert.count);
    printBack(console, text);

    convertFree(console);
    commandDone(console);
}

static bool addConvertName(const fs_item* item, void* data)
{
    Console* console = data;

    if(!item->dir && tic_fs_is_old_cart(item->name))
    {
        const s32 count = console->convert.count + 1;
        char** names = realloc(console->convert.names, count * sizeof *names);

        if(!names)
            return false;

        console->convert.names = names;
        names[console->convert.count] = strdup(item->name);
        console->convert.count = count;
    }

    return true;
}

static void onConvertListed(const fs_usage* usage, fs_result result, void* data)
{
    (void)usage;
    Console* console = data;

    if(result.code == FS_OK && console->convert.count > 0)
    {
        console->fsPending = false;
        askConvert(console, console->convert.names[0], onConvertedOne);
        return;
    }

    if(result.code == FS_OK)
        printBack(console, "\nno .tic files in this folder\n");
    else
        printFsError(console, result);

    convertFree(console);
    commandDone(console);
}

static void onConvertCommand(Console* console)
{
    const char* param = console->desc->count ? console->desc->params->key : NULL;

    if(param && strcmp(param, "all") == 0)
    {
        convertFree(console);
        fsBegin(console);
        tic_fs_list(console->fs, "", addConvertName, onConvertListed, console);
        return;
    }

    // The ask outlives the command's own words: the name is the console's.
    if(param)
    {
        const bool whole = tic_tool_is_cart(param) || tic_tool_has_ext(param, PngExt) || tic_tool_is_project(param);

        snprintf(console->loadedName, sizeof console->loadedName, "%.*s%s",
                 (s32)(sizeof console->loadedName - sizeof OLD_CART_EXT), param, whole ? "" : OLD_CART_EXT);
    }

    askConvert(console, param ? console->loadedName : NULL, onConverted);
}

static void onProjectOpened(Console* console, const ConsoleAnswer* answer)
{
    if(answer->result.code != FS_OK)
        printFsError(console, answer->result);
    else if(answer->ok)
    {
        printCartLoaded(console, answer->name);
    }
    else
    {
        printBack(console, "\nthe cart is in the folder ");
        printFront(console, answer->name);
        printBack(console, "\nSAVE writes there, and what another editor changes comes back here\n");
    }

    commandDone(console);
}

static void onProjectConfirmed(Console* console, const void* data)
{
    (void)data;
    askStart(console, CONSOLE_ASK_CART_FOLDER, onProjectOpened);
    console->ask.name = console->loadedName;
}

static void onProjectCommand(Console* console)
{
    const char* name = console->desc->count ? console->desc->params->key : NULL;
    const char* why = NULL;
    char dir[TICNAME_MAX];

    if(!name)
    {
        console->failed = true;
        printUsage(console, console->desc->command);
        commandDone(console);
        return;
    }

    tic_fs_dir(console->fs, dir);

    if(strncmp(dir, TIC_HOST, sizeof TIC_HOST - 1) == 0)
        why = "\na project is a folder here, not on the site";
    else if(tic_tool_is_cart(name) || *name == '.' || strstr(name, ".."))
        why = "\nname a folder, like `project my-game`";

    if(why)
    {
        printError(console, why);
        printLine(console);
        commandDone(console);
        return;
    }

    snprintf(console->loadedName, sizeof console->loadedName, "%s", name);

    // the open cart only goes away when the folder has another one
    if(console->view->cartChanged && cartdir_is(tic_fs_path(console->fs, name)))
        confirmCommand(console, LoadWarningRows, COUNT_OF(LoadWarningRows), onProjectConfirmed, NULL);
    else
        onProjectConfirmed(console, NULL);
}

// "2026-12-26 14:03", or nothing where the system does not say.
static void printDate(Console* console, u64 date)
{
    char text[32];
    const time_t seconds = (time_t)date;
    const struct tm* local = date ? localtime(&seconds) : NULL;

    if(local && strftime(text, sizeof text, "%Y-%m-%d %H:%M", local))
        printBack(console, text);
}

static void onCopies(Console* console, const ConsoleAnswer* answer)
{
    if(answer->copiesCount)
    {
        printBack(console, "\nthis cart, before each save:\n");

        for(s32 i = 0; i < answer->copiesCount; i++)
        {
            char text[16];
            snprintf(text, sizeof text, "\n%4i  ", i + 1);
            printFront(console, text);
            printDate(console, answer->copies[i].date);
        }

        printBack(console, "\n\n");
        printFront(console, "backup 1");
        printBack(console, " opens the last one\n");
    }
    else
        printBack(console, "\nno copies of this cart yet: each save keeps the one before it\n");

    commandDone(console);
}

static void onCopyOpened(Console* console, const ConsoleAnswer* answer)
{
    if(answer->ok)
        printBack(console, "\nthe copy is open and not saved: SAVE puts it in the cart's file\n");
    else
        printError(console, "\nno such copy, `backup` lists them");

    commandDone(console);
}

static void onBackupConfirmed(Console* console, const void* data)
{
    (void)data;

    console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_CART_BACK, .index = console->copyIndex};
    console->onAnswer = onCopyOpened;
}

static void onBackupCommand(Console* console)
{
    if(!console->desc->count)
    {
        askStart(console, CONSOLE_ASK_CART_COPIES, onCopies);
        return;
    }

    console->copyIndex = (s32)strtol(console->desc->params->key, NULL, 10);

    if(console->view->cartChanged)
        confirmCommand(console, LoadWarningRows, COUNT_OF(LoadWarningRows), onBackupConfirmed, NULL);
    else
        onBackupConfirmed(console, NULL);
}

static void onRunCommand(Console* console)
{
    commandDone(console);

    askStart(console, CONSOLE_ASK_RUN, NULL);
}

static void onResumeCommand(Console* console)
{
    if(console->desc->count)
    {
        const char* param = console->desc->params->key;

        if(strcmp(param, "reload") == 0)
        {
            const tic_script* script_config = tic_get_script(console->tic);
            if(!script_config->eval)
            {
                printError(console, "eval not implemented for the script");
            }
            // `resume reload` re-evaluates the cart into the running VM, so it
            // needs one for the same reason `eval` does.
            else if(!tic_core_script_ready(console->tic))
            {
                printError(console, "no cart is running, RUN one first");
            }
            else
            {
                script_config->eval(console->tic, console->tic->cart.code.data);
            }
        }
    }
    commandDone(console);

    askStart(console, CONSOLE_ASK_RESUME, NULL);
}

static void onEvalCommand(Console* console)
{
    printLine(console);

    const tic_script* script_config = tic_get_script(console->tic);

    if(script_config->eval)
    {
        if(!console->desc->count)
            printError(console, "nothing to eval");
        // Every runtime evaluates against the VM the cart left behind, and
        // returns without a word when there is none -- which reads as `eval`
        // silently doing nothing. Say what is missing instead.
        else if(!tic_core_script_ready(console->tic))
            printError(console, "no cart is running, RUN one first");
        else
            script_config->eval(console->tic,
                                console->desc->src + strlen(console->desc->command));
    }
    else
    {
        printError(console, "'eval' not implemented for the script");
    }

    commandDone(console);
}

typedef struct
{
    Console* console;
    char name[TICNAME_MAX];
    bool dir;
} DeleteData;

static void onDeleteDone(fs_result result, void* data)
{
    DeleteData* del = data;
    Console* console = del->console;

    if(result.code == FS_OK)
    {
        printBack(console, del->dir ? "\ndir successfully deleted" : "\nfile successfully deleted");

        // The shelf answers the account's usage with the delete.
        if(result.message)
        {
            printLine(console);
            printBack(console, result.message);
        }
    }
    else
        printFsError(console, result);

    commandDone(console);
    free(del);
}

static void onDeleteStat(const fs_item* item, fs_result result, void* data)
{
    DeleteData* del = data;

    // A mount without the stat operation still lets the delete answer; a
    // missing file keeps the stat's answer, as it always did.
    if(result.code != FS_OK && result.code != FS_UNSUPPORTED)
    {
        printFsError(del->console, result);
        commandDone(del->console);
        free(del);
        return;
    }

    del->dir = result.code == FS_OK ? item->dir : false;
    tic_fs_delete(del->console->fs, del->name, onDeleteDone, del);
}

static void onDelCommandConfirmed(Console* console, const void* data)
{
    (void)data;

    if(console->desc->count)
    {
        DeleteData* del = malloc(sizeof(DeleteData));

        if(!del)
        {
            printError(console, "\nout of memory");
            printLine(console);
            commandDone(console);
            return;
        }

        *del = (DeleteData){.console = console};
        snprintf(del->name, sizeof del->name, "%s", console->desc->params->key);

        fsBegin(console);
        tic_fs_stat(console->fs, del->name, onDeleteStat, del);
        return;
    }

    printBack(console, "\nname is missing");
    commandDone(console);
}

static void onDelCommand(Console* console)
{
    static const char* Rows[] =
        {
            "WARNING!",
            "Do you really want to delete file?",
        };

    confirmCommand(console, Rows, COUNT_OF(Rows), onDelCommandConfirmed, NULL);
}

#if defined(CAN_ADDGET_FILE)

#if defined(__EMSCRIPTEN__)

static void onAddFile(Console* console, const char* name, const u8* buffer, s32 size)
{
    if(name)
    {
        const char* path = tic_fs_path(console->fs, name);

        if(!fs_exists(path))
        {
            if(fs_write(path, buffer, size))
            {
                printLine(console);
                printFront(console, name);
                printBack(console, " successfully added :)");
            }
            else
                printError(console, "\nerror: file not added :(");
        }
        else
        {
            printError(console, "\nerror: ");
            printError(console, name);
            printError(console, " already exists :(");
        }
    }

    commandDone(console);
}

// The page hands the picked file back here: emscripten no longer emits the dynCall
// the popup was written against, and its other web callbacks are exported calls too.
EMSCRIPTEN_KEEPALIVE void tic80_add_file(Console* console, const char* name, const u8* buffer, s32 size)
{
    onAddFile(console, name, buffer, size);
}

#endif

static void onAddCommand(Console* console)
{
#if defined(__EMSCRIPTEN__)
    // clang-format off
    EM_ASM_
    ({
        Module.showAddPopup(function(filename, rom)
        {
            if(filename == null || rom == null)
            {
                Module._tic80_add_file($0, 0, 0, 0);
            }
            else
            {
                var filePtr = _malloc(filename.length + 1);
                stringToUTF8(filename, filePtr, filename.length + 1);

                var dataPtr = _malloc(rom.length);
                HEAPU8.set(rom, dataPtr);

                Module._tic80_add_file($0, filePtr, dataPtr, rom.length);

                _free(filePtr);
                _free(dataPtr);
            }
        });
    }, console);
    // clang-format on
#elif defined(__ANDROID__)
    // The picker copies the file itself, so the command is done here.
    if(tic_sys_add_file())
        printBack(console, "\nchoose a file to add");
    else
        printError(console, "\nerror: no file picker :(");

    commandDone(console);
#endif
}

static void onGetCommand(Console* console)
{
    if(console->desc->count)
    {
        const char* name = console->desc->params->key;
        const char* path = tic_fs_path(console->fs, name);

        // A directory opens and reads on Unix, and the bytes are not a file.
        if(!tic_fs_isdir(console->fs, name) && fs_exists(path))
        {
            s32 size = 0;
            void* buffer = fs_read(path, &size);

#if defined(__EMSCRIPTEN__)
            // clang-format off
            EM_ASM_
            ({
                var name = UTF8ToString($0);
                var blob = new Blob([HEAPU8.subarray($1, $1 + $2)], {type: "application/octet-stream"});

                Module.saveAs(blob, name);
            }, name, buffer, size);
            // clang-format on
#elif defined(__ANDROID__)
            if(tic_sys_get_file(name, buffer, size))
            {
                printLine(console);
                printFront(console, name);
                printBack(console, " saved to Download/TIC-80 :)");
            }
            else
            {
                printError(console, "\nerror: ");
                printError(console, name);
                printError(console, " not saved :(");
            }
#endif
            free(buffer);
        }
        else
        {
            printError(console, "\nerror: ");
            printError(console, name);
            printError(console, " doesn't exist :(");
        }
    }
    else
        printBack(console, "\nusage: get <file>");

    commandDone(console);
}

#endif

#if !defined(__EMSCRIPTEN__)
static void onLoginAnswer(account_pairing_state state, const char* text, void* data)
{
    Console* console = data;

    switch(state)
    {
        case account_pairing_code:
        {
            char buffer[512];
            snprintf(buffer, sizeof buffer, "%s", text ? text : "");

            char* code = strchr(buffer, '\n');
            if(code)
                *code++ = '\0';

            memset(&console->login, 0, sizeof console->login);

            // Where the platform has a browser, the code rides in the link and
            // one click finishes the pairing. Otherwise both are shown.
            char target[768];

#if CAN_OPEN_URL
            if(code && code[0])
            {
                snprintf(target, sizeof target, "%s%scode=%s", buffer, strchr(buffer, '?') ? "&" : "?", code);
                code = NULL;
            }
            else
#endif
                snprintf(target, sizeof target, "%s", buffer);

            // Both texts are the server's: copy what fits and print the copy.
            s32 urlLength = snprintf(console->login.url, sizeof console->login.url, "%.*s",
                                     (s32)sizeof console->login.url - 1, target);

            printBack(console, "\nopen");

            // A link that does not fit after the word moves to a fresh line
            // first, so the recorded block starts where the link is drawn.
            bool ownLine = urlLength >= CONSOLE_BUFFER_WIDTH - (console->cursor.pos.x + 1);

            printBack(console, ownLine ? "\n" : " ");
            console->login.urlBlock = cursorOffset(console);
            console->login.urlSize = urlLength;
            consolePrint(console, console->login.url, CONSOLE_LINK_TEXT_COLOR);
            printLine(console);

            if(code && code[0])
            {
                s32 codeLength = snprintf(console->login.code, sizeof console->login.code, "%.*s",
                                          (s32)sizeof console->login.code - 1, code);

                printBack(console, "\nenter the code ");
                console->login.codeBlock = cursorOffset(console);
                console->login.codeSize = codeLength;
                printFront(console, console->login.code);
                printLine(console);
            }

            printBack(console, "\npress ESC to cancel\n");
            break;
        }
        case account_pairing_approved:
            printBack(console, "\nsigned in as ");
            printFront(console, text ? text : "");
            printLine(console);
            break;
        case account_pairing_denied:
            printError(console, "\nthe pairing was denied\n");
            break;
        case account_pairing_expired:
            printError(console, "\nthe code expired, run `login` again\n");
            break;
        case account_pairing_error:
            printBack(console, "\n");
            printError(console, text && text[0] ? text : "the network is unavailable");
            printBack(console, "\n");
            break;
    }

    // The code is the pairing's first answer, not its end: the command stays
    // pending until the member approves, denies, or presses ESC.
    if(console->loginPending && state != account_pairing_code)
    {
        console->loginPending = false;
        commandDone(console);
    }
}

static void onLoginCommand(Console* console)
{
    if(!console->account)
    {
        printError(console, "\naccount is not available\n");
        commandDone(console);
        return;
    }

    if(tic_account_signedin(console->account))
    {
        printBack(console, "\nalready signed in as ");
        printFront(console, tic_account_user(console->account));
        printLine(console);
        commandDone(console);
        return;
    }

    memset(&console->login, 0, sizeof console->login);
    console->loginPending = true;

    if(!tic_account_login(console->account, onLoginAnswer, console))
    {
        console->loginPending = false;
        printBack(console, "\na pairing is already running, press ESC to cancel\n");
        commandDone(console);
    }
}

static void onLogoutCommand(Console* console)
{
    if(!console->account || !tic_account_signedin(console->account))
    {
        printBack(console, "\nnot signed in\n");
    }
    else
    {
        tic_account_logout(console->account);
        printBack(console, "\nsigned out\n");
    }

    commandDone(console);
}

// The pairing's message is clickable while the pairing runs.
static bool loginLinkActive(Console* console)
{
    return console->account && tic_account_login_active(console->account);
}
#endif

// Declare this here to resolve a cyclic dependency with COMMANDS_LIST.
static void tabCompleteHelp(TabCompleteData* data);

static const char HelpUsage[] = "help [<text>"
#define HELP_CMD_DEF(name, label) " " #name
#define HELP_PAGE_DEF(name, ...)  " " #name
    HELP_CMD_LIST(HELP_CMD_DEF) HELP_PAGE_LIST(HELP_PAGE_DEF)
#undef HELP_PAGE_DEF
#undef HELP_CMD_DEF
        "]";

// The alternatives below are separated by a space rather than glued with
// "|": the line needs somewhere to wrap, in the console and in the
// markdown tables of the /learn page, where one long run of names used to
// push the table past the page container.
#define SECTION_DEF(NAME, ...)      " " #NAME
#define EXPORT_CMD_DEF(name, label) #name " "
#define EXPORT_KEYS_DEF(name)       #name "=0 "
#define IMPORT_CMD_DEF(name)        #name " "
#define IMPORT_KEYS_DEF(key)        #key "=0 "

#if defined(CAN_ADDGET_FILE)
// clang-format off
#define ADDGET_FILE(macro) \
    macro("add", \
        NULL, \
        "Add a file to the Ticotico folder.", \
        NULL, \
        onAddCommand, \
        NULL, \
        NULL) \
 \
    macro("get", \
        NULL, \
        "Save a file out of the Ticotico folder.", \
        "get <file>", \
        onGetCommand, \
        tabCompleteFiles, \
        NULL)

// clang-format on
#else
#define ADDGET_FILE(macro)
#endif

// macro(name, alt, help, usage, handler, tab-complete for first param, for second param)
// The browser's command exists only where the browser does.
#if defined(BUILD_SURF)
// clang-format off
#define SURF_CMD(macro)                                                     \
    macro("surf", NULL, "Open carts browser.", NULL, onSurfCommand, NULL, NULL)
// clang-format on
#else
#define SURF_CMD(macro)
#endif

// The git screen's shortcuts, in the builds with libgit2.
#if defined(TIC_BUILD_WITH_GIT)
// clang-format off
#define GIT_CMD(macro)                                                                  \
    macro("git",                                                                        \
        NULL,                                                                           \
        "Open the git screen (ALT+7) and do it there. clone brings the cart of a "      \
        "repository, commit keeps a version, pull and push bring and send them. "       \
        "branch starts another line of versions, switch goes to one, and merge "        \
        "joins one to the line in use.",                                                \
        "git [clone <https address>, commit <message>, pull, push, branch <name>, "     \
        "switch <name>, merge <name>]",                                                 \
        onGitCommand,                                                                   \
        tabCompleteGit,                                                                 \
        NULL)
// clang-format on
#else
#define GIT_CMD(macro)
#endif

// The checker of the code editor runs a compiler that is not in the program.
#if defined(TIC_TYPECHECK)
// clang-format off
#define INSTALL_CMD(macro)                                                              \
    macro("install",                                                                    \
        NULL,                                                                           \
        "Download the TypeScript compiler, once, so that the code editor checks the "   \
        "types of a TypeScript cart. It takes 4 MB of network and 10 MB on the disk.",  \
        "install typescript",                                                           \
        onInstallCommand,                                                               \
        tabCompleteInstall,                                                             \
        NULL)
// clang-format on
#else
#define INSTALL_CMD(macro)
#endif

// The account commands are a native-build feature: the web IDE's own change
// decides between the pairing and the site session (shelf spec).
#if !defined(__EMSCRIPTEN__)
// clang-format off
#define ACCOUNT_CMDS(macro)                                                             \
    macro("login",                                                                      \
        NULL,                                                                           \
        "Sign in to your TIC-80 account.\n"                                            \
        "Open the printed page on a phone or a PC and approve the code.",               \
        NULL,                                                                           \
        onLoginCommand,                                                                 \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("logout",                                                                     \
        NULL,                                                                           \
        "Sign out of your TIC-80 account.",                                             \
        NULL,                                                                           \
        onLogoutCommand,                                                                \
        NULL,                                                                           \
        NULL)
// clang-format on
#else
// The web IDE signs in through the site: `login` opens the site's page, and
// the site's nav owns sign-out.
static void onWebLoginCommand(Console* console)
{
    // A home-screen app has its own cookie jar: a new window would sign in Safari, not the app.
    // clang-format off
    EM_ASM({
        if(navigator.standalone)
        {
            var next = location.pathname + location.search;
            location.assign('/signin?next=' + encodeURIComponent(next));
        }
        else
            window.open('/signin', '_blank');
    });
    // clang-format on
    printBack(console, "\nsign in on tic80.com\n");
    commandDone(console);
}

// clang-format off
#define ACCOUNT_CMDS(macro)                                                             \
    macro("login",                                                                      \
        NULL,                                                                           \
        "Sign in to tic80.com: open the site's sign-in page.",                          \
        NULL,                                                                           \
        onWebLoginCommand,                                                              \
        NULL,                                                                           \
        NULL)
// clang-format on
#endif

// clang-format off
#define COMMANDS_LIST(macro)                                                            \
    macro("help",                                                                       \
        NULL,                                                                           \
        "Show help info about commands/api/...",                                        \
        HelpUsage,                                                                      \
        onHelpCommand,                                                                  \
        tabCompleteHelp,                                                                \
        NULL)                                                                           \
                                                                                        \
    macro("exit",                                                                       \
        "quit",                                                                         \
        "Exit the application (Hotkey: CTRL+Q).",                                       \
        NULL,                                                                           \
        onExitCommand,                                                                  \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("edit",                                                                       \
        NULL,                                                                           \
        "Open cart editors (Hotkey: ESC or F1).",                                       \
        NULL,                                                                           \
        onEditCommand,                                                                  \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("new",                                                                        \
        NULL,                                                                           \
        "Creates a new `Hello World` cartridge.\n"                                      \
        "A header line can ask for another version of the language, like `-- lua: 5.5`" \
        " (what `new lua55` writes); `help version` lists the runtimes of this build.", \
        "new <$LANG_NAMES_SPACED$>",                                                    \
        onNewCommand,                                                                   \
        tabCompleteLanguages,                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("load",                                                                       \
        NULL,                                                                           \
        "Load cartridge from the local filesystem"                                      \
        "(there's no need to type the .tico extension).\n"                              \
        "It opens the .tic carts of TIC-80 too.\n"                                      \
        "You can also load just the section (sprites, map, screen etc)"                 \
        "from another cart.",                                                           \
        "load <cart> [code" TIC_SYNC_LIST(SECTION_DEF) "]",                             \
        onLoadCommand,                                                                  \
        tabCompleteFiles,                                                               \
        NULL)                                                                           \
                                                                                        \
    macro("save",                                                                       \
        NULL,                                                                           \
        "Save cartridge to the local filesystem (Hotkey: CTRL+S), use $LANG_EXTENSIONS$"\
        "cart extension to save it in text format (PRO feature).\n"                     \
        "Use .png file extension to save it as a png cart,\n"                           \
        "or .tic to open it in TIC-80.",                                                \
        "save <cart>",                                                                  \
        onSaveCommand,                                                                  \
        tabCompleteFiles,                                                               \
        NULL)                                                                           \
                                                                                        \
    macro("convert",                                                                    \
        NULL,                                                                           \
        "Make a .tico cart of a .tic one, which stays as it was.\n"                     \
        "Alone it converts the open cart,\n"                                            \
        "and `convert all` every .tic in the folder.",                                  \
        "convert [cart all]",                                                           \
        onConvertCommand,                                                               \
        tabCompleteConvert,                                                             \
        NULL)                                                                           \
                                                                                        \
    macro("project",                                                                \
        NULL,                                                                       \
        "Keep the cart in a folder of text files, to edit it in other programs too.\n"\
        "A folder with a cart opens. If there is none, it is made with the open cart.\n"\
        "SAVE writes in the folder, and `save <cart>` goes back to one file.",      \
        "project <folder>",                                                         \
        onProjectCommand,                                                           \
        tabCompleteDirs,                                                            \
        NULL)                                                                       \
                                                                                    \
    macro("backup",                                                                     \
        NULL,                                                                           \
        "List the open cart as it was before each save, the last 20.\n"                 \
        "With a number it opens that one, and nothing is saved until you say so.",      \
        "backup [number]",                                                              \
        onBackupCommand,                                                                \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("run",                                                                        \
        NULL,                                                                           \
        "Run current cart / project (Hotkey: CTRL+R).",                                 \
        NULL,                                                                           \
        onRunCommand,                                                                   \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("resume",                                                                     \
        NULL,                                                                           \
        "Resume last run cart / project. Reload game code\n"                            \
        "first if given reload as an argument.",                                        \
        "resume [reload]",                                                              \
        onResumeCommand,                                                                \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("eval",                                                                       \
        "=",                                                                            \
        "Run provided code within the console, "                                        \
        "useful for debugging and testing.\n"                                           \
        "\nTips\n"                                                                      \
        "- Use trace() to log the results. Eg: eval trace(2+2)\n"                       \
        "- The virtual machine should be launched first by "                            \
        "running a cart; otherwise it will output an empty string.",                    \
        NULL,                                                                           \
        onEvalCommand,                                                                  \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("dir",                                                                        \
        "ls",                                                                           \
        "Show list of local files.",                                                    \
        NULL,                                                                           \
        onDirCommand,                                                                   \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("cd",                                                                         \
        NULL,                                                                           \
        "Change directory.",                                                            \
        "\ncd <path>\ncd /\ncd ..",                                                     \
        onChangeDirectory,                                                              \
        tabCompleteDirs,                                                                \
        NULL)                                                                           \
                                                                                        \
    macro("mkdir",                                                                      \
        NULL,                                                                           \
        "Make a directory.",                                                            \
        "mkdir <name>",                                                                 \
        onMakeDirectory,                                                                \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("folder",                                                                     \
        NULL,                                                                           \
        "Open working directory in OS.",                                                \
        NULL,                                                                           \
        onFolderCommand,                                                                \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("export",                                                                     \
        NULL,                                                                           \
        "Export cart to HTML,\n"                                                        \
        "native build (win linux linuxarm mac macintel),\n"                                           \
        "export sprites/map/... as a .png image "                                       \
        "or export sfx and music to .wav files.",                                       \
        "\nexport [" EXPORT_CMD_LIST(EXPORT_CMD_DEF) "] "                            \
        "<file> [" EXPORT_KEYS_LIST(EXPORT_KEYS_DEF) "]" ,                           \
        onExportCommand,                                                                \
        tabCompleteExport,                                                              \
        tabCompleteFiles)                                                               \
                                                                                        \
    macro("import",                                                                     \
        NULL,                                                                           \
        "Import code/sprites/map/... from an external file.\n"                          \
        "While importing images, colors are merged to the "                             \
        "closest color of the palette.",                                                \
        "\nimport [" IMPORT_CMD_LIST(IMPORT_CMD_DEF) "] "                            \
        "<file> [" IMPORT_KEYS_LIST(IMPORT_KEYS_DEF) "]",                            \
        onImportCommand,                                                                \
        tabCompleteImport,                                                              \
        tabCompleteFiles)                                                               \
                                                                                        \
    macro("del",                                                                        \
        "rm",                                                                           \
        "Delete from the filesystem.",                                                  \
        "del <file folder>",                                                            \
        onDelCommand,                                                                   \
        tabCompleteFilesAndDirs,                                                        \
        NULL)                                                                           \
                                                                                        \
    macro("cls",                                                                        \
        "clear",                                                                        \
        "Clear console screen.",                                                        \
        NULL,                                                                           \
        onClsCommand,                                                                   \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("news",                                                                       \
        NULL,                                                                           \
        "Show what this version brought.\n"                                            \
        "`news all` shows the versions before too.",                                    \
        "news [all]",                                                                   \
        onNewsCommand,                                                                  \
        tabCompleteNews,                                                                \
        NULL)                                                                           \
                                                                                        \
    macro("demo",                                                                       \
        NULL,                                                                           \
        "Install demo carts to the current directory.",                                 \
        NULL,                                                                           \
        onInstallDemosCommand,                                                          \
        NULL,                                                                           \
        NULL)                                                                           \
                                                                                        \
    macro("config",                                                                     \
        NULL,                                                                           \
        "Edit system configuration cartridge.\n"                                        \
        "Use `reset` param to reset current configuration.\n"                           \
        "Use `default` to edit default cart template.",                                 \
        "config [reset default]",                                                       \
        onConfigCommand,                                                                \
        tabCompleteConfig,                                                              \
        NULL)                                                                           \
                                                                                        \
    SURF_CMD(macro)                                                                     \
                                                                                        \
    ACCOUNT_CMDS(macro)                                                                 \
                                                                                        \
    macro("wiki",                                                                       \
        NULL,                                                                           \
        "Open the wiki, which is inside the program: at a page, or at what it says "    \
        "of a word. In the code, ALT+H does it for the name under the caret.",          \
        "wiki [page or word]",                                                          \
        onWikiCommand,                                                                  \
        tabCompleteWiki,                                                                \
        NULL)                                                                           \
                                                                                        \
    GIT_CMD(macro)                                                                      \
    INSTALL_CMD(macro)                                                                  \
                                                                                        \
    macro("menu",                                                                       \
        NULL,                                                                           \
        "Show menu where you can setup video, sound and input options.",                \
        NULL,                                                                           \
        onGameMenuCommand,                                                              \
        NULL,                                                                           \
        NULL)                                                                           \
    ADDGET_FILE(macro)
// clang-format on

static struct Command
{
    const char* name;
    const char* alt;
    const char* help;
    const char* usage;
    void (*handler)(Console*);
    void (*tabComplete1)(TabCompleteData*);
    void (*tabComplete2)(TabCompleteData*);

} Commands[] =
    {
#define COMMANDS_DEF(name, alt, help, usage, handler, tabComplete1, tabComplete2) \
    {name, alt, help, usage, handler, tabComplete1, tabComplete2},
        COMMANDS_LIST(COMMANDS_DEF)
#undef COMMANDS_DEF
};

#undef SECTION_DEF
#undef EXPORT_CMD_DEF
#undef EXPORT_KEYS_DEF
#undef IMPORT_CMD_DEF
#undef IMPORT_KEYS_DEF

typedef struct Command Command;

// clang-format off
#define API_LIST(macro)         \
    TIC_CALLBACK_LIST(macro)    \
    TIC_API_LIST(macro)
// clang-format on

static struct ApiItem
{
    const char* name;
    const char* def;
    const char* help;
} Api[] =
    {
#define TIC_API_DEF(name, def, help, ...) {#name, def, help},
        API_LIST(TIC_API_DEF)
#undef TIC_API_DEF
};

typedef struct ApiItem ApiItem;

static void tabCompleteHelp(TabCompleteData* data)
{
#define HELP_CMD_DEF(name, label) addTabCompleteOption(data, #name);
    HELP_CMD_LIST(HELP_CMD_DEF)
#undef HELP_CMD_DEF

    for(s32 i = 0; i < COUNT_OF(Commands); i++)
    {
        addTabCompleteOption(data, Commands[i].name);
    }

    // git and project are commands too, and have their name above
    for(s32 i = 0; i < HELP_PAGES; i++)
    {
        bool command = false;

        for(s32 j = 0; j < COUNT_OF(Commands) && !command; j++)
            command = strcmp(Commands[j].name, HelpPages[i].name) == 0;

        if(!command)
            addTabCompleteOption(data, HelpPages[i].name);
    }

#define TIC_API_DEF(name, def, help, ...) addTabCompleteOption(data, #name);
    API_LIST(TIC_API_DEF)
#undef TIC_API_DEF

    finishTabComplete(data);
}

// The RAM/VRAM maps and the button/key tables, each defined ONCE. `help ram`
// and its siblings draw them as ASCII tables for the console, and `export
// help` writes the same rows as markdown for the website; the two outputs
// have to agree row for row, so a copy per output is a copy that drifts.
// Until 19.09 they were exactly that, and one pair had already drifted: the
// VRAM table's reserved row kept a trailing space on the console side only,
// which the markdown copy had lost.
//
// The address tables end in a sentinel holding the region's end address: a
// row's size is the distance to the next one, so the writers stop short of
// the last entry.

typedef struct
{
    s32 addr;
    const char* info;
} RamRow;
static const RamRow RamRows[] =
    {
        {0, "VRAM"},
        {offsetof(tic_ram, tiles), "TILES"},
        {offsetof(tic_ram, sprites), "SPRITES"},
        {offsetof(tic_ram, map), "MAP"},
        {offsetof(tic_ram, input.gamepads), "GAMEPADS"},
        {offsetof(tic_ram, input.mouse), "MOUSE"},
        {offsetof(tic_ram, input.keyboard), "KEYBOARD"},
        {offsetof(tic_ram, sfxpos), "SFX STATE"},
        {offsetof(tic_ram, registers), "SOUND REGISTERS"},
        {offsetof(tic_ram, sfx.waveforms), "WAVEFORMS"},
        {offsetof(tic_ram, sfx.samples), "SFX"},
        {offsetof(tic_ram, music.patterns.data), "MUSIC PATTERNS"},
        {offsetof(tic_ram, music.tracks.data), "MUSIC TRACKS"},
        {offsetof(tic_ram, music_state), "MUSIC STATE"},
        {offsetof(tic_ram, stereo), "STEREO VOLUME"},
        {offsetof(tic_ram, persistent), "PERSISTENT MEMORY"},
        {offsetof(tic_ram, flags), "SPRITE FLAGS"},
        {offsetof(tic_ram, font), "FONT"},
        {offsetof(tic_ram, font.params), "FONT PARAMS"},
        {offsetof(tic_ram, mapping), "BUTTONS MAPPING"},
        {offsetof(tic_ram, pcm), "PCM SAMPLES"},
        {offsetof(tic_ram, fontAlt), "ALT FONT"},
        {offsetof(tic_ram, fontAlt.params), "ALT FONT PARAMS"},
        {offsetof(tic_ram, free), "** RESERVED **"},
        {TIC_RAM_SIZE, "VPU REGISTERS"},
        {TIC_RAM_SIZE + 64, "VPU BATCHES"},
        {TIC_RAM_SIZE + 0x10000, ""},
};

static const RamRow VRamRows[] =
    {
        {offsetof(tic_ram, vram.screen), "SCREEN"},
        {offsetof(tic_ram, vram.palette), "PALETTE"},
        {offsetof(tic_ram, vram.mapping), "PALETTE MAP"},
        {offsetof(tic_ram, vram.vars), "BORDER COLOR"},
        {offsetof(tic_ram, vram.vars.offset), "SCREEN OFFSET"},
        {offsetof(tic_ram, vram.vars.cursor), "MOUSE CURSOR"},
        {offsetof(tic_ram, vram.blit), "BLIT SEGMENT"},
        {offsetof(tic_ram, vram.reserved), "... (reserved)"},
        {TIC_VRAM_SIZE, ""},
};

// One entry per action, in P1 order; players 2-4 follow at +8 per player.
static const char* ButtonActions[] = {"UP", "DOWN", "LEFT", "RIGHT", "A", "B", "X", "Y"};

// The RAM/VRAM tables share one 37-column layout: 7 / 19 / 7, a cell a glyph.
// The pieces are the collection's double-line characters, so the source shows
// the table; the cells are 11-21.
static char* boxRepeat(char* ptr, const char* piece, s32 count)
{
    const size_t size = strlen(piece);

    while(count--)
    {
        memcpy(ptr, piece, size);
        ptr += size;
    }

    return ptr;
}

static char* boxRule(char* ptr, const char* left, const char* fill, const char* join, const char* right)
{
    ptr = boxRepeat(ptr, left, 1);
    ptr = boxRepeat(ptr, fill, 7);
    ptr = boxRepeat(ptr, join, 1);
    ptr = boxRepeat(ptr, fill, 19);
    ptr = boxRepeat(ptr, join, 1);
    ptr = boxRepeat(ptr, fill, 7);
    return boxRepeat(ptr, right, 1);
}

static s32 createRamTable(char* buf)
{
    char* ptr = buf;

    *ptr++ = '\n';
    ptr = boxRule(ptr, "╔", "═", "═", "╗");
    ptr += sprintf(ptr, "\n║    96KB RAM + 64KB vVPU LAYOUT    ║");
    *ptr++ = '\n';
    ptr = boxRule(ptr, "╠", "═", "╦", "╣");
    ptr += sprintf(ptr, "\n║ ADDR  ║ INFO              ║ BYTES ║");
    *ptr++ = '\n';
    ptr = boxRule(ptr, "╠", "═", "╬", "╣");

    for(const RamRow *row = RamRows, *end = row + COUNT_OF(RamRows) - 1; row < end; row++)
        ptr += sprintf(ptr, "\n║ %05X ║ %-17s ║ %-5i ║", row->addr, row->info, (row + 1)->addr - row->addr);

    *ptr++ = '\n';
    ptr = boxRule(ptr, "╚", "═", "╩", "╝");
    *ptr++ = '\n';
    *ptr = '\0';

    return (s32)(ptr - buf);
}

static s32 createVRamTable(char* buf)
{
    char* ptr = buf;

    *ptr++ = '\n';
    ptr = boxRule(ptr, "╔", "═", "═", "╗");
    ptr += sprintf(ptr, "\n║          16KB VRAM LAYOUT         ║");
    *ptr++ = '\n';
    ptr = boxRule(ptr, "╠", "═", "╦", "╣");
    ptr += sprintf(ptr, "\n║ ADDR  ║ INFO              ║ BYTES ║");
    *ptr++ = '\n';
    ptr = boxRule(ptr, "╠", "═", "╬", "╣");

    for(const RamRow *row = VRamRows, *end = row + COUNT_OF(VRamRows) - 1; row < end; row++)
        ptr += sprintf(ptr, "\n║ %05X ║ %-17s ║ %-5i ║", row->addr, row->info, (row + 1)->addr - row->addr);

    *ptr++ = '\n';
    ptr = boxRule(ptr, "╚", "═", "╩", "╝");
    *ptr++ = '\n';
    *ptr = '\0';

    return (s32)(ptr - buf);
}

static s32 createKeysTable(char* buf)
{
    char* ptr = buf;
    ptr += sprintf(ptr, "\n+----+------------+ +----+------------+"
                        "\n|CODE|    KEY     | |CODE|    KEY     |"
                        "\n+----+------------+ +----+------------+");

    for(const HelpKey *row = HelpKeys, *alt = row + HELP_KEYS / 2, *end = alt; row != end; ++row, ++alt)
    {
        ptr += sprintf(ptr, "\n| %2d | %-11s| | %2d | %-11s|", row->code, row->key, alt->code, alt->key);
    }

    ptr += sprintf(ptr, "\n+----+------------+ +----+------------+\n");

    return (s32)(ptr - buf);
}

static s32 createButtonsTable(char* buf)
{
    char* ptr = buf;
    ptr += sprintf(ptr, "\n+--------+----+----+----+----+"
                        "\n| ACTION | P1 | P2 | P3 | P4 |"
                        "\n+--------+----+----+----+----+");

    int id = 0;
    for(const char **it = ButtonActions, **end = it + COUNT_OF(ButtonActions); it < end; ++it, ++id)
        ptr += sprintf(ptr, "\n| %6s | %2d | %2d | %2d | %2d |", *it, id, id + 8, id + 16, id + 24);

    ptr += sprintf(ptr, "\n+--------+----+----+----+----+\n");

    return (s32)(ptr - buf);
}

static s32 createRamTableMd(char* buf)
{
    char* ptr = buf;
    ptr += sprintf(ptr, "\n### RAM layout (96KB, and the 64KB of the vVPU)\n\n| ADDR | INFO | BYTES |\n|---|---|---|\n");

    for(const RamRow *row = RamRows, *end = row + COUNT_OF(RamRows) - 1; row < end; row++)
        ptr += sprintf(ptr, "| %05X | %s | %i |\n", row->addr, row->info, (row + 1)->addr - row->addr);

    return (s32)(ptr - buf);
}

static s32 createVRamTableMd(char* buf)
{
    char* ptr = buf;
    ptr += sprintf(ptr, "\n### VRAM layout (16KB)\n\n| ADDR | INFO | BYTES |\n|---|---|---|\n");

    for(const RamRow *row = VRamRows, *end = row + COUNT_OF(VRamRows) - 1; row < end; row++)
        ptr += sprintf(ptr, "| %05X | %s | %i |\n", row->addr, row->info, (row + 1)->addr - row->addr);

    return (s32)(ptr - buf);
}

static s32 createButtonsTableMd(char* buf)
{
    char* ptr = buf;
    ptr += sprintf(ptr, "\n| ACTION | P1 | P2 | P3 | P4 |\n|---|---|---|---|---|\n");

    int id = 0;
    for(const char **it = ButtonActions, **end = it + COUNT_OF(ButtonActions); it < end; ++it, ++id)
        ptr += sprintf(ptr, "| %s | %d | %d | %d | %d |\n", *it, id, id + 8, id + 16, id + 24);

    return (s32)(ptr - buf);
}

static s32 createKeysTableMd(char* buf)
{
    char* ptr = buf;
    ptr += sprintf(ptr, "\n| CODE | KEY | CODE | KEY |\n|---|---|---|---|\n");

    for(const HelpKey *row = HelpKeys, *alt = row + HELP_KEYS / 2, *end = alt; row != end; ++row, ++alt)
        ptr += sprintf(ptr, "| %d | %s | %d | %s |\n", row->code, row->key, alt->code, alt->key);

    return (s32)(ptr - buf);
}

static void printMdCell(char** ptr, const char* str)
{
    // Write a markdown table cell: substitute the $LANG_...$ tokens first,
    // then escape | and collapse newlines to spaces or, before an item of a
    // list, to <br> (a cell can't span lines). The escaping has to see the real text and not the token: a
    // value carrying a pipe, written after this loop, would split the row
    // and drop everything past it.
    // The fill reference is a console topic in the source and a section link
    // in the document.
    char* linked = strstr(str, "$FILL_PATTERNS$")
                       ? str_replace(str, "$FILL_PATTERNS$", "[Fill patterns](#fill-patterns)")
                       : NULL;
    const char* source = linked ? linked : str;

    char* replaced = strchr(source, '$') ? replaceHelpTokens(source) : NULL;
    const char* text = replaced ? replaced : source;

    for(const char* c = text; *c; ++c)
    {
        if(*c == '|')
            *(*ptr)++ = '\\', *(*ptr)++ = '|';
        else if(*c == '\n' && c[1] == '-') // an item of a list
            *ptr += sprintf(*ptr, "<br>");
        else if(*c == '\n')
            *(*ptr)++ = ' ';
        else
            *(*ptr)++ = *c;
    }

    free(replaced);
    free(linked);
}

typedef struct
{
    const char* coverage;
    const char* mask;
} FillMask;

// One list for the console topic and the document table.
static const FillMask FillMasks[] =
    {
#define FILL_MASK_ROW(coverage, mask) {coverage, mask},
        TIC_API_FILL_MASKS(FILL_MASK_ROW)
#undef FILL_MASK_ROW
};

// A page of the help: its code, the lines that start with two spaces, goes in a
// fence, and the rest is markdown as it is.
static s32 createPageMd(char* buf, const HelpPage* page)
{
    char* ptr = buf;
    bool code = false;

    ptr += sprintf(ptr, "\n### %s: %s\n\n", page->name, page->about);

    for(const char* line = page->text; *line;)
    {
        const s32 size = (s32)strcspn(line, "\n");
        const bool indented = strncmp(line, "  ", 2) == 0;

        if(indented != code)
            ptr += sprintf(ptr, "```\n");

        code = indented;
        ptr += sprintf(ptr, "%.*s\n", indented ? size - 2 : size, indented ? line + 2 : line);
        line += size + (line[size] == '\n');
    }

    if(code)
        ptr += sprintf(ptr, "```\n");

    return (s32)(ptr - buf);
}

char* console_reference(void)
{
    char *buf = malloc(2 * TIC_BANK_SIZE), *ptr = buf;

    ptr += sprintf(ptr, "# " TIC_NAME_FULL "\n" TIC_RELEASE "\n" TIC_COPYRIGHT "\n");

    ptr += sprintf(ptr, "\n## Table of Contents\n\n");
    ptr += sprintf(ptr, "- [Welcome](#welcome)\n- [Specification](#specification)\n- [Console commands](#console-commands)\n- [API functions](#api-functions)\n- [Fill patterns](#fill-patterns)\n- [Guides](#guides)\n- [Button IDs](#button-ids)\n- [Key IDs](#key-ids)\n- [Startup options](#startup-options)\n- [Hotkeys](#hotkeys)\n- [Terms of Use](#terms-of-use)\n- [Privacy Policy](#privacy-policy)\n- [MIT License](#mit-license)\n");

    ptr += sprintf(ptr, "\n## Welcome\n%s\n", WelcomeText);

    ptr += sprintf(ptr, "\n## Specification\n\n| | |\n|---|---|\n");
    FOR(const struct SpecRow*, row, SpecText1)
    {
        ptr += sprintf(ptr, "| **%s** | ", row->section);
        printMdCell(&ptr, row->info); // "64KB of $LANG_NAMES$." is a cell like any other
        ptr += sprintf(ptr, " |\n");
    }

    ptr += createRamTableMd(ptr);
    ptr += createVRamTableMd(ptr);

    ptr += sprintf(ptr, "\n## Console commands\n\n| Command | Description | Usage |\n|---|---|---|\n");
    FOR(const Command*, cmd, Commands)
    {
        ptr += sprintf(ptr, "| `");
        printMdCell(&ptr, cmd->name);
        ptr += sprintf(ptr, "` | ");
        printMdCell(&ptr, cmd->help);
        ptr += sprintf(ptr, " | `");
        printMdCell(&ptr, cmd->usage ? cmd->usage : cmd->name);
        ptr += sprintf(ptr, "` |\n");
    }
#if !defined(CAN_ADDGET_FILE)
    // The platform-only commands are documented here even where they do not
    // exist: the released learn.md is generated by a desktop build.
    ptr += sprintf(ptr, "\nThe web player and the Android app also have `add <file>` to bring a file into the Ticotico folder and `get <file>` to save one out.\n");
#endif

    ptr += sprintf(ptr, "\n## API functions\n\n| Function | Description |\n|---|---|\n");
    FOR(const ApiItem*, api, Api)
    {
        ptr += sprintf(ptr, "| `");
        printMdCell(&ptr, api->def);
        ptr += sprintf(ptr, "` | ");
        printMdCell(&ptr, api->help);
        ptr += sprintf(ptr, " |\n");
    }

    ptr += sprintf(ptr, "\n## Fill patterns\n\n%s\n\nOrdered-dither masks by coverage:\n\n| Coverage | Mask |\n|---|---|\n", TIC_API_FILL_HELP);

    FOR(const FillMask*, row, FillMasks)
    {
        ptr += sprintf(ptr, "| %s | `%s` |\n", row->coverage, row->mask);
    }

    ptr += sprintf(ptr, "\n## Guides\n");

    for(s32 i = 0; i < HELP_PAGES; i++)
        ptr += createPageMd(ptr, &HelpPages[i]);

    ptr += sprintf(ptr, "\n## Button IDs\n");
    ptr += createButtonsTableMd(ptr);

    ptr += sprintf(ptr, "\n## Key IDs\n");
    ptr += createKeysTableMd(ptr);

    ptr += sprintf(ptr, "\n## Startup options\n\n| Option | Description |\n|---|---|\n");
    FOR(const struct StartupOption*, opt, StartupOptions)
    {
        ptr += sprintf(ptr, "| `--%s` | ", opt->name);
        printMdCell(&ptr, opt->help);
        ptr += sprintf(ptr, " |\n");
    }

    // The hotkeys were fixed-width text in code blocks in the old export;
    // the rewrite that turned the other lists into tables dropped them
    // instead of converting them, which took the whole keyboard reference
    // out of the document (and out of the released learn.md).
    ptr += sprintf(ptr, "\n## Hotkeys\n");
    // clang-format off
    #define HOTKEYS_TABLE(title, rowtype, rows)                                            \
            ptr += sprintf(ptr, "\n### " title "\n\n| Keys | Description |\n|---|---|\n"); \
            FOR(const struct rowtype*, row, rows)                                          \
            {                                                                              \
                ptr += sprintf(ptr, "| `");                                                \
                printMdCell(&ptr, row->section);                                           \
                ptr += sprintf(ptr, "` | ");                                               \
                printMdCell(&ptr, row->info);                                              \
                ptr += sprintf(ptr, " |\n");                                               \
            }
    // clang-format on
    HOTKEYS_TABLE("General", HotkeysRowGeneral, HotkeysTextGeneral)
    HOTKEYS_TABLE("Navigation", HotkeysRowNavigation, HotkeysTextNavigation)
    HOTKEYS_TABLE("Code Editor", HotkeysRowCodeEditor, HotkeysTextCodeEditor)
    HOTKEYS_TABLE("Sprite Editor", HotkeysRowSpriteEditor, HotkeysTextSpriteEditor)
    HOTKEYS_TABLE("Map Editor", HotkeysRowMapEditor, HotkeysTextMapEditor)
    HOTKEYS_TABLE("SFX Editor", HotkeysRowSFXEditor, HotkeysTextSFXEditor)
    HOTKEYS_TABLE("Music Editor", HotkeysRowMusicEditor, HotkeysTextMusicEditor)
#undef HOTKEYS_TABLE

    ptr += sprintf(ptr, "\n%s\n\n%s", TermsText, LicenseText);

    // The cells that can carry a token go through printMdCell, which
    // replaces it before escaping the text; this pass covers the prose
    // sections and any cell still written raw. It is a no-op for the
    // document as it stands.
    char* text = replaceHelpTokens(buf);
    free(buf);
    return text;
}

static void onExport_help(Console* console, const char* param, const char* name, ExportParams params)
{
    (void)param;
    (void)params;
    const char* filename = getFilename(name, ".md");
    char* text = console_reference();

    onFileExported(console, filename, saveWorkingFile(console, filename, text, (s32)strlen(text)));
    free(text);
}

TabCompleteData newTabCompleteData(Console* console, char* incompleteWord)
{
    TabCompleteData data = {console, .incompleteWord = incompleteWord};
    data.options = malloc(CONSOLE_OPTIONS_SIZE);
    data.commonPrefix = malloc(CONSOLE_OPTIONS_SIZE);
    data.options[0] = '\0';
    data.commonPrefix[0] = '\0';

    return data;
}

static void processConsoleTab(Console* console)
{
    char* input = console->input.text;
    char* param = strchr(input, ' ');

    if(param)
    {
        // Tab-complete command's parameters.
        param++;
        char* secondParam = strchr(param, ' ');
        if(secondParam)
            secondParam++;

        for(s32 i = 0; i < COUNT_OF(Commands); i++)
        {
            s32 commandLen = (s32)(param - input - 1);
            bool commandMatches = ((s32)strlen(Commands[i].name) == commandLen &&
                                   strncmp(Commands[i].name, input, commandLen) == 0) ||
                                  (Commands[i].alt &&
                                   (s32)strlen(Commands[i].alt) == commandLen &&
                                   strncmp(Commands[i].alt, input, commandLen) == 0);

            if(commandMatches)
            {
                if(secondParam)
                {
                    if(Commands[i].tabComplete2)
                    {
                        TabCompleteData data = newTabCompleteData(console, secondParam);
                        Commands[i].tabComplete2(&data);
                    }
                }
                else
                {
                    if(Commands[i].tabComplete1)
                    {
                        TabCompleteData data = newTabCompleteData(console, param);
                        Commands[i].tabComplete1(&data);
                    }
                }
            }
        }
    }
    else
    {
        // Tab-complete commands.
        TabCompleteData data = newTabCompleteData(console, input);
        for(s32 i = 0; i < COUNT_OF(Commands); i++)
        {
            addTabCompleteOption(&data, Commands[i].name);
            if(Commands[i].alt)
                addTabCompleteOption(&data, Commands[i].alt);
        }
        finishTabComplete(&data);
    }
    scrollConsole(console);
}

static bool printUsage(Console* console, const char* command)
{
    FOR(const Command*, cmd, Commands)
    {
        if(strcmp(command, cmd->name) == 0 || (cmd->alt && strcmp(command, cmd->alt) == 0))
        {
            consolePrint(console, "\n---=== COMMAND ===---\n", tic_color_green);
            char* helpReplaced = replaceHelpTokens(cmd->help);
            printBack(console, helpReplaced);
            free(helpReplaced);

            if(cmd->usage)
            {
                printFront(console, "\n\nusage: ");
                char* usageReplaced = replaceHelpTokens(cmd->usage);
                printBack(console, usageReplaced);
                free(usageReplaced);
            }

            printLine(console);
            return true;
        }
    }

    return false;
}

static bool printApi(Console* console, const char* param)
{
    FOR(const ApiItem*, api, Api)
    {
        if(strcmp(param, api->name) == 0)
        {
            printLine(console);
            consolePrint(console, "---=== API ===---\n", tic_color_blue);
            consolePrint(console, api->def, tic_color_light_blue);
            printFront(console, "\n\n");

            char* helpReplaced = replaceHelpTokens(api->help);
            printBack(console, helpReplaced);
            free(helpReplaced);

            printLine(console);
            return true;
        }
    }

    return false;
}

#define STRBUF_SIZE(name, ...) +STRLEN(#name) + STRLEN(Sep)

static void onHelp_api(Console* console)
{
    consolePrint(console, "\nAPI functions:\n", tic_color_blue);
    {
        const char Sep[] = " ";

        // calc buf size on compile time
        char buf[API_LIST(STRBUF_SIZE) + 1] = {[0] = 0};

        FOR(const ApiItem*, api, Api)
        strcat(buf, api->name), strcat(buf, Sep);

        printBack(console, buf);
    }

    // They are of the language, or of the vVPU's: no name fits them all.
    consolePrint(console, "\n\nOther files and vectors:\n", tic_color_blue);
    printBack(console, "require, import, io and readFile read the cart's other files: `help files`. vec, Vec and Batch make vectors, and the drawing functions take one in the place of x and y: `help vpu`.\n");
}

static void onHelp_commands(Console* console)
{
    consolePrint(console, "\nConsole commands:\n", tic_color_green);
    {
        const char Sep[] = " ";

        // calc buf size on compile time
        char buf[COMMANDS_LIST(STRBUF_SIZE) + 1] = {[0] = 0};

        FOR(const Command*, cmd, Commands)
        strcat(buf, cmd->name), strcat(buf, Sep);

        printBack(console, buf);
    }
}

#undef STRBUF_SIZE

static void onHelp_fill(Console* console)
{
    consolePrint(console, "\nFill patterns:\n", tic_color_blue);
    printBack(console, TIC_API_FILL_HELP);

    consolePrint(console, "\nOrdered-dither masks by coverage:\n", tic_color_blue);

    FOR(const FillMask*, row, FillMasks)
    {
        char buf[32];
        sprintf(buf, "%-7s %s\n", row->coverage, row->mask);
        printBack(console, buf);
    }

    printLine(console);
}

static void printTable(Console* console, const char* text)
{
#ifndef BAREMETALPI
    printf("%s", text);
#endif

    for(const char* ptr = text; *ptr;)
    {
        char symbol = 0;
        u32 codepoint = 0;
        const s32 length = consoleCell(ptr, &symbol, &codepoint);
        ptr += length;

        scrollConsole(console);

        if(codepoint == '\n')
            nextLine(console);
        else
        {
            u8 color = CONSOLE_FRONT_TEXT_COLOR;

            // The collection's double-line box cells.
            if(symbol >= 11 && symbol <= 21)
                color = tic_color_dark_grey;

            setSymbol(console, symbol, color, cursorOffset(console));

            console->cursor.pos.x++;

            if(console->cursor.pos.x >= CONSOLE_BUFFER_WIDTH)
                nextLine(console);
        }
    }
}

static void onHelp_ram(Console* console)
{
    char buf[2048];
    createRamTable(buf);
    printTable(console, buf);
}

static const char* getLangRuntimeVersion(const tic_script* script)
{
    if(script)
        FOREACH_VERSION(it)
    if(it->script && strcmp(script->name, it->script) == 0)
        return it->version;

    return "unknown";
}

static void onHelp_vram(Console* console)
{
    char buf[2048];
    createVRamTable(buf);
    printTable(console, buf);
}

static void onHelp_keys(Console* console)
{
    char buf[4096];
    createKeysTable(buf);
    printTable(console, buf);
}

static void onHelp_buttons(Console* console)
{
    char buf[1024];
    createButtonsTable(buf);
    printTable(console, buf);
}

static void onHelp_version(Console* console)
{
    char buf[TICNAME_MAX];

    consolePrint(console, "\n" TIC_NAME " " TIC_RELEASE "\n" TIC_BASED_ON " " TIC_BASE_VERSION, CONSOLE_BACK_TEXT_COLOR);
    printBack(console, "\nlanguage runtimes:\n");

    FOREACH_LANG(script)
    {
        // %-10s: the widest name is "miniscript"; a narrower field pushes
        // its version out of the column the others line up in
        sprintf(buf, " %-10s %s\n", script->name, getLangRuntimeVersion(script));
        printBack(console, buf);
    }
}

static void onHelp_spec(Console* console)
{
    printLine(console);

    char buf[TICNAME_MAX];

    FOR(const struct SpecRow*, row, SpecText1)
    {
#define OFFSET 8
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }
}

static void onHelp_hotkeys(Console* console)
{
    printLine(console);

    char buf[TICNAME_MAX];

    printFront(console, "\nGeneral:\n");
    FOR(const struct HotkeysRowGeneral*, row, HotkeysTextGeneral)
    {
#define OFFSET 14
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }

    printFront(console, "\nNavigation:\n");
    FOR(const struct HotkeysRowNavigation*, row, HotkeysTextNavigation)
    {
#define OFFSET 17
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }

    printFront(console, "\nCode Editor:\n");
    FOR(const struct HotkeysRowCodeEditor*, row, HotkeysTextCodeEditor)
    {
#define OFFSET 19
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }

    printFront(console, "\nSprite Editor:\n");
    FOR(const struct HotkeysRowSpriteEditor*, row, HotkeysTextSpriteEditor)
    {
#define OFFSET 9
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }

    printFront(console, "\nMap Editor:\n");
    FOR(const struct HotkeysRowMapEditor*, row, HotkeysTextMapEditor)
    {
#define OFFSET 11
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }

    printFront(console, "\nSFX Editor:\n");
    FOR(const struct HotkeysRowSFXEditor*, row, HotkeysTextSFXEditor)
    {
#define OFFSET 14
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }

    printFront(console, "\nMusic Editor:\n");
    FOR(const struct HotkeysRowMusicEditor*, row, HotkeysTextMusicEditor)
    {
#define OFFSET 14
        char* rowReplaced = replaceHelpTokens(row->info);
        sprintf(buf, "%-" DEF2STR(OFFSET) "s%s\n", row->section, rowReplaced);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET);
        free(rowReplaced);
#undef OFFSET
    }
}

static void onHelp_welcome(Console* console)
{
    printLine(console);
    printBack(console, WelcomeText);
}

static void onHelp_startup(Console* console)
{
    char buf[TICNAME_MAX];
    printFront(console, "\nStartup options:\n");
    FOR(const struct StartupOption*, opt, StartupOptions)
    {
#define OFFSET 12
#define PREFIX "--"
        sprintf(buf, PREFIX "%-" DEF2STR(OFFSET) "s%s\n", opt->name, opt->help);
        consolePrintOffset(console, buf, tic_color_grey, OFFSET + STRLEN(PREFIX));
#undef PREFIX
#undef OFFSET
    }
}

static void onHelp_terms(Console* console)
{
    printLine(console);
    printBack(console, TermsText);
}

static void onHelp_license(Console* console)
{
    printLine(console);
    printBack(console, LicenseText);
}

static void onHelpCommand(Console* console)
{
    if(console->desc->count)
    {
        const char* param = console->desc->params->key;
        bool foundTopic = false;

        if(printUsage(console, param))
        {
            foundTopic = true;
        }
        if(printApi(console, param))
        {
            foundTopic = true;
        }

        static const struct Handler
        {
            const char* cmd;
            void (*handler)(Console*);
        } Handlers[] =
            {
#define HELP_CMD_DEF(name, label) {#name, onHelp_##name},
                HELP_CMD_LIST(HELP_CMD_DEF)
#undef HELP_CMD_DEF
            };

        FOR(const struct Handler*, ptr, Handlers)
        if(strcmp(ptr->cmd, param) == 0)
        {
            foundTopic = true;
            ptr->handler(console);
            break;
        }

        for(s32 i = 0; i < HELP_PAGES; i++)
            if(strcmp(HelpPages[i].name, param) == 0)
            {
                foundTopic = true;
                printLine(console);
                printBack(console, HelpPages[i].text);
                break;
            }

        if(!foundTopic)
        {
            printError(console, "\nunknown topic: ");
            printError(console, param);
        }
    }
    else
    {
        printFront(console, "\n\nhelp <text>");
        printBack(console, " explains a command, a function of the API or one of these:\n\n");

        for(s32 i = 0; i < HELP_PAGES; i++)
        {
            printFront(console, HelpPages[i].name);
            printBack(console, " ");
        }

        printBack(console, "\n\n"
#define HELP_CMD_DEF(name, label) #name " "
                  HELP_CMD_LIST(HELP_CMD_DEF));
#undef HELP_CMD_DEF

        printBack(console, "\n\ntype ");
        printFront(console, "help commands");
        printBack(console, " to show commands");

        printBack(console, "\n\npress ");
        printFront(console, "ESC");
        printBack(console, " to switch editor/console\n");
    }

    commandDone(console);
}

static CommandDesc parseCommand(const char* input)
{
    CommandDesc desc = {.src = strdup(input),
                        .command = strdup(input)};

    // the first token is the command's own name: tic_strtok_r keeps the rest
    char* save = NULL;
    tic_strtok_r(desc.command, " ", &save);

    char* token;

    while((token = tic_strtok_r(NULL, " ", &save)))
    {
        desc.params = realloc(desc.params, ++desc.count * sizeof *desc.params);
        desc.params[desc.count - 1].key = token;
    }

    char* value = NULL;

    for(struct Param *it = desc.params, *end = it + desc.count; it < end; it++)
    {
        if(strcmp(it->key, "=") == 0) continue;

        it->key = tic_strtok_r(it->key, "=", &value);
        it->val = tic_strtok_r(NULL, "=", &value);
    }

    return desc;
}

static void processCommand(Console* console, const char* text)
{
    console->active = false;

    *console->desc = parseCommand(text);

    if(console->desc->command)
    {
        const char* command = console->desc->command;

        FOR(const Command*, cmd, Commands)
        if(casecmp(console->desc->command, cmd->name) == 0 ||
           (cmd->alt && casecmp(console->desc->command, cmd->alt) == 0))
        {
            cmd->handler(console);
            command = NULL;
            break;
        }

        if(command)
        {
            printLine(console);
            printError(console, "unknown command: ");
            printError(console, command);
            commandDone(console);
        }
    }
    else
        commandDone(console);
}

#define CONSOLE_HISTORY_MAX 100
static const char HistoryPath[] = TIC_LOCAL "history.txt";

static void fillHistory(Console* console)
{
    if(console->history.index < console->history.lines.count)
    {
        const s32 offset = (s32)(console->input.text - console->text);
        const s32 room = CONSOLE_BUFFER_SIZE - offset - 1;

        // The recall at the buffer's end carries only the room left.
        if(room > 0)
        {
            const char* item = console->history.lines.items[console->history.index];
            const s32 size = MIN((s32)strlen(item), room);

            console->input.pos = 0;
            memset(console->input.text, '\0', strlen(console->input.text));

            memcpy(console->input.text, item, size);
            console->input.text[size] = '\0';
            memset(console->color + offset, CONSOLE_INPUT_COLOR, size);
            processConsoleEnd(console);
        }
    }
}

static void onHistoryUp(Console* console)
{
    if(console->history.index > 0)
    {
        console->history.index--;
        fillHistory(console);
    }
}

static void onHistoryDown(Console* console)
{
    if(console->history.index < console->history.lines.count - 1)
    {
        console->history.index++;
        fillHistory(console);
    }
    else
    {
        console->history.index = console->history.lines.count;
        memset(console->input.text, '\0', strlen(console->input.text));
        processConsoleEnd(console);
    }
}

// A command may carry a password, `git clone https://name:password@site`: it
// stays in this run and never goes to the file.
static bool keepInHistory(const char* command)
{
    const char* site = strstr(command, "://");

    return !site || site[STRLEN("://") + strcspn(site + STRLEN("://"), "@/ ")] != '@';
}

static void appendHistory(Console* console, const char* value)
{
    Lines* lines = &console->history.lines;

    if(!lines->count || strcmp(lines->items[lines->count - 1], value) != 0)
    {
        lines_add(lines, value, CONSOLE_HISTORY_MAX);
        lines_save(lines, console->fs, HistoryPath, keepInHistory);
    }

    console->history.index = lines->count;
}

static void processConsoleCommand(Console* console)
{
    size_t commandSize = strlen(console->input.text);

    if(commandSize)
    {
        printf("%s", console->input.text);
        appendHistory(console, console->input.text);
        processCommand(console, console->input.text);
    }
    else
        commandDone(console);
}

static void error(Console* console, const char* info)
{
    const char* text = info ? info : "unknown error";
    const tic_script* script = tic_get_script(console->tic);
    const s32 line = script->errorLine ? script->errorLine(console->tic, text) : 0;

    console->errors.line = line;

    if(line > 0)
    {
        if(console->errors.count == COUNT_OF(console->errors.items))
        {
            memmove(console->errors.items, console->errors.items + 1,
                    sizeof(ConsoleErrorLink) * (COUNT_OF(console->errors.items) - 1));
            console->errors.count--;
            console->errors.hover = -1;
        }

        const s32 index = console->errors.count++;

        console->errors.items[index] = (ConsoleErrorLink){.block = CONSOLE_ERROR_UNSET, .line = line};
        console->errors.capture.line = line;
        console->errors.capture.index = index;

        consolePrint(console, text, CONSOLE_ERROR_TEXT_COLOR);

        // A scroll during the print may have dropped older links and moved
        // this one down in the array.
        const s32 capture = console->errors.capture.index;

        if(capture >= 0)
        {
            ConsoleErrorLink* link = &console->errors.items[capture];

            if(link->block != CONSOLE_ERROR_UNSET)
            {
                if(link->block < 0)
                    link->block = 0;

                link->size = cursorOffset(console) - link->block;

                if(link->size <= 0)
                    console->errors.count--;
            }
            else
                console->errors.count--;
        }
    }
    else
        consolePrint(console, text, CONSOLE_ERROR_TEXT_COLOR);

    console->errors.capture.line = 0;
    console->errors.capture.index = -1;

    commandDone(console);
}

static void trace(Console* console, const char* text, u8 color)
{
    consolePrint(console, text, color);
    commandDone(console);
}

static void setScroll(Console* console, s32 val)
{
    if(console->scroll.pos != val)
    {
        console->scroll.pos = MIN(CLAMP(val, 0, console->cursor.pos.y), CONSOLE_BUFFER_ROWS - CONSOLE_BUFFER_HEIGHT);
    }
}

#if CAN_OPEN_URL
// The banner's rows, and the blank one under them where the notice goes.
enum
{
    ReleaseRow = 4
};

// The answer is a list with the newest version in it, which a tag names as
// ticotico-2026.12.26-8ff60bc. A version's time is its commit's, like the one
// this build carries, so the two are the same for the version itself and a
// build made after it is not told to go back.
static void onReleaseGet(const net_get_data* data)
{
    static const char Prefix[] = "ticotico-";

    if(data->type != net_get_done || !data->done.data)
        return;

    Console* console = (Console*)data->calldata;

    // The answer is a list, and the parser reads an object.
    static const char Open[] = "{\"releases\":";
    const s32 size = (s32)STRLEN(Open) + data->done.size + 1;
    char* json = malloc(size);

    if(!json)
        return;

    memcpy(json, Open, STRLEN(Open));
    memcpy(json + STRLEN(Open), data->done.data, data->done.size);
    json[size - 1] = '}';

    // GitHub orders the versions of one day by their names, which end in a
    // commit: the newest is the one of the latest time, wherever it is.
    char newest[TICNAME_MAX] = TIC_VERSION_TIME;
    char date[11] = {0};
    char hash[8] = {0};

    const s32 list = json_parse(json, size) ? json_array("releases", 0) : 0;
    const s32 count = list ? json_array_size(list) : 0;

    for(s32 i = 0; i < count; i++)
    {
        const s32 item = json_array_item(list, i);
        char tag[TICNAME_MAX] = {0};
        char time[TICNAME_MAX] = {0};
        char tagDate[sizeof date] = {0};
        char tagHash[sizeof hash] = {0};

        if(json_has("tag_name", item) && json_string("tag_name", item, tag, sizeof tag) &&
           json_has("created_at", item) && json_string("created_at", item, time, sizeof time) &&
           strncmp(tag, Prefix, STRLEN(Prefix)) == 0 &&
           sscanf(tag + STRLEN(Prefix), "%10[0-9.]-%7[0-9a-f]", tagDate, tagHash) == 2 &&
           strcmp(time, newest) > 0)
        {
            strcpy(newest, time);
            strcpy(date, tagDate);
            strcpy(hash, tagHash);
        }
    }

    free(json);

    if(!date[0])
        return;

    // Whatever was printed there meanwhile stays.
    char* row = console->text + ReleaseRow * CONSOLE_BUFFER_WIDTH;

    for(s32 i = 0; i < CONSOLE_BUFFER_WIDTH; i++)
        if(row[i] && row[i] != ' ')
            return;

    static const char Label[] = " new version ";

    console->release.size = snprintf(console->release.text, sizeof console->release.text, "%s (%s)", date, hash);
    console->release.block = ReleaseRow * CONSOLE_BUFFER_WIDTH + (s32)STRLEN(Label);

    u8* color = console->color + ReleaseRow * CONSOLE_BUFFER_WIDTH;

    memcpy(row, Label, STRLEN(Label));
    memset(color, tic_color_red, STRLEN(Label));
    memcpy(row + STRLEN(Label), console->release.text, console->release.size);
    memset(color + STRLEN(Label), CONSOLE_LINK_TEXT_COLOR, console->release.size);
}
#endif

// Whether the offset is on the notice of a newer version. A `cls` takes the
// notice away, and then the text there is something else.
static bool releaseLinkAt(const Console* console, s32 offset)
{
    const s32 block = console->release.block;
    const s32 size = console->release.size;

    return CAN_OPEN_URL && size > 0 && block >= 0 && offset >= block && offset < block + size &&
           memcmp(console->text + block, console->release.text, size) == 0;
}

static char* getSelectionText(Console* console)
{
    const char* start = console->select.start;
    const char* end = console->select.end;

    if(start > end)
        SWAP(start, end, const char*);

    s32 size = (s32)(end - start);
    if(size)
    {
        // A cell is at most four UTF-8 bytes, and every row boundary crossed
        // brings a newline.
        size = size * 4 + (size + CONSOLE_BUFFER_WIDTH - 1) / CONSOLE_BUFFER_WIDTH + 1;
        char* clipboard = malloc(size);
        memset(clipboard, 0, size);
        char* dst = clipboard;

        s32 index = (start - console->text) % CONSOLE_BUFFER_WIDTH;

        for(const char* ptr = start; ptr < end; ptr++, index++)
        {
            if(index && (index % CONSOLE_BUFFER_WIDTH) == 0)
                *dst++ = '\n';

            if(*ptr)
            {
                const u8 cell = (u8)*ptr;

                if(cell >= 0x20 && cell < 0x7F)
                    *dst++ = (char)cell;
                else
                {
                    const u32 codepoint = cell == CONSOLE_CELL_LINE ? 0x2500 : tic_font_codepoint(cell);

                    if(codepoint)
                        dst += tic_font_utf8_encode(codepoint, dst);
                    else
                        *dst++ = '?';
                }
            }
        }

        return clipboard;
    }

    return NULL;
}

static void copyToClipboard(Console* console)
{
    char* text = getSelectionText(console);

#if !defined(__EMSCRIPTEN__)
    // Nothing selected during the pairing: the link and the code are what the
    // member is trying to copy.
    if(!text && loginLinkActive(console) && console->login.url[0])
    {
        char pair[1024];

        if(console->login.code[0])
        {
            snprintf(pair, sizeof pair, "%s\n%s", console->login.url, console->login.code);
            tic_sys_clipboard_set(pair);
            printBack(console, "\nthe link and the code are in the clipboard\n");
        }
        else
        {
            tic_sys_clipboard_set(console->login.url);
            printBack(console, "\nthe link is in the clipboard\n");
        }

        return;
    }
#endif

    if(text)
    {
        tic_sys_clipboard_set(text);
        free(text);
        clearSelection(console);
    }
}

// UTF-8 becomes the console's cells; controls are dropped, so a copied
// command with a newline cannot run anything.
static void insertUtf8Input(Console* console, const char* text)
{
    const s32 size = (s32)strlen(text);
    char* cells = malloc(size + 1);

    if(cells)
    {
        s32 n = 0;

        for(s32 i = 0; i < size;)
        {
            u32 codepoint = 0;
            i += tic_font_utf8_next(text + i, size - i, &codepoint);

            if(codepoint < 0x20 || codepoint == 0x7F ||
               codepoint == 0xFE0E || codepoint == 0xFE0F)
                continue;

            if(codepoint < 0x80)
                cells[n++] = (char)codepoint;
            else
            {
                const u8 slot = tic_font_slot(codepoint);
                cells[n++] = slot == TIC_FONT_SLOT_NONE ? '?' : (char)(slot ? slot : CONSOLE_CELL_LINE);
            }
        }

        cells[n] = 0;
        insertInputText(console, cells);
        free(cells);
    }
}

static void copyFromClipboard(Console* console)
{
    if(tic_sys_clipboard_has())
    {
        const char* clipboard = tic_sys_clipboard_get();

        if(clipboard)
        {
            insertUtf8Input(console, clipboard);
            tic_sys_clipboard_free(clipboard);
        }
    }
}

static s32 errorLinkAt(Console* console, s32 offset)
{
    for(s32 i = 0; i < console->errors.count; i++)
        if(offset >= console->errors.items[i].block &&
           offset < console->errors.items[i].block + console->errors.items[i].size)
            return i;

    return -1;
}

static s32 errorLinkOffset(Console* console, tic_point point)
{
    if(point.x < 0 || point.y < 0 || point.x >= TIC80_WIDTH || point.y >= TIC80_HEIGHT)
        return -1;

    return point.x / STUDIO_TEXT_WIDTH +
           (point.y / STUDIO_TEXT_HEIGHT + console->scroll.pos) * CONSOLE_BUFFER_WIDTH;
}

// A click is a press and release in the same place; a drag across the block
// is a selection and must not jump.
static bool clickedWithoutDrag(const MouseState* state)
{
    s32 dx = state->start.x - state->end.x;
    s32 dy = state->start.y - state->end.y;

    if(dx < 0) dx = -dx;
    if(dy < 0) dy = -dy;

    return dx <= 1 && dy <= 1;
}

static void processMouse(Console* console)
{
    tic_mem* tic = console->tic;
    // process scroll
    {
        tic80_input* input = &console->tic->ram->input;

        if(input->mouse.scrolly)
        {
            enum
            {
                Scroll = 3
            };
            s32 delta = input->mouse.scrolly > 0 ? -Scroll : Scroll;
            setScroll(console, console->scroll.pos + delta);
        }
    }

    tic_rect rect = {0, 0, TIC80_WIDTH, TIC80_HEIGHT};
    bool over = mouse_over(tic, &rect);
    s32 pointerOffset = errorLinkOffset(console, tic_api_mouse(tic));

    console->errors.hover = over && !console->mouse[tic_mouse_left].down && !console->view->pointerOwned
                                ? errorLinkAt(console, pointerOffset)
                                : -1;

    bool loginHover = false;
#if !defined(__EMSCRIPTEN__)
    loginHover = over && !console->mouse[tic_mouse_left].down && !console->view->pointerOwned &&
                 loginLinkActive(console) &&
                 ((CAN_OPEN_URL &&
                   pointerOffset >= console->login.urlBlock &&
                   pointerOffset < console->login.urlBlock + console->login.urlSize) ||
                  (pointerOffset >= console->login.codeBlock &&
                   pointerOffset < console->login.codeBlock + console->login.codeSize));
#endif

    bool releaseHover = over && !console->mouse[tic_mouse_left].down && !console->view->pointerOwned &&
                        releaseLinkAt(console, pointerOffset);

    if(console->errors.hover >= 0 || loginHover || releaseHover)
        ui_cursor(tic, tic_cursor_hand);
    else if(over)
        ui_cursor(tic, tic_cursor_ibeam);

    if(over && !console->view->pointerOwned &&
       console->ask.kind == CONSOLE_ASK_NONE && !console->waiting)
    {
        MouseState* left = &console->mouse[tic_mouse_left];

        if(mouse_click(left, &rect) && clickedWithoutDrag(left))
        {
            s32 start = errorLinkOffset(console, left->start);
            s32 end = errorLinkOffset(console, left->end);
            s32 index = errorLinkAt(console, start);

            if(index >= 0 && errorLinkAt(console, end) == index)
            {
                clearSelection(console);
                console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_CODE, .line = console->errors.items[index].line};
                console->onAnswer = NULL;
            }
            else if(releaseLinkAt(console, start) && releaseLinkAt(console, end))
            {
                clearSelection(console);
                tic_sys_open_url(TIC_RELEASES);
            }
#if !defined(__EMSCRIPTEN__)
            else if(loginLinkActive(console))
            {
                if(CAN_OPEN_URL &&
                   start >= console->login.urlBlock &&
                   start < console->login.urlBlock + console->login.urlSize)
                    tic_sys_open_url(console->login.url);
                else if(start >= console->login.codeBlock &&
                        start < console->login.codeBlock + console->login.codeSize)
                {
                    tic_sys_clipboard_set(console->login.code);
                    printBack(console, "\nthe code is in the clipboard\n");
                }
            }
#endif
        }
    }

#if defined(__TIC_ANDROID__)

    if(mouse_down(&console->mouse[tic_mouse_left], &rect))
    {
        ui_cursor(console->tic, tic_cursor_hand);

        if(console->scroll.active)
        {
            setScroll(console, (console->scroll.start - tic_api_mouse(tic).y) / STUDIO_TEXT_HEIGHT);
        }
        else
        {
            console->scroll.active = true;
            console->scroll.start = tic_api_mouse(tic).y + console->scroll.pos * STUDIO_TEXT_HEIGHT;
        }
    }
    else
        console->scroll.active = false;

#else

    if(mouse_down(&console->mouse[tic_mouse_left], &rect))
    {
        tic_point m = tic_api_mouse(tic);

        console->select.end = console->text + m.x / STUDIO_TEXT_WIDTH + (m.y / STUDIO_TEXT_HEIGHT + console->scroll.pos) * CONSOLE_BUFFER_WIDTH;

        if(!console->select.active)
        {
            console->select.active = true;
            console->select.start = console->select.end;
        }
    }
    else
        console->select.active = false;

#endif

    if(mouse_click(&console->mouse[tic_mouse_middle], &rect))
    {
        char* text = getSelectionText(console);

        if(text)
        {
            insertUtf8Input(console, text);
            tic_sys_clipboard_set(text);
            free(text);
        }
        else
            copyFromClipboard(console);
    }
}

static void processConsolePgUp(Console* console)
{
    setScroll(console, console->scroll.pos - STUDIO_TEXT_BUFFER_HEIGHT / 2);
}

static void processConsolePgDown(Console* console)
{
    setScroll(console, console->scroll.pos + STUDIO_TEXT_BUFFER_HEIGHT / 2);
}

static inline bool isalnum_(char c)
{
    return isalnum((u8)c) || c == '_';
}

static s32 leftWordPos(Console* console)
{
    const char* start = console->input.text;
    const char* pos = console->input.text + console->input.pos - 1;

    if(pos > start)
    {
        if(isalnum_(*pos))
            while(pos > start && isalnum_(*(pos - 1)))
                pos--;
        else
            while(pos > start && !isalnum_(*(pos - 1)))
                pos--;
        return (s32)(pos - console->input.text);
    }

    return (s32)(console->input.pos);
}

static s32 rightWordPos(Console* console)
{
    const char* end = console->input.text + strlen(console->input.text);
    const char* pos = console->input.text + console->input.pos;

    if(pos < end)
    {
        if(isalnum_(*pos))
            while(pos < end && isalnum_(*pos))
                pos++;
        else
            while(pos < end && !isalnum_(*pos))
                pos++;
        return (s32)(pos - console->input.text);
    }

    return (s32)(console->input.pos);
}

static void leftWord(Console* console)
{
    console->input.pos = leftWordPos(console);
}

static void rightWord(Console* console)
{
    console->input.pos = rightWordPos(console);
}

static void deleteWord(Console* console)
{
    s32 pos = rightWordPos(console);
    deleteText(console, (s32)(console->input.pos), pos);
}

static void backspaceWord(Console* console)
{
    s32 pos = leftWordPos(console);
    deleteText(console, pos, (s32)(console->input.pos));
    console->input.pos = pos;
}

static void processKeyboard(Console* console)
{
    tic_mem* tic = console->tic;

    if(!console->active)
        return;

    if(tic->ram->input.keyboard.data != 0)
    {
        switch(keyboard_clipboard(console->tic))
        {
            case TIC_CLIPBOARD_COPY: copyToClipboard(console); break;
            case TIC_CLIPBOARD_PASTE:
                copyFromClipboard(console);
                scrollConsole(console);
                break;
            default: break;
        }

        console->cursor.delay = CONSOLE_CURSOR_DELAY;

        bool ctrl = tic_api_key(tic, tic_key_ctrl);
        bool alt = tic_api_key(tic, tic_key_alt);

        if(ctrl || alt)
        {
            if(ctrl)
            {
#if defined(__TIC_LINUX__)
                tic_keycode clearKey = tic_key_l;
#else
                tic_keycode clearKey = tic_key_k;
#endif

                if(keyboard_pressed(console->tic, tic_key_a))
                    processConsoleHome(console);
                else if(keyboard_pressed(console->tic, tic_key_e))
                    processConsoleEnd(console);
                else if(keyboard_pressed(console->tic, clearKey))
                {
                    onClsCommand(console);
                    return;
                }
            }

            if(keyboard_pressed(console->tic, tic_key_left))
                leftWord(console);
            else if(keyboard_pressed(console->tic, tic_key_right))
                rightWord(console);
            else if(keyboard_pressed(console->tic, tic_key_delete))
                deleteWord(console);
            else if(keyboard_pressed(console->tic, tic_key_backspace))
                backspaceWord(console);
        }
        else
        {
            if(keyboard_pressed(console->tic, tic_key_up))
            {
                onHistoryUp(console);
                scrollConsole(console);
            }
            else if(keyboard_pressed(console->tic, tic_key_down))
                onHistoryDown(console);
            else if(keyboard_pressed(console->tic, tic_key_left))
            {
                if(console->input.pos > 0)
                    console->input.pos--;
            }
            else if(keyboard_pressed(console->tic, tic_key_right))
            {
                console->input.pos++;
                size_t len = strlen(console->input.text);
                if(console->input.pos > len)
                    console->input.pos = len;
            }
            else if(keyboard_enter(console->tic, KEYBOARD_HOLD, KEYBOARD_PERIOD))
                processConsoleCommand(console);
            else if(keyboard_pressed(console->tic, tic_key_backspace))
                processConsoleBackspace(console);
            else if(keyboard_pressed(console->tic, tic_key_delete))
                processConsoleDel(console);
            else if(keyboard_pressed(console->tic, tic_key_home))
                processConsoleHome(console);
            else if(keyboard_pressed(console->tic, tic_key_end))
                processConsoleEnd(console);
            else if(keyboard_pressed(console->tic, tic_key_tab))
                processConsoleTab(console);
            else if(keyboard_pressed(console->tic, tic_key_pageup))
                processConsolePgUp(console);
            else if(keyboard_pressed(console->tic, tic_key_pagedown))
                processConsolePgDown(console);
        }
    }

    char sym = keyboard_text(console->tic);

    if(sym)
    {
        insertInputText(console, (char[]){sym, '\0'});
        scrollConsole(console);

        console->cursor.delay = CONSOLE_CURSOR_DELAY;
    }
}

#if defined(BUILD_SURF)
static void processGamepad(Console* console)
{
    tic_mem* tic = console->tic;

    if(!console->active)
        return;

    if(tic->ram->input.keyboard.data == 0 && tic_api_btnp(tic, 6, -1, -1))
    {
        askStart(console, CONSOLE_ASK_SURF, NULL);
    }
}
#endif

// The player's run is going: the host refreshes what it keeps about the cart,
// and the console says what it says when a command is over.
static void onLaunched(Console* console, const ConsoleAnswer* answer)
{
    (void)answer;
    printLine(console);
    commandDone(console);
    console->active = true;
}

static void onPlayed(Console* console, const ConsoleAnswer* answer)
{
    (void)answer;
    askCart(console, NULL, false, onLaunched);
}

static void tick(Console* console)
{
    tic_mem* tic = console->tic;

#if !defined(__EMSCRIPTEN__)
    if(console->account)
    {
        // The pairing polls at the server's interval; the tick is the clock.
        tic_account_update(console->account, 1000 / TIC80_FRAMERATE);

        if(tic_account_login_active(console->account) &&
           keyboard_pressed_once(console->tic, tic_key_escape))
        {
            tic_account_cancel_login(console->account);
            printBack(console, "\npairing cancelled\n");
            printLine(console);

            if(console->loginPending)
            {
                console->loginPending = false;
                commandDone(console);
            }
        }
    }
#endif

    processMouse(console);
    processKeyboard(console);
#if defined(BUILD_SURF)
    processGamepad(console);
#endif

    if(console->tickCounter == 0)
    {
        if(!console->boot)
        {
            if(!*console->opened)
                loadDemo(console, tic_get_script(tic));

            if(!console->args.cli)
            {
                printBack(console, "\n hello! type ");
                printFront(console, "help");
                printBack(console, " for help\n");

                if(*console->opened)
                {
                    printBack(console, "\n cart ");
                    printFront(console, console->opened);
                    printBack(console, " loaded\n");
                }

#if CAN_OPEN_URL
                if(console->config->checkNewVersion)
                    tic_net_get(console->net, TIC_RELEASES_API, onReleaseGet, console);
#endif
            }

            commandDone(console);
        }
        else
            printBack(console, "\n loading cart...");
    }

    tic_api_cls(tic, TIC_COLOR_BG);
    drawConsoleText(console);

    if(console->boot)
    {
        if(console->tickCounter >= (u32)(console->args.skip ? 1 : TIC80_FRAMERATE))
        {
            // The cart came in as a file — a command line argument, a dropped
            // file, the web player's cart — so this is the player's run. The
            // flag is this console's own copy: clearing it here is what keeps
            // the branch a single shot, and the host clears its half when it
            // serves the run.
            console->boot = false;

            askStart(console, CONSOLE_ASK_PLAY, onPlayed);

            return;
        }
    }
    else
    {
        if(console->cursor.delay)
            console->cursor.delay--;

        if(!console->view->inFront) return;

        drawCursor(console);

        // One ask at a time: what the console asked the host for — the demo
        // cart's name, say — is served, and answered, before the next command
        // starts, or the first ask of a frame would be lost to the second. A
        // filesystem operation holds the next command the same way.
        bool ready = console->ask.kind == CONSOLE_ASK_NONE && !console->waiting && !console->fsPending && !commandPending(console);

        if(console->active && ready)
        {
            if(console->commands.current < console->commands.count)
            {
                const char* command = console->commands.items[console->commands.current];
                if(!console->args.cli)
                    printFront(console, command);

                processCommand(console, command);

                // A command that asked the host or the filesystem for its
                // effect counts as run when that has answered: `run` hands the
                // whole of it over, and runGame reads this count on the spot
                // for the rewind --keepcmd does.
                if(console->ask.kind == CONSOLE_ASK_NONE && !console->waiting && !console->fsPending && !commandPending(console))
                    console->commands.current++;
                else
                    console->counting = true;
            }
            else if(console->config->cli)
                askStart(console, CONSOLE_ASK_EXIT, NULL);
        }
    }

    console->tickCounter++;
}

static int cmdcmp(const void* a, const void* b)
{
    return strcmp(((const Command*)a)->name, ((const Command*)b)->name);
}

static int apicmp(const void* a, const void* b)
{
    return strcmp(((const ApiItem*)a)->name, ((const ApiItem*)b)->name);
}

Console* console_create(const ConsoleDeps* deps)
{
    Console* console = calloc(1, sizeof(Console));

    console->text = malloc(CONSOLE_BUFFER_SIZE);
    console->color = malloc(CONSOLE_BUFFER_SIZE);
    console->desc = malloc(sizeof(CommandDesc));

    console->tic = deps->tic;
    console->view = deps->view;
    console->fs = deps->fs;
    console->net = deps->net;
#if !defined(__EMSCRIPTEN__)
    console->account = deps->account;
#endif
    console->config = deps->config;
    console->mouse = deps->mouse;
    console->args.cmd = deps->args.cmd;
    console->args.cli = deps->args.cli;
    console->args.skip = deps->args.skip;
    console->args.keepcmd = deps->args.keepcmd;
    console->boot = deps->boot;

    if(deps->opened)
        snprintf(console->opened, sizeof console->opened, "%s", deps->opened);

    console->cursor.pos = (tic_point){1, 3};
    console->input.text = console->text;
    console->active = !console->boot;
    console->progressLine = -1;
    console->errors.hover = -1;
    console->errors.capture.index = -1;

    if(!console->args.cli)
        lines_load(&console->history.lines, console->fs, HistoryPath);

    console->history.index = console->history.lines.count;

    // parse --cmd param
    {
        char* command = console->args.cmd;
        while(command)
        {
            console->commands.items = realloc(console->commands.items, sizeof(char*) * (console->commands.count + 1));
            console->commands.items[console->commands.count++] = command;

            static const char Sep[] = " & ";
            command = strstr(command, Sep);

            if(command)
            {
                *command = '\0';
                command += STRLEN(Sep);
            }
        }
    }

    qsort(Commands, COUNT_OF(Commands), sizeof Commands[0], cmdcmp);
    qsort(Api, COUNT_OF(Api), sizeof Api[0], apicmp);

    memset(console->text, 0, CONSOLE_BUFFER_SIZE);
    memset(console->color, TIC_COLOR_BG, CONSOLE_BUFFER_SIZE);
    memset(console->desc, 0, sizeof(CommandDesc));

    if(!console->args.cli)
    {
        start_banner(console->text, console->color);

        printLine(console);
        for(const char *ptr = console->text, *end = ptr + STUDIO_TEXT_BUFFER_SIZE;
            ptr < end; ptr += CONSOLE_BUFFER_WIDTH)
            if(*ptr)
                puts(ptr);
    }

    return console;
}

void console_free(Console* console)
{
    convertFree(console);
    free(console->text);
    free(console->color);

    lines_free(&console->history.lines);

    for(s32 i = 0; i < console->commands.ownedCount; i++)
        free(console->commands.owned[i]);

    FREE(console->commands.owned);
    FREE(console->commands.items);
    free(console->desc);
    free(console);
}

// What the console wants served: the host takes it once, does it, and answers
// through console_answer(). Nothing is taken again until that answer comes.
bool console_take(Console* console, ConsoleAsk* ask)
{
    if(console->waiting || console->ask.kind == CONSOLE_ASK_NONE)
        return false;

    *ask = console->ask;
    console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_NONE};
    console->waiting = true;

    return true;
}

void console_answer(Console* console, const ConsoleAnswer* answer)
{
    void (*onAnswer)(Console*, const ConsoleAnswer*) = console->onAnswer;

    console->waiting = false;
    console->onAnswer = NULL;

    // The command the host was asked for is run now; a command's later asks —
    // a dialog, then the load it confirmed — are that same command's, and do
    // not count again.
    if(console->counting)
    {
        console->counting = false;
        console->commands.current++;
    }

    if(onAnswer)
        onAnswer(console, answer);
}

void console_done(Console* console)
{
    commandDone(console);
}

// Enters the console: a path a browser left behind gets a fresh prompt.
void console_refresh(Console* console)
{
    // Before its first frame the console has greeted no one and has no prompt.
    if(console->args.cli || console->fsPending || console->counting || !console->tickCounter)
        return;

    char dir[TICNAME_MAX];
    tic_fs_dir(console->fs, dir);

    if(strcmp(dir, console->promptDir) != 0)
        commandDoneLine(console, true);
}

bool console_active(const Console* console)
{
    return console->active;
}

bool console_failed(const Console* console)
{
    return console->failed;
}

bool console_replay(Console* console)
{
    if(console->args.keepcmd && console->commands.count && console->commands.current >= console->commands.count)
    {
        console->commands.current = 0;
        return true;
    }

    return false;
}

void console_exec(Console* console, const char* command)
{
    size_t length = strlen(command);

    if(length >= TICNAME_MAX)
        length = TICNAME_MAX - 1;

    char* copy = malloc(length + 1);

    if(!copy)
        return;

    memcpy(copy, command, length);
    copy[length] = '\0';

    char** items = realloc(console->commands.items,
                           sizeof(char*) * (console->commands.count + 1));
    char** owned = realloc(console->commands.owned,
                           sizeof(char*) * (console->commands.ownedCount + 1));

    if(!items || !owned)
    {
        free(copy);

        if(items)
            console->commands.items = items;

        if(owned)
            console->commands.owned = owned;

        return;
    }

    console->commands.items = items;
    console->commands.owned = owned;

    console->commands.items[console->commands.count++] = copy;
    console->commands.owned[console->commands.ownedCount++] = copy;
    console->active = true;
}

void console_trace(Console* console, const char* text, u8 color)
{
    trace(console, text, color);
}

void console_error(Console* console, const char* info)
{
    error(console, info);
}

s32 console_error_line(const Console* console)
{
    return console->errors.line;
}

void console_clear_errors(Console* console)
{
    console->errors.count = 0;
    console->errors.hover = -1;
    console->errors.line = 0;
    console->errors.capture.line = 0;
    console->errors.capture.index = -1;
}

void console_tick(Console* console)
{
    tick(console);
}
