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

#include "mainmenu.h"
#include "studio/screens/menu.h"
#include "studio/system.h"
#include "core/core.h"
#include "script.h"
#include "tic_assert.h"
#include "tools.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    tic_mapping mapping;
    s32 index;
    s32 key;
} Gamepads;

// A row of the game menu: the item it is, and its values when it has them.
typedef struct
{
    StudioMainMenu* main;
    s32 id;
    MenuOption option;
    char values[TIC_MENU_VALUES];
} GameRow;

struct StudioMainMenu
{
    MainMenuDeps deps;

    tic_mem* tic;
    Menu* menu;
    struct StudioOptions* options;

    // The game menu, while it shows: one submenu of it at a time.
    struct
    {
        MenuItem* items;
        GameRow* rows;
        s32 count;

        s32 parent;  // the item it is inside, -1 at the top
        s32 opened;  // where menuopen() opened it: back from there is the game
        bool byCart; // menuopen() opened it
        u32 changes; // the items it shows (core->menu.changes)
        s32 moved;   // the item whose value the player changed, or -1
    } game;

    Gamepads gamepads;
};

// clang-format off
#define OPTION_VALUES(...)                          \
    .values = (const char*[])__VA_ARGS__,           \
    .count = COUNT_OF(((const char*[])__VA_ARGS__))
// clang-format on

static void showMainMenu(void* data, s32 pos);
static void onBackFromOptionsMenu(void* data, s32 pos);

StudioMainMenu* mainmenu_init(const MainMenuDeps* deps)
{
    StudioMainMenu* main = NEW(StudioMainMenu);

    *main = (StudioMainMenu){
        .deps = *deps,
        .menu = deps->menu,
        .options = deps->options,
        .tic = deps->tic,
        .gamepads.key = -1,
        .game = {.parent = -1, .moved = -1},
    };

    showMainMenu(main, 0);

    return main;
}

static void initGamepadMenu(StudioMainMenu* menu);

bool mainmenu_keyboard(StudioMainMenu* main)
{
    if(main && main->gamepads.key >= 0)
    {
        tic_key key = *main->tic->ram->input.keyboard.keys;
        if(key > tic_key_unknown)
        {
            main->gamepads.mapping.data[main->gamepads.index * TIC_BUTTONS + main->gamepads.key] = key;
            initGamepadMenu(main);
        }

        return true;
    }

    return false;
}

static const char OffValue[] = "OFF";
static const char OnValue[] = "ON";

#if !defined(__ANDROID__)
static s32 optionFullscreenGet(void* data)
{
    (void)data;
    return tic_sys_fullscreen_get() ? 1 : 0;
}

static void optionFullscreenSet(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    tic_sys_fullscreen_set(main->options->fullscreen = (pos == 1));
}

static MenuOption FullscreenOption =
    {
        OPTION_VALUES({OffValue, OnValue}),
        optionFullscreenGet,
        optionFullscreenSet,
};

#endif

static s32 optionIntegerScaleGet(void* data)
{
    StudioMainMenu* main = data;
    return main->options->integerScale ? 1 : 0;
}

static void optionIntegerScaleSet(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    main->options->integerScale = (pos == 1);
}

static MenuOption IntegerScaleOption =
    {
        OPTION_VALUES({OffValue, OnValue}),
        optionIntegerScaleGet,
        optionIntegerScaleSet,
};

#if defined(BUILD_RENDER_CACHE)
static s32 optionDrawCacheGet(void* data)
{
    StudioMainMenu* main = data;
    return main->options->drawCache ? 1 : 0;
}

static void optionDrawCacheSet(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    main->options->drawCache = (pos == 1);
    tic_core_draw_cache_set_enabled(main->tic, main->options->drawCache);
}

static MenuOption DrawCacheOption =
    {
        OPTION_VALUES({OffValue, OnValue}),
        optionDrawCacheGet,
        optionDrawCacheSet,
};
#endif

#if defined(CRT_SHADER_SUPPORT)
static s32 optionCrtMonitorGet(void* data)
{
    StudioMainMenu* main = data;
    return main->options->crt ? 1 : 0;
}

