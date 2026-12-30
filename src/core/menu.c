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

// The GAME MENU: the items a cart makes, and MENU() called for the host. The
// screen that shows them is the host's (studio/screens/mainmenu.c).

#include "core/core.h"
#include "fontmap.h"

#include <stdlib.h>
#include <string.h>

static bool valid(s32 id)
{
    return id >= 0 && id < TIC_MENU_ITEMS;
}

// Copies as many whole characters as fit.
static void copyText(char* dst, size_t size, const char* src)
{
    size_t length = 0;

    while(src && src[length])
    {
        const size_t next = length + (size_t)tic_font_utf8_length(src + length);

        if(next >= size)
            break;

        length = next;
    }

    memmove(dst, src ? src : "", length);
    dst[length] = '\0';
}

const tic_menu_item* tic_core_menu_item(tic_mem* memory, s32 id)
{
    const tic_core* core = (tic_core*)memory;

    return valid(id) && core->menu.items[id].used ? &core->menu.items[id] : NULL;
}

s32 tic_core_menu_count(const tic_menu_item* item)
{
    s32 count = *item->values ? 1 : 0;

    for(const char* at = item->values; *at; at++)
        if(*at == '|')
            count++;

    return count;
}

void tic_core_menu_value(const tic_menu_item* item, s32 pos, char* text, size_t size)
{
    const char* at = item->values;

    while(pos-- > 0 && (at = strchr(at, '|')))
        at++;

    size_t length = at ? strcspn(at, "|") : 0;

    if(length >= size)
        length = size - 1;

    memcpy(text, at ? at : "", length);
    text[length] = '\0';
}

void tic_api_menuset(tic_mem* memory, s32 id, const char* label, const char* values, s32 pos, s32 parent, bool enabled)
{
    tic_core* core = (tic_core*)memory;

    if(!valid(id))
        return;

    tic_menu_item* item = &core->menu.items[id];

    if(pos < 0)
        pos = item->used ? item->pos : 0;

    *item = (tic_menu_item){
        .used = true,
        .disabled = !enabled,
        .parent = valid(parent) && parent != id ? parent : -1,
    };

    copyText(item->label, sizeof item->label, label);
    copyText(item->values, sizeof item->values, values);

    const s32 count = tic_core_menu_count(item);
    item->pos = count ? MIN(pos, count - 1) : 0;

    core->menu.changes++;
}

s32 tic_api_menuget(tic_mem* memory, s32 id)
{
    const tic_menu_item* item = tic_core_menu_item(memory, id);

    return item && *item->values ? item->pos : -1;
}

void tic_api_menudel(tic_mem* memory, s32 id)
{
    tic_core* core = (tic_core*)memory;

    core->menu.changes++;

    if(id == -1)
        ZEROMEM(core->menu.items);

    if(!tic_core_menu_item(memory, id))
        return;

    core->menu.items[id].used = false;

    // it is gone already, so items inside each other end
    for(s32 i = 0; i < TIC_MENU_ITEMS; i++)
        if(core->menu.items[i].used && core->menu.items[i].parent == id)
            tic_api_menudel(memory, i);
}

void tic_api_menuopen(tic_mem* memory, s32 id)
{
    tic_core* core = (tic_core*)memory;

    core->menu.open = true;
    core->menu.openId = id;
    core->menu.openRow = core->menu.chosen;
    core->menu.close = false;
}

void tic_api_menuclose(tic_mem* memory)
{
    tic_core* core = (tic_core*)memory;

    core->menu.open = false;
    core->menu.close = true;
}

