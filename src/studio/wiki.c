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

#include "wiki.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tools.h"

// The pages, made by the build (cmake/wiki.cmake); one without that step has a
// single empty page.
#if __has_include("wiki/pages.h")
#include "wiki/pages.h"
#else
static WikiPage Pages[] = {{.name = "Home"}};
#endif

// --- The layout -----------------------------------------------------------------

typedef struct
{
    WikiDoc* doc;
    const WikiMetrics* m;
    const char* base; // the markdown's start

    s32 textMax, lineMax, spanMax, blockMax, linkMax;

    s32 left;  // where the lines of this paragraph start
    s32 right; // and end
    s32 x;
    s32 level;
    s32 source;

    // the word being read: pieces of several styles with no space between them
    s32 word;
    s32 wordWidth;
    bool gap; // there is a space before it
} Flow;

static void* grow(void* items, s32 count, s32* max, size_t size)
{
    if(count < *max)
        return items;

    *max = *max ? *max * 2 : 64;
    return realloc(items, (size_t)*max * size);
}

static s32 addText(Flow* f, const char* text, s32 size)
{
    WikiDoc* doc = f->doc;

    while(doc->size + size + 1 > f->textMax)
        doc->text = grow(doc->text, f->textMax, &f->textMax, 1);

    const s32 at = doc->size;
    memcpy(doc->text + at, text, (size_t)size);
    doc->size += size;
    doc->text[doc->size++] = '\0';
    return at;
}

static WikiLine* addLine(Flow* f)
{
    WikiDoc* doc = f->doc;
    doc->line = grow(doc->line, doc->lines, &f->lineMax, sizeof *doc->line);

    WikiLine* line = &doc->line[doc->lines++];
    *line = (WikiLine){.span = doc->spans, .block = -1, .level = f->level, .source = f->source};
    f->x = f->left;
    f->gap = false;
    return line;
}

static void addSpan(Flow* f, WikiSpan span)
{
    WikiDoc* doc = f->doc;
    doc->span = grow(doc->span, doc->spans, &f->spanMax, sizeof *doc->span);
    doc->span[doc->spans++] = span;
    doc->line[doc->lines - 1].spans++;
}

static s32 addLink(Flow* f, const char* target, s32 size)
{
    WikiDoc* doc = f->doc;
    doc->link = grow(doc->link, doc->links, &f->linkMax, sizeof *doc->link);
    snprintf(doc->link[doc->links].target, WIKI_TARGET, "%.*s", size, target);
    return doc->links++;
}

// A blank line, but not two of them nor one at the top.
static void blank(Flow* f)
{
    const WikiDoc* doc = f->doc;

    if(doc->lines && doc->line[doc->lines - 1].spans)
    {
        f->level = 0;
        addLine(f);
    }
}

typedef struct
{
    WikiStyle style;
    s32 link;
    const char* text;
    s32 size;
} Piece;

enum
{
    WORD_PIECES = 16,
};

// Puts a word at the end of the line, or on a new one when it does not fit. One
// that no line fits is cut.
static void putWord(Flow* f, const Piece* pieces, s32 count)
{
    s32 widths[WORD_PIECES], width = 0;

    for(s32 i = 0; i < count; i++)
        width += widths[i] = f->m->measure(f->m->data, pieces[i].text, pieces[i].size);

    const bool gap = f->gap && f->x > f->left;

    if(f->x > f->left && f->x + (gap ? f->m->space : 0) + width > f->right)
        addLine(f);
    else if(gap)
        f->x += f->m->space;

    for(s32 i = 0; i < count; i++)
    {
        Piece piece = pieces[i];
        s32 rest = widths[i];

        while(piece.size && f->x + rest > f->right)
        {
            s32 size = piece.size;

            while(size > 1 && f->x + f->m->measure(f->m->data, piece.text, size) > f->right)
                size--;

            // not in the middle of a letter
            while(size > 1 && size < piece.size && (piece.text[size] & 0xC0) == 0x80)
                size--;

            if(size == piece.size)
                break;

            addSpan(f, (WikiSpan){addText(f, piece.text, size), size, f->x, f->right - f->x, piece.style, piece.link});
            addLine(f);
            piece.text += size;
            piece.size -= size;
            rest = f->m->measure(f->m->data, piece.text, piece.size);
        }

        addSpan(f, (WikiSpan){addText(f, piece.text, piece.size), piece.size, f->x, rest, piece.style, piece.link});
        f->x += rest;
    }

    f->gap = false;
}