static void optionCrtMonitorSet(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    main->options->crt = pos == 1;
}

static MenuOption CrtMonitorOption =
    {
        OPTION_VALUES({OffValue, OnValue}),
        optionCrtMonitorGet,
        optionCrtMonitorSet,
};

#endif

// A layer that makes its window before the studio reads its config can never
// honor this: sokol's cannot, so it runs at the display's rate and the menu
// does not offer what it cannot do.
#if !defined(VSYNC_ALWAYS_ON)
static s32 optionVSyncGet(void* data)
{
    StudioMainMenu* main = data;
    return main->options->vsync ? 1 : 0;
}

static void optionVSyncSet(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    main->options->vsync = pos == 1;
}

static MenuOption VSyncOption =
    {
        OPTION_VALUES({OffValue, OnValue}),
        optionVSyncGet,
        optionVSyncSet,
};
#endif

static s32 optionVolumeGet(void* data)
{
    StudioMainMenu* main = data;
    return main->options->volume;
}

static void optionVolumeSet(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    main->options->volume = pos;
}

static MenuOption VolumeOption =
    {
        OPTION_VALUES(
            {
                "00",
                "01",
                "02",
                "03",
                "04",
                "05",
                "06",
                "07",
                "08",
                "09",
                "10",
                "11",
                "12",
                "13",
                "14",
                "15",
            }),
        optionVolumeGet,
        optionVolumeSet,
};

static void showGamepadMenu(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;
    main->gamepads.index = 0;
    main->gamepads.mapping = main->options->mapping;

    initGamepadMenu(main);
}

enum
{
#if defined(CRT_SHADER_SUPPORT)
    OptionsMenu_CrtMonitorOption,
#endif
#if !defined(VSYNC_ALWAYS_ON)
    OptionsMenu_VSyncOption,
#endif
#if !defined(__ANDROID__)
    OptionsMenu_FullscreenOption,
#endif
    OptionsMenu_IntegerScaleOption,
#if defined(BUILD_RENDER_CACHE)
    OptionsMenu_DrawCacheOption,
#endif
    OptionsMenu_VolumeOption,
    OptionsMenu_Gamepad,
    OptionsMenu_Separator,
    OptionsMenu_Back,
};

static const MenuItem OptionMenu[] =
    {
#if defined(CRT_SHADER_SUPPORT)
        {.label = "CRT MONITOR", .option = &CrtMonitorOption},
#endif
#if !defined(VSYNC_ALWAYS_ON)
        {.label = "VSYNC", .option = &VSyncOption, .help = "VSYNC needs restart!"},
#endif
#if !defined(__ANDROID__)
        {.label = "FULLSCREEN", .option = &FullscreenOption},
#endif
        {.label = "INTEGER SCALE", .option = &IntegerScaleOption},
#if defined(BUILD_RENDER_CACHE)
        {.label = "DRAW CACHE", .option = &DrawCacheOption, .help = "Cache draw calls for CPU saving"},
#endif
        {.label = "VOLUME", .option = &VolumeOption},
        {.label = "SETUP GAMEPAD", .handler = showGamepadMenu},
        {.label = ""},
        {.label = "BACK", .handler = onBackFromOptionsMenu, .back = true},
};

// The menu cursor is an index into the table — a submenu returns to
// OptionsMenu_<row> (menu.c backDone) — so an entry added to one and not to
// the other silently points every later row one off. The autosave row did
// exactly that; the assert is what catches the next one.
static_assert(COUNT_OF(OptionMenu) == OptionsMenu_Back + 1, "OptionMenuCount");

static void showOptionsMenu(void* data, s32 pos);
static void onResumeGame(void* data, s32 pos);
static void showGameList(StudioMainMenu* main, s32 parent, s32 row);

static void gameMenuHandler(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    const s32 id = main->game.rows[pos].id;

    // The menu can also be opened in the studio, where there is no pause to
    // return to: start the cart as RUN would.
    onResumeGame(data, pos);

    tic_core_menu_call(main->tic, id);
}