void tic_core_menu_load(tic_mem* memory)
{
    tic_core* core = (tic_core*)memory;
    const tic_script* script = tic_get_script(memory);

    tic_api_menudel(memory, -1);
    core->menu.open = core->menu.close = false;

    char line[TIC_MENU_ITEMS * 2];
    copyText(line, sizeof line, script ? tic_tool_metatag(memory->cart.code.data, "menu", script->singleComment) : "");

    s32 id = 0;
    char* save = NULL;

    for(const char* label = tic_strtok_r(line, " ", &save); label; label = tic_strtok_r(NULL, " ", &save))
        tic_api_menuset(memory, id++, label, "", 0, -1, true);
}

s32 tic_core_menu_list(tic_mem* memory, s32 parent, s32* ids)
{
    s32 count = 0;

    for(s32 i = 0; i < TIC_MENU_ITEMS; i++)
    {
        const tic_menu_item* item = tic_core_menu_item(memory, i);

        // inside an item that is not there is the top: it shows, at least
        if(item && (tic_core_menu_item(memory, item->parent) ? item->parent : -1) == parent)
        {
            if(ids)
                ids[count] = i;

            count++;
        }
    }

    return count;
}

void tic_core_menu_move(tic_mem* memory, s32 id, s32 pos)
{
    tic_core* core = (tic_core*)memory;
    const tic_menu_item* item = tic_core_menu_item(memory, id);

    if(item && pos >= 0 && pos < tic_core_menu_count(item))
        core->menu.items[id].pos = pos;
}

bool tic_core_menu_asked(tic_mem* memory, s32* parent, s32* row)
{
    tic_core* core = (tic_core*)memory;

    if(!core->menu.open)
        return false;

    core->menu.open = false;

    *parent = valid(core->menu.openId) && tic_core_menu_list(memory, core->menu.openId, NULL) ? core->menu.openId : -1;
    *row = core->menu.openRow;

    return tic_core_menu_list(memory, *parent, NULL) > 0;
}

void tic_core_menu_call(tic_mem* memory, s32 id)
{
    tic_core* core = (tic_core*)memory;

    core->menu.close = false;
    core->menu.chosen = id;
    tic_get_script(memory)->callback.menu(memory, id, NULL);
    core->menu.chosen = -1;
}

// What MENU() told the host while the cart was paused.
static struct
{
    ErrorOutput error;
    bool failed;
    bool exit;
} Paused;

static void onError(void* data, const char* info)
{
    Paused.failed = true;
    Paused.error(data, info);
}

static void onExit(void* data)
{
    (void)data;
    Paused.exit = true;
}

tic_menu_result tic_core_menu_call_paused(tic_mem* memory, s32 id)
{
    tic_core* core = (tic_core*)memory;
    tic_tick_data* data = core->data;

    // the host's screen is in the memory of the machine, where the cart's goes
    struct
    {
        tic_core_state_data state;
        tic_ram ram;
        u8 input;
    }* host = data ? malloc(sizeof *host) : NULL;

    if(!host)
        return TIC_MENU_FAILED;

    host->state = core->state;
    memcpy(&host->ram, memory->ram, sizeof host->ram);
    host->input = memory->input.data;

    tic_core_resume(memory);

    const ExitCallback exit = data->exit;
    const u32 resets = core->resets;

    Paused.error = data->error;
    Paused.failed = Paused.exit = false;
    data->error = onError;
    data->exit = onExit;

    tic_core_menu_call(memory, id);

    data->error = Paused.error;
    data->exit = exit;

    tic_menu_result result = Paused.failed      ? TIC_MENU_FAILED
                             : Paused.exit      ? TIC_MENU_EXIT
                             : core->menu.close ? TIC_MENU_CLOSE
                                                : TIC_MENU_STAY;

    if(!Paused.failed && !core->state.initialized)
        result = TIC_MENU_RESET;

    // After an error the host may be at its console by now, with a state of
    // its own: there is no pause to go back to.
    if(!Paused.failed || core->resets == resets)
    {
        tic_core_pause(memory);

        core->state = host->state;
        memcpy(memory->ram, &host->ram, sizeof host->ram);
        memory->input.data = host->input;
    }

    free(host);

    return result;
}