typedef struct
{
    Flow* f;
    Piece piece[WORD_PIECES];
    s32 count;
} Word;

static void endWord(Word* word)
{
    if(word->count)
        putWord(word->f, word->piece, word->count);

    word->count = 0;
}

static void addPiece(Word* word, WikiStyle style, s32 link, const char* text, s32 size)
{
    if(!size)
        return;

    if(word->count == WORD_PIECES)
        endWord(word);

    word->piece[word->count++] = (Piece){style, link, text, size};
}

// Words of one style, which break at the spaces.
static void addWords(Word* word, WikiStyle style, s32 link, const char* text, s32 size)
{
    for(s32 at = 0; at < size;)
    {
        if(text[at] == ' ')
        {
            endWord(word);
            word->f->gap = true;
            at++;
            continue;
        }

        s32 end = at;
        while(end < size && text[end] != ' ')
            end++;

        addPiece(word, style, link, text + at, end - at);
        at = end;
    }
}

// Where `mark` is from `at` on, or -1.
static s32 closing(const char* text, s32 size, s32 at, const char* mark)
{
    const s32 length = (s32)strlen(mark);

    for(; at + length <= size; at++)
        if(memcmp(text + at, mark, (size_t)length) == 0)
            return at;

    return -1;
}

// A line of markdown, its marks turned into styles.
static void addInline(Flow* f, WikiStyle style, const char* text, s32 size)
{
    Word word = {.f = f};
    s32 at = 0, plain = 0;

#define FLUSH() addWords(&word, style, -1, text + plain, at - plain)

    while(at < size)
    {
        s32 end = -1;

        if(text[at] == '\\' && at + 1 < size && ispunct((u8)text[at + 1]))
        {
            FLUSH();
            plain = at + 1;
            at += 2;
        }
        else if(closing(text, MIN(size, at + 4), at, "<br>") == at)
        {
            FLUSH();
            endWord(&word);
            addLine(f);
            plain = at = at + 4;
        }
        else if(text[at] == '`' && (end = closing(text, size, at + 1, "`")) > 0)
        {
            FLUSH();

            // a bar is escaped even here, inside a table
            for(s32 from = at + 1; from < end;)
            {
                s32 bar = closing(text, end, from, "\\|");
                const s32 stop = bar < 0 ? end : bar;
                addWords(&word, WIKI_CODE, -1, text + from, stop - from);

                if(bar >= 0)
                    addWords(&word, WIKI_CODE, -1, "|", 1);

                from = bar < 0 ? end : bar + 2;
            }

            plain = at = end + 1;
        }
        else if(closing(text, MIN(size, at + 2), at, "**") == at && (end = closing(text, size, at + 2, "**")) > 0)
        {
            FLUSH();
            const char* inner = text + at + 2;
            const s32 length = end - at - 2;

            // a link or a code inside keeps its own style
            if(memchr(inner, '[', (size_t)length) || memchr(inner, '`', (size_t)length))
            {
                endWord(&word);
                addInline(f, WIKI_STRONG, inner, length);
            }
            else
                addWords(&word, WIKI_STRONG, -1, inner, length);

            plain = at = end + 2;
        }
        else if(text[at] == '*' && at + 1 < size && text[at + 1] != ' ' && text[at + 1] != '*' &&
                (end = closing(text, size, at + 1, "*")) > 0)
        {
            FLUSH();
            addWords(&word, WIKI_STRONG, -1, text + at + 1, end - at - 1);
            plain = at = end + 1;
        }
        else if(closing(text, MIN(size, at + 2), at, "[[") == at && (end = closing(text, size, at + 2, "]]")) > 0)
        {
            FLUSH();
            const char* name = text + at + 2;
            const s32 length = end - at - 2;
            const char* bar = memchr(name, '|', (size_t)length);
            s32 label = bar ? (s32)(bar - name) : length;
            const char* target = bar ? bar + 1 : name;
            const s32 link = addLink(f, target, (s32)(name + length - target));

            if(bar && label && name[label - 1] == '\\')
                label--;

            addWords(&word, WIKI_LINK, link, name, label);
            plain = at = end + 2;
        }
        else if(text[at] == '[' && (end = closing(text, size, at + 1, "](")) > 0 && closing(text, size, end + 2, ")") > 0)
        {
            FLUSH();
            const s32 close = closing(text, size, end + 2, ")");
            const s32 link = addLink(f, text + end + 2, close - end - 2);
            addWords(&word, WIKI_LINK, link, text + at + 1, end - at - 1);
            plain = at = close + 1;
        }
        else
            at++;
    }

    FLUSH();
    endWord(&word);
#undef FLUSH
}