static void freeItems(StudioMainMenu* main)
{
    for(s32 i = 0; i < main->game.count; i++)
    {
        free((void*)main->game.items[i].label);
        free((void*)main->game.rows[i].option.values);
    }

    FREE(main->game.items);
    FREE(main->game.rows);
    main->game.items = NULL;
    main->game.rows = NULL;
    main->game.count = 0;
}

void mainmenu_free(StudioMainMenu* menu)
{
    if(menu)
        freeItems(menu);

    FREE(menu);
}

static s32 gameValueGet(void* data)
{
    const GameRow* row = data;
    const s32 pos = tic_api_menuget(row->main->tic, row->id);

    return MAX(pos, 0);
}

static void gameValueSet(void* data, s32 pos)
{
    const GameRow* row = data;

    // mainmenu_tick calls the cart, when the widget is done with its items
    tic_core_menu_move(row->main->tic, row->id, pos);
    row->main->game.moved = row->id;
}

static void onGameSubmenu(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    showGameList(main, main->game.rows[pos].id, -1);
}

// The submenu an item is in, -1 at the top.
static s32 gameParent(const StudioMainMenu* main, s32 id)
{
    const tic_menu_item* item = tic_core_menu_item(main->tic, id);

    return item && tic_core_menu_item(main->tic, item->parent) ? item->parent : -1;
}

// Where the cursor is after going back: at the item this submenu is of.
static s32 gameBackRow(const StudioMainMenu* main)
{
    s32 ids[TIC_MENU_ITEMS];
    const s32 count = tic_core_menu_list(main->tic, gameParent(main, main->game.parent), ids);

    for(s32 i = 0; i < count; i++)
        if(ids[i] == main->game.parent)
            return i;

    return 0;
}

static void onGameBack(void* data, s32 pos)
{
    StudioMainMenu* main = data;

    if(main->game.byCart && main->game.parent == main->game.opened)
        onResumeGame(data, pos);
    else if(main->game.parent == -1)
        showMainMenu(data, pos);
    else
        showGameList(main, gameParent(main, main->game.parent), main->game.parent);
}

// The values "OFF|ON" of an item, for the widget.
static void initGameValues(GameRow* row, const tic_menu_item* item)
{
    const s32 count = tic_core_menu_count(item);
    const char** values = malloc(sizeof *values * (size_t)count);
    char* save = row->values;

    memcpy(row->values, item->values, sizeof row->values);

    for(s32 i = 0; i < count; i++)
    {
        values[i] = save;
        save += strcspn(save, "|");

        if(*save)
            *save++ = '\0';
    }

    row->option = (MenuOption){
        .values = values,
        .count = count,
        .get = gameValueGet,
        .set = gameValueSet,
        .data = row,
    };
}

// The rows of a submenu of the game menu, then a blank line and BACK.
static void initGameItems(StudioMainMenu* main, s32 parent)
{
    tic_mem* tic = main->tic;
    s32 ids[TIC_MENU_ITEMS];

    freeItems(main);

    main->game.parent = parent;
    main->game.changes = ((tic_core*)tic)->menu.changes;

    const s32 count = tic_core_menu_list(tic, parent, ids);

    if(count == 0 && parent == -1)
        return;

    main->game.count = count + 2;
    main->game.items = calloc((size_t)main->game.count, sizeof *main->game.items);
    main->game.rows = calloc((size_t)main->game.count, sizeof *main->game.rows);

    for(s32 i = 0; i < count; i++)
    {
        const tic_menu_item* item = tic_core_menu_item(tic, ids[i]);
        GameRow* row = &main->game.rows[i];

        row->main = main;
        row->id = ids[i];

        main->game.items[i] = (MenuItem){.label = strdup(item->label), .disabled = item->disabled};

        if(*item->values)
        {
            initGameValues(row, item);
            main->game.items[i].option = &row->option;
        }
        else
            main->game.items[i].handler = tic_core_menu_list(tic, ids[i], NULL) ? onGameSubmenu : gameMenuHandler;
    }

    main->game.rows[count].id = main->game.rows[count + 1].id = -1;
    main->game.items[count] = (MenuItem){.label = strdup("")};
    main->game.items[count + 1] = (MenuItem){.label = strdup("BACK"), .handler = onGameBack, .back = true};
}

