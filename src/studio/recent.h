// The carts opened or saved last, for the RECENT menu. A cart of the studio's
// folder is kept by its path from there, "games/snake.tico", so the list still
// works when the folder moves; any other cart, by its whole path.
#pragma once

#include "lines.h"
#include "rom.h"

#define RECENT_MAX 8

typedef struct
{
    tic_fs* fs;
    Lines carts;
    char seen[TICNAME_MAX]; // the path of the open cart, once looked at
} Recent;

void recent_init(Recent* recent, tic_fs* fs);
void recent_free(Recent* recent);

// Looks at the open cart, and puts it on the list if it is another one and it
// is a file here: a cart of the site or one that was never saved is not.
void recent_update(Recent* recent, const CartName* cart);

// By age: 0 is the cart opened last. NULL past the end.
const char* recent_path(const Recent* recent, s32 index);
void recent_remove(Recent* recent, s32 index);

// The file's name, with its folder when another cart on the list has the same.
void recent_label(const Recent* recent, s32 index, char* out, s32 size);

// Whether the path is a whole one, and not one from the studio's folder.
bool recent_outside(const char* path);