// --- The parts of a page ----------------------------------------------------------

static s32 lineSize(const char* line)
{
    return (s32)strcspn(line, "\r\n");
}

static const char* nextLine(const char* line)
{
    line += lineSize(line);
    line += *line == '\r';
    return line + (*line == '\n');
}

static bool isBlank(const char* line)
{
    return strspn(line, " \t") == (size_t)lineSize(line);
}

static bool isRow(const char* line)
{
    return *line == '|';
}

static s32 titleLevel(const char* line)
{
    const s32 level = (s32)strspn(line, "#");
    return level && level <= 6 && line[level] == ' ' ? level : 0;
}

static bool isFence(const char* line)
{
    return strncmp(line, "```", 3) == 0;
}

static bool isItem(const char* line)
{
    const char* mark = line + strspn(line, " ");
    return (*mark == '-' || *mark == '*') && mark[1] == ' ';
}

static void addParagraph(Flow* f, s32 left, WikiStyle style, const char* text, s32 size)
{
    f->left = left;
    f->right = f->m->width;
    addLine(f);
    addInline(f, style, text, size);
    f->left = 0;
}

// The cells of a row, without the spaces around them.
typedef struct
{
    const char* text;
    s32 size;
} Cell;

enum
{
    TABLE_COLUMNS = 8,
};

static s32 rowCells(const char* line, Cell* cells)
{
    const s32 size = lineSize(line);
    s32 count = 0, start = 1;

    for(s32 at = 1; at < size && count < TABLE_COLUMNS; at++)
    {
        if(line[at] == '\\')
        {
            at++;
            continue;
        }

        if(line[at] != '|')
            continue;

        s32 from = start, to = at;

        while(from < to && line[from] == ' ')
            from++;
        while(to > from && line[to - 1] == ' ')
            to--;

        cells[count++] = (Cell){line + from, to - from};
        start = at + 1;
    }

    return count;
}

// How wide a cell is on one line of its own.
static s32 cellWidth(Flow* f, const Cell* cell)
{
    WikiMetrics wide = *f->m;
    wide.width = 1 << 20;

    Flow alone = {.doc = calloc(1, sizeof(WikiDoc)), .m = &wide, .base = f->base, .right = wide.width};
    addLine(&alone);
    addInline(&alone, WIKI_PLAIN, cell->text, cell->size);

    const s32 width = alone.x;
    wiki_free(alone.doc);
    return width;
}

static void addCell(Flow* f, s32 x, WikiStyle style, const Cell* cell)
{
    f->left = f->x = x;
    addInline(f, style, cell->text, cell->size);
    f->left = 0;
}

// A table with room for its columns has them; in one with two, the last may take
// more than a line. In the others, which are most of them on a screen this
// narrow, each row is its first cell and, under it, the rest.
static const char* addTable(Flow* f, const char* line)
{
    Cell names[TABLE_COLUMNS] = {{0}}, cells[TABLE_COLUMNS];
    const s32 columns = rowCells(line, names);
    const char* rows = nextLine(nextLine(line)); // the names, and the line under them
    const char* row = rows;
    s32 widths[TABLE_COLUMNS] = {0}, at[TABLE_COLUMNS] = {0};
    const s32 gap = f->m->space * 3;
    bool titled = false;

    for(s32 i = 0; i < columns; i++)
    {
        widths[i] = names[i].size ? cellWidth(f, &names[i]) : 0;
        titled |= names[i].size > 0;
    }

    for(; isRow(row); row = nextLine(row))
        for(s32 i = 0, count = rowCells(row, cells); i < MIN(count, columns); i++)
        {
            const s32 width = cells[i].size ? cellWidth(f, &cells[i]) : 0;
            widths[i] = MAX(widths[i], width);
        }

    for(s32 i = 1; i < columns; i++)
        at[i] = at[i - 1] + widths[i - 1] + gap;

    const bool fits = columns && at[columns - 1] + widths[columns - 1] <= f->m->width;
    const bool beside = fits || (columns == 2 && widths[0] <= f->m->width * 2 / 5);

    if(beside && titled)
    {
        addLine(f);

        for(s32 i = 0; i < columns; i++)
            addCell(f, at[i], WIKI_FAINT, &names[i]);
    }

    for(row = rows; isRow(row); row = nextLine(row))
    {
        const s32 count = rowCells(row, cells);
        f->source = (s32)(row - f->base);

        if(!beside)
            blank(f);

        f->source = (s32)(row - f->base);
        addLine(f);

        for(s32 i = 0; i < count; i++)
        {
            if(!cells[i].size)
                continue;

            const WikiStyle style = i ? WIKI_PLAIN : WIKI_STRONG;

            if(beside || !i)
            {
                addCell(f, at[MIN(i, columns - 1)], style, &cells[i]);
                continue;
            }

            f->left = f->m->indent;
            addLine(f);

            // which column it is, when there is more than one
            if(columns > 2 && i < columns && names[i].size)
            {
                addInline(f, WIKI_FAINT, names[i].text, names[i].size);
                addInline(f, WIKI_FAINT, ":", 1);
                f->gap = true;
            }

            addInline(f, style, cells[i].text, cells[i].size);
            f->left = 0;
        }
    }

    return row;
}