static s32 gameRow(const StudioMainMenu* main, s32 id)
{
    for(s32 i = 0; i < main->game.count - 2; i++)
        if(main->game.rows[i].id == id)
            return i;

    return 0;
}

static void showGameList(StudioMainMenu* main, s32 parent, s32 row)
{
    initGameItems(main, parent);
    menu_init(main->menu, main->game.items, main->game.count, gameRow(main, row), gameBackRow(main), onGameBack, main);
}

static void showGameMenu(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;
    main->game.byCart = false;
    showGameList(main, -1, -1);
}

void mainmenu_open(StudioMainMenu* main, s32 parent, s32 row)
{
    main->game.byCart = true;
    main->game.opened = parent;
    showGameList(main, parent, row);
}

// The cart changed its items: the same submenu, or the top when it is gone.
static void updateGameMenu(StudioMainMenu* main)
{
    const s32 pos = menu_pos(main->menu);
    const s32 id = pos < main->game.count ? main->game.rows[pos].id : -1;
    const s32 parent = main->game.parent;

    if(tic_core_menu_list(main->tic, parent, NULL))
    {
        const bool back = id == -1;

        initGameItems(main, parent);
        menu_update(main->menu, main->game.items, main->game.count,
                    back ? main->game.count - 1 : gameRow(main, id), gameBackRow(main));
    }
    else if(tic_core_menu_list(main->tic, -1, NULL))
    {
        main->game.opened = -1;
        showGameList(main, -1, -1);
    }
    else if(main->game.byCart)
        onResumeGame(main, 0);
    else
        showMainMenu(main, 0);
}

void mainmenu_tick(StudioMainMenu* main)
{
    const s32 moved = main->game.moved;

    if(moved < 0)
        return;

    main->game.moved = -1;

    // a cart that is not running has no MENU() to call
    if(!main->deps.runPaused(main->deps.host))
        return;

    const tic_menu_result result = tic_core_menu_call_paused(main->tic, moved);
    s32 parent, row;

    if(result == TIC_MENU_FAILED)
        return; // the host left for its console

    main->deps.savePaused(main->deps.host);

    if(result == TIC_MENU_EXIT)
    {
        // the run ends as the cart would end it
        onResumeGame(main, 0);
        tic_api_exit(main->tic);
    }
    else if(result == TIC_MENU_CLOSE || result == TIC_MENU_RESET)
        onResumeGame(main, 0);
    else if(tic_core_menu_asked(main->tic, &parent, &row))
        showGameList(main, parent, row);
    else if(main->game.changes != ((tic_core*)main->tic)->menu.changes)
        updateGameMenu(main);
}

static inline s32 mainMenuOffset(StudioMainMenu* menu)
{
    // Only the game menu of the loaded cart can be missing, so the entry
    // point is the item right after it. Skipping further (#2889) hid RESUME
    // GAME and RESET GAME whenever no cart was loaded, which put a lone
    // CLOSE GAME on top of the menu.
    return menu->game.count ? 0 : 1;
}

static void onBackFromOptionsMenu(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    main->deps.saveOptions(main->deps.host);

    showMainMenu(data, pos);
}

static void onResumeGame(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;

    // Opened in the studio, there is no pause to return to; start the cart.
    if(main->deps.runPaused(main->deps.host))
        main->deps.resume(main->deps.host);
    else
        main->deps.run(main->deps.host);
}

// The back of the top level menu (ESC or the gamepad's B): the menu sits over
// a paused run and belongs to whoever started it — a player's run resumes
// under it, while a dev run, a menu opened in the studio, and a run whose
// pause a reload cleared step out to runFrom. The same step ESC takes in RUN
// mode, so a run of a cart with a game menu is left with ESC ESC instead of a
// walk to CLOSE GAME (#2937).
static void onMenuBack(void* data, s32 pos)
{
    StudioMainMenu* main = data;

    if(main->deps.menuOverPlayerRun(main->deps.host))
        onResumeGame(data, pos);
    else
        main->deps.leave(main->deps.host);
}

static void onResetGame(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;
    tic_api_reset(main->tic);
    main->deps.setRunMode(main->deps.host);
}

static void onExitStudio(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;
    main->deps.exitStudio(main->deps.host);
}