static const char* addBlock(Flow* f, const char* line)
{
    WikiDoc* doc = f->doc;
    doc->block = grow(doc->block, doc->blocks, &f->blockMax, sizeof *doc->block);

    const s32 index = doc->blocks++;
    WikiBlock* block = &doc->block[index];
    *block = (WikiBlock){.line = doc->lines};
    snprintf(block->lang, sizeof block->lang, "%.*s", lineSize(line + 3), line + 3);

    const char* start = nextLine(line);
    const char* end = start;
    s32 widest = 0;

    for(; *end && !isFence(end); end = nextLine(end))
        widest = MAX(widest, lineSize(end));

    block->text = malloc((size_t)(end - start) + 1);
    memcpy(block->text, start, (size_t)(end - start));
    block->text[end - start] = '\0';
    block->source = (s32)(start - f->base);
    block->narrow = widest * f->m->code > f->m->width;

    const s32 letter = block->narrow ? f->m->narrow : f->m->code;
    const s32 room = MAX(1, f->m->width / letter);

    for(const char* code = start; code < end; code = nextLine(code))
    {
        const s32 size = lineSize(code);
        s32 at = 0;

        do
        {
            const s32 part = MIN(room, size - at);
            f->source = (s32)(code + at - f->base);
            addLine(f)->block = index;

            if(part)
                addSpan(f, (WikiSpan){addText(f, code + at, part), part, 0, part * letter, WIKI_BLOCK, -1});

            at += part;
        } while(at < size);
    }

    doc->block[index].lines = doc->lines - doc->block[index].line;
    return *end ? nextLine(end) : end;
}

WikiDoc* wiki_layout(const char* markdown, const WikiMetrics* metrics)
{
    WikiDoc* doc = calloc(1, sizeof *doc);
    Flow flow = {.doc = doc, .m = metrics, .base = markdown, .right = metrics->width};
    Flow* f = &flow;
    bool list = false;

    for(const char* line = markdown; *line;)
    {
        const s32 size = lineSize(line);
        const s32 level = titleLevel(line);
        const bool item = isItem(line);
        f->source = (s32)(line - markdown);
        f->level = 0;

        if(isBlank(line))
        {
            line = nextLine(line);
            continue;
        }

        // an item goes right under the one before it
        if(!(item && list))
            blank(f);

        f->source = (s32)(line - markdown);
        list = item;

        if(isFence(line))
        {
            line = addBlock(f, line);
            continue;
        }

        if(isRow(line))
        {
            line = addTable(f, line);
            continue;
        }

        if(level)
        {
            f->level = level;
            addParagraph(f, 0, WIKI_TITLE, line + level + 1, size - level - 1);
            f->level = 0;
        }
        else if(item)
        {
            const s32 depth = (s32)strspn(line, " ");
            const s32 left = depth / 2 * metrics->indent;
            const char* text = line + depth + 2;

            f->left = left;
            addLine(f);
            addSpan(f, (WikiSpan){addText(f, "-", 1), 1, left, metrics->space, WIKI_FAINT, -1});
            f->left = f->x = left + metrics->indent;
            addInline(f, WIKI_PLAIN, text, size - depth - 2);
            f->left = 0;
        }
        else
            addParagraph(f, 0, WIKI_PLAIN, line, size);

        line = nextLine(line);

        // the lines that follow are of the same paragraph
        while(!level && *line && !isBlank(line) && !isRow(line) && !isFence(line) && !titleLevel(line) && !isItem(line))
        {
            f->left = item ? metrics->indent : 0;
            f->gap = true;
            addInline(f, WIKI_PLAIN, line + strspn(line, " "), lineSize(line) - (s32)strspn(line, " "));
            f->left = 0;
            line = nextLine(line);
        }
    }

    return doc;
}