#if defined(BUILD_EDITORS) || defined(BUILD_SURF)
static void onExitGame(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;
    main->deps.exitGame(main->deps.host);
}
#endif

enum MainMenu
{
    MainMenu_GameMenu,
    MainMenu_ResumeGame,
    MainMenu_ResetGame,
#if defined(BUILD_EDITORS) || defined(BUILD_SURF)
    MainMenu_CloseGame,
#endif
    MainMenu_Options,
    MainMenu_Separator,
    MainMenu_Quit,
};

static const MenuItem MainMenu[] =
    {
        {.label = "GAME MENU", .handler = showGameMenu},
        {.label = "RESUME GAME", .handler = onResumeGame},
        {.label = "RESET GAME", .handler = onResetGame},
#if defined(BUILD_EDITORS)
        {.label = "CLOSE GAME", .handler = onExitGame, .help = "Press F1 to switch to editor"},
#elif defined(BUILD_SURF)
        {.label = "CLOSE GAME", .handler = onExitGame},
#endif
        {.label = "OPTIONS", .handler = showOptionsMenu},
        {.label = ""},
        {.label = "QUIT TICOTICO", .handler = onExitStudio},
};

static_assert(COUNT_OF(MainMenu) == MainMenu_Quit + 1, "MainMenuCount");

static void showMainMenu(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;

    // a cart that is not running has the menu of its "menu:" line
    if(!main->deps.runPaused(main->deps.host))
        tic_core_menu_load(main->tic);

    initGameItems(main, -1);

    s32 offset = mainMenuOffset(main);
    menu_init(main->menu, MainMenu + offset, COUNT_OF(MainMenu) - offset, 0, 0, main->deps.isCartLoaded(main->deps.host) ? onMenuBack : NULL, main);
}

static void showOptionsMenuPos(void* data, s32 pos)
{
    StudioMainMenu* main = data;

    s32 offset = mainMenuOffset(main);
    menu_init(main->menu, OptionMenu, COUNT_OF(OptionMenu), pos, MainMenu_Options - offset, onBackFromOptionsMenu, main);
}

static void showOptionsMenu(void* data, s32 pos)
{
    (void)pos;
    showOptionsMenuPos(data, OptionsMenu_VolumeOption);
}

static void resetGamepadMenu(void* data, s32 pos);

static char MappingItems[TIC_BUTTONS][sizeof "RIGHT - RIGHT"];

static const char* const ButtonLabels[] =
    {
        "UP",
        "DOWN",
        "LEFT",
        "RIGHT",
        "A",
        "B",
        "X",
        "Y",
};

enum
{
    GamepadMenu_Index,
    GamepadMenu_Separator,
    GamepadMenu_Gamepad0,
    GamepadMenu_Gamepad1,
    GamepadMenu_Gamepad2,
    GamepadMenu_Gamepad3,
    GamepadMenu_Gamepad4,
    GamepadMenu_Gamepad5,
    GamepadMenu_Gamepad6,
    GamepadMenu_Gamepad7,
    GamepadMenu_Separator2,
    GamepadMenu_Save,
    GamepadMenu_Clear,
    GamepadMenu_Reset,
    GamepadMenu_Back,
};

static void assignMapping(void* data, s32 pos)
{
    StudioMainMenu* main = data;

    main->gamepads.key = pos - GamepadMenu_Gamepad0;

    static const char Fmt[] = "to assign to (%s) button...";
    static char str[sizeof Fmt + STRLEN("RIGHT")];

    static const MenuItem AssignKeyMenu[] =
        {
            {.label = "Please, press a key you want"},
            {.label = str},
        };

    sprintf(str, Fmt, ButtonLabels[main->gamepads.key]);

    menu_init(main->menu, AssignKeyMenu, COUNT_OF(AssignKeyMenu), 1, 0, NULL, main);
}