void wiki_free(WikiDoc* doc)
{
    if(!doc)
        return;

    for(s32 i = 0; i < doc->blocks; i++)
        free(doc->block[i].text);

    free(doc->text);
    free(doc->line);
    free(doc->span);
    free(doc->block);
    free(doc->link);
    free(doc);
}

s32 wiki_line_at(const WikiDoc* doc, s32 source)
{
    s32 found = 0;

    for(s32 i = 0; i < doc->lines; i++)
        if(doc->line[i].spans && doc->line[i].source <= source)
            found = i;

    // the first of the lines that one was broken in
    while(found && doc->line[found - 1].spans && doc->line[found - 1].source == doc->line[found].source)
        found--;

    return found;
}

// As GitHub makes it: small letters, the spaces as dashes, the marks gone.
static void anchorOf(const WikiDoc* doc, const WikiLine* line, char* out, size_t size)
{
    size_t at = 0;

    for(s32 i = 0; i < line->spans; i++)
    {
        const WikiSpan* span = &doc->span[line->span + i];

        if(i && at + 1 < size && span->x > span[-1].x + span[-1].width)
            out[at++] = '-';

        for(s32 j = 0; j < span->size && at + 1 < size; j++)
        {
            const u8 c = (u8)doc->text[span->text + j];

            if(c >= 0x80 || isalnum(c) || c == '-' || c == '_')
                out[at++] = (char)tolower(c);
        }
    }

    out[at] = '\0';
}

s32 wiki_anchor(const WikiDoc* doc, const char* anchor)
{
    for(s32 i = 0; i < doc->lines; i++)
    {
        if(!doc->line[i].level)
            continue;

        char name[WIKI_TARGET];
        anchorOf(doc, &doc->line[i], name, sizeof name);

        // a title of two lines is known by its first
        const bool more = i + 1 < doc->lines && doc->line[i + 1].level;

        if(strcmp(name, anchor) == 0 || (more && *name && strncmp(name, anchor, strlen(name)) == 0))
            return i;
    }

    return -1;
}

// --- The pages and the search -------------------------------------------------------

const WikiPage* wiki_pages(s32* count)
{
    for(s32 i = 0; i < (s32)COUNT_OF(Pages); i++)
        if(!Pages[i].text)
            Pages[i].text = "";

    *count = COUNT_OF(Pages);
    return Pages;
}

void wiki_set_reference(const char* markdown)
{
    for(s32 i = 0; i < (s32)COUNT_OF(Pages); i++)
        if(strcmp(Pages[i].name, "Reference") == 0)
            Pages[i].text = markdown;
}

static char letter(char c)
{
    return c == '-' || c == '_' ? ' ' : (char)tolower((u8)c);
}

s32 wiki_page(const WikiPage* pages, s32 count, const char* name)
{
    for(s32 i = 0; i < count; i++)
    {
        const char *a = pages[i].name, *b = name;

        while(*a && *b && letter(*a) == letter(*b))
            a++, b++;

        if(!*a && !*b)
            return i;
    }

    return -1;
}

// Whether `word` is in the text, whatever the case; `whole` says it is all of a
// word there and not a piece of one.
static bool has(const char* text, s32 size, const char* word, s32 length, bool* whole)
{
    bool found = false;

    for(s32 at = 0; at + length <= size; at++)
    {
        s32 same = 0;

        while(same < length && tolower((u8)text[at + same]) == tolower((u8)word[same]))
            same++;

        if(same < length)
            continue;

        found = true;

        if((!at || !isalnum((u8)text[at - 1])) && (at + length == size || !isalnum((u8)text[at + length])))
        {
            *whole = true;
            return true;
        }
    }

    return found;
}

// 0 when a word is missing; or else 1, or 2 when they are all whole words there.
static s32 match(const char* text, s32 size, const char* query)
{
    s32 score = 2;

    for(const char* word = query + strspn(query, " "); *word;)
    {
        const s32 length = (s32)strcspn(word, " ");
        bool whole = false;

        if(!has(text, size, word, length, &whole))
            return 0;

        if(!whole)
            score = 1;

        word += length;
        word += strspn(word, " ");
    }

    return score;
}