static void initGamepadButtons(StudioMainMenu* menu)
{
    static const char* const KeysList[] =
        {
            "...",
            "A",
            "B",
            "C",
            "D",
            "E",
            "F",
            "G",
            "H",
            "I",
            "J",
            "K",
            "L",
            "M",
            "N",
            "O",
            "P",
            "Q",
            "R",
            "S",
            "T",
            "U",
            "V",
            "W",
            "X",
            "Y",
            "Z",
            "0",
            "1",
            "2",
            "3",
            "4",
            "5",
            "6",
            "7",
            "8",
            "9",
            "-",
            "=",
            "[",
            "]",
            "\\",
            ";",
            "'",
            "`",
            ",",
            ".",
            "/",
            "SPCE",
            "TAB",
            "RET",
            "BACKS",
            "DEL",
            "INS",
            "PGUP",
            "PGDN",
            "HOME",
            "END",
            "UP",
            "DOWN",
            "LEFT",
            "RIGHT",
            "CAPS",
            "CTRL",
            "SHIFT",
            "ALT",
            "ESC",
            "F1",
            "F2",
            "F3",
            "F4",
            "F5",
            "F6",
            "F7",
            "F8",
            "F9",
            "F10",
            "F11",
            "F12",
            "NP0",
            "NP1",
            "NP2",
            "NP3",
            "NP4",
            "NP5",
            "NP6",
            "NP7",
            "NP8",
            "NP9",
            "NP+",
            "NP-",
            "NP*",
            "NP/",
            "NPENT",
            "NP.",
        };

    for(s32 i = 0, index = menu->gamepads.index * TIC_BUTTONS; i != TIC_BUTTONS; ++i)
        sprintf(MappingItems[i], "%-5s - %-5s", ButtonLabels[i], KeysList[menu->gamepads.mapping.data[index++]]);
}

static s32 optionGamepadGet(void* data)
{
    StudioMainMenu* main = data;
    return main->gamepads.index;
}

static void optionGamepadSet(void* data, s32 pos)
{
    StudioMainMenu* main = data;
    main->gamepads.index = pos;
    initGamepadButtons(main);
}

static MenuOption GamepadOption =
    {
        OPTION_VALUES({"1", "2", "3", "4"}),
        optionGamepadGet,
        optionGamepadSet,
};

static void clearGamepadMenu(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;
    ZEROMEM(main->gamepads.mapping);
    initGamepadMenu(main);
}

static void saveGamepadMenu(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;

    main->options->mapping = main->gamepads.mapping;
    showOptionsMenuPos(data, OptionsMenu_Gamepad);
}

static void initGamepadMenu(StudioMainMenu* main)
{
    static const MenuItem GamepadMenu[] =
        {
            {.label = "GAMEPAD", .option = &GamepadOption},
            {.label = ""},

            {.label = MappingItems[0], .handler = assignMapping},
            {.label = MappingItems[1], .handler = assignMapping},
            {.label = MappingItems[2], .handler = assignMapping},
            {.label = MappingItems[3], .handler = assignMapping},
            {.label = MappingItems[4], .handler = assignMapping},
            {.label = MappingItems[5], .handler = assignMapping},
            {.label = MappingItems[6], .handler = assignMapping},
            {.label = MappingItems[7], .handler = assignMapping},

            {.label = ""},
            {.label = "SAVE MAPPING", .handler = saveGamepadMenu},
            {.label = "CLEAR MAPPING", .handler = clearGamepadMenu},
            {.label = "RESET TO DEFAULTS", .handler = resetGamepadMenu},
            {.label = "BACK", .handler = showOptionsMenu, .back = true},
        };

    static_assert(COUNT_OF(GamepadMenu) == GamepadMenu_Back + 1, "GamepadMenuCount");

    initGamepadButtons(main);

    menu_init(main->menu, GamepadMenu, COUNT_OF(GamepadMenu),
              main->gamepads.key < 0 ? GamepadMenu_Gamepad0 : main->gamepads.key + GamepadMenu_Gamepad0,
              OptionsMenu_Gamepad, showOptionsMenu, main);

    main->gamepads.key = -1;
}

static void resetGamepadMenu(void* data, s32 pos)
{
    (void)pos;
    StudioMainMenu* main = data;
    main->gamepads.index = 0;
    ZEROMEM(main->gamepads.mapping);
    tic_sys_default_mapping(&main->gamepads.mapping);
    initGamepadMenu(main);
}