// Whether a cell is about `word`: `word` or `word(a b)`, in code or not.
static bool named(const Cell* cell, const char* word)
{
    const char* text = cell->text;
    s32 size = cell->size;

    while(size && (*text == '`' || *text == '*'))
        text++, size--;

    const s32 length = (s32)strlen(word);

    return length && size >= length && memcmp(text, word, (size_t)length) == 0 &&
           (size == length || (!isalnum((u8)text[length]) && text[length] != '_'));
}

// A line without the marks of markdown.
static void cleanLine(const char* line, s32 size, char* out, size_t max)
{
    size_t at = 0;
    s32 i = (s32)strspn(line, "#-| ");

    for(; i < size && at + 1 < max; i++)
    {
        const char c = line[i];

        if(c == '`' || c == '*' || c == '[' || c == ']' || c == '\\')
            continue;

        // the address of a link is not for reading
        if(c == '(' && i && line[i - 1] == ']')
        {
            while(i < size && line[i] != ')')
                i++;
            continue;
        }

        if(c == '|' && (!i || line[i - 1] != '\\'))
        {
            if(at + 3 < max && i + 2 < size)
                out[at++] = '-';
            continue;
        }

        out[at++] = c;
    }

    while(at && (out[at - 1] == ' ' || (out[at - 1] & 0xC0) == 0xC0))
        at--;

    out[at] = '\0';
}

static void addHit(WikiHit* hits, s32* count, s32 max, const WikiHit* hit)
{
    s32 at = *count;

    while(at && hits[at - 1].score < hit->score)
        at--;

    if(at >= max)
        return;

    const s32 kept = MIN(*count, max - 1);
    memmove(hits + at + 1, hits + at, (size_t)(kept - at) * sizeof *hits);
    hits[at] = *hit;
    *count = kept + 1;
}

s32 wiki_search(const WikiPage* pages, s32 count, const char* query, WikiHit* hits, s32 max)
{
    s32 found = 0;

    if(!query[strspn(query, " ")])
        return 0;

    for(s32 page = 0; page < count; page++)
    {
        const char* text = pages[page].text;
        const s32 name = match(pages[page].name, (s32)strlen(pages[page].name), query);
        char part[WIKI_NAME] = "";

        if(name)
        {
            WikiHit hit = {.kind = WIKI_HIT_PAGE, .page = page, .score = name == 2 ? 100 : 40};
            snprintf(hit.text, sizeof hit.text, "%s", pages[page].name);
            addHit(hits, &found, max, &hit);
        }

        for(const char* line = text; *line; line = nextLine(line))
        {
            const s32 size = lineSize(line);
            const s32 level = titleLevel(line);

            if(level)
                snprintf(part, sizeof part, "%.*s", size - level - 1, line + level + 1);

            s32 score = isFence(line) ? 0 : match(line, size, query);

            if(!score)
                continue;

            // what is about it says more than what names it
            Cell cells[TABLE_COLUMNS];

            if(level)
                score *= 30;
            else if(isRow(line) && rowCells(line, cells))
                score += named(&cells[0], query)                           ? 200
                         : match(cells[0].text, cells[0].size, query) == 2 ? 20
                                                                           : 0;

            WikiHit hit = {.kind = level ? WIKI_HIT_PART : WIKI_HIT_LINE, .page = page, .source = (s32)(line - text), .score = score};
            snprintf(hit.part, sizeof hit.part, "%s", level ? "" : part);
            cleanLine(line, size, hit.text, sizeof hit.text);
            addHit(hits, &found, max, &hit);
        }
    }

    return found;
}

bool wiki_lookup(const WikiPage* pages, s32 count, const char* word, WikiHit* hit)
{
    *hit = (WikiHit){.page = wiki_page(pages, count, word)};

    if(hit->page >= 0)
        return true;

    for(s32 page = 0; page < count; page++)
    {
        const char* text = pages[page].text;

        for(const char* line = text; *line; line = nextLine(line))
        {
            Cell cells[TABLE_COLUMNS];
            const s32 level = titleLevel(line);
            const Cell title = {line + level + 1, lineSize(line) - level - 1};
            const s32 score = isRow(line) && rowCells(line, cells) && named(&cells[0], word)    ? 2
                              : level && title.size >= (s32)strlen(word) && named(&title, word) ? 1
                                                                                                : 0;

            if(score > hit->score)
                *hit = (WikiHit){.page = page, .source = (s32)(line - text), .score = score};
        }
    }

    return hit->page >= 0;
}
