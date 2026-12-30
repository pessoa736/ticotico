/* The on-screen controls with no window: sokol_gfx draws into its dummy
 * backend, so what is left is the geometry — what a finger holds, and what
 * moves under it while it is down.
 *
 * Target controls-test in cmake/tests.cmake; `ctest -R controls` runs it.
 */
#define SOKOL_DUMMY_BACKEND
#define SOKOL_GFX_IMPL
#include "sokol_gfx.h"
#undef SOKOL_GFX_IMPL

#include "system/sokol/controls.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// A phone held upright. The keyboard is as wide as it is, with square cells.
#define Width    720.0f
#define Height   1520.0f
#define Keyboard (Width * Rows / Cols)

// One update, and enough of them for whatever slides to arrive.
#define Frame  (1.0f / 60.0f)
#define Second 60

static const tic_key Layout[] =
    {
#include "system/kbdlayout.inl"
};

enum
{
    Cols = 22,
    Rows = 17,
};

static ControlsInput phone(ControlsMode mode)
{
    return (ControlsInput){
        .width = Width,
        .height = Height,
        .mode = mode,
        .portrait = true,
        .visible = true,
        .dt = Frame,
    };
}

static void frames(const ControlsInput* input, s32 count)
{
    for(s32 i = 0; i < count; i++)
        controls_update(input);
}

// Puts the controls away, whatever the test before this one left out.
static void hide(ControlsMode mode)
{
    ControlsInput input = phone(mode);
    input.visible = false;

    frames(&input, Second);
    assert(!controls_state()->visible);
}

static ControlsInput finger(ControlsMode mode, float x, float y)
{
    ControlsInput input = phone(mode);

    input.pointers[0] = (ControlsPointer){.x = x, .y = y, .down = true};
    input.pointerCount = 1;

    return input;
}

// A finger on a key of the keyboard, where that key is once the keyboard is
// all the way out at the bottom of the screen.
static ControlsInput fingerOnKey(tic_key key)
{
    s32 cell = 0;
    while(Layout[cell] != key)
        cell++;

    return finger(controls_mode_keyboard,
                  ((float)(cell % Cols) + 0.5f) * Width / Cols,
                  Height - Keyboard + ((float)(cell / Cols) + 0.5f) * Keyboard / Rows);
}

static s32 keysHeld(void)
{
    s32 count = 0;

    for(s32 i = 0; i < tic_keys_count; i++)
        if(controls_state()->keys[i])
            count++;

    return count;
}

// The machine's screen has the whole window.
static bool pictureIsWhole(void)
{
    const ControlsState* state = controls_state();

    return fabsf(state->y) < 1.0f && fabsf(state->h - Height) < 1.0f;
}

// The touch that brings the keyboard in is not a key: the keyboard grew under
// the finger, and typed every key of the column it passed.
static void testTheWakingTouchTypesNothing(void)
{
    hide(controls_mode_keyboard);

    const ControlsInput down = fingerOnKey(tic_key_n);

    for(s32 i = 0; i < Second; i++)
    {
        controls_update(&down);
        assert(keysHeld() == 0);
        assert(controls_state()->claimed == 0);
    }

    // The finger is up, so the keyboard is in and the same place is the key.
    const ControlsInput up = phone(controls_mode_keyboard);
    frames(&up, Second);
    assert(controls_state()->visible);

    frames(&down, 1);
    assert(keysHeld() == 1 && controls_state()->keys[tic_key_n]);
    assert(controls_state()->claimed == 1);

    puts("the waking touch types nothing ok");
}

// Nor does it lose the button it was on: the picture stays under the finger
// until it is up, and only then makes room for the keyboard.
static void testThePictureStaysUnderTheFinger(void)
{
    hide(controls_mode_keyboard);
    assert(pictureIsWhole());

    const ControlsInput down = finger(controls_mode_keyboard, Width / 2, Height / 2);

    for(s32 i = 0; i < Second; i++)
    {
        controls_update(&down);
        assert(pictureIsWhole());
    }

    const ControlsInput up = phone(controls_mode_keyboard);
    frames(&up, Second);
    assert(controls_state()->y + controls_state()->h <= Height - Keyboard);

    puts("the picture stays under the finger ok");
}

// A thumb that rests where a button of the gamepad will be is on that button:
// the pad comes in under it, and holds what it finds there.
static void testTheGamepadComesInUnderTheThumb(void)
{
    hide(controls_mode_gamepad);

    const ControlsInput up = phone(controls_mode_gamepad);
    frames(&up, Second);

    // The four sides of the direction pad are drawn first, and A is next.
    const ControlsQuad a = controls_state()->quads[4];

    hide(controls_mode_gamepad);

    const ControlsInput down = finger(controls_mode_gamepad, a.x + a.w / 2, a.y + a.h / 2);
    frames(&down, Second);
    assert(controls_state()->gamepad.a);
    assert(!controls_state()->gamepad.b && !controls_state()->gamepad.x && !controls_state()->gamepad.y);

    puts("the gamepad comes in under the thumb ok");
}

// A tap: the finger down on a key, and up again.
static void tap(tic_key key, bool sticky)
{
    ControlsInput down = fingerOnKey(key);
    ControlsInput up = phone(controls_mode_keyboard);

    down.sticky = up.sticky = sticky;
    frames(&down, 3);
    frames(&up, 3);
}

static void showKeyboard(void)
{
    ControlsInput up = phone(controls_mode_keyboard);

    hide(controls_mode_keyboard);
    up.sticky = true;
    frames(&up, Second);
    assert(controls_state()->visible && keysHeld() == 0);
}

// One finger types a shortcut: the modifier stays after its tap, takes any
// number of keys, and goes with the next tap.
static void testATapHoldsAModifier(void)
{
    static const tic_key Keys[] = {tic_key_shift, tic_key_ctrl, tic_key_alt};

    for(s32 i = 0; i < COUNT_OF(Keys); i++)
    {
        showKeyboard();
        tap(Keys[i], true);
        assert(keysHeld() == 1 && controls_state()->keys[Keys[i]]);

        for(s32 k = 0; k < 2; k++)
        {
            ControlsInput down = fingerOnKey(tic_key_c);
            down.sticky = true;
            frames(&down, 3);
            assert(keysHeld() == 2 && controls_state()->keys[Keys[i]] && controls_state()->keys[tic_key_c]);

            tap(tic_key_c, true);
            assert(keysHeld() == 1 && controls_state()->keys[Keys[i]]);
        }

        tap(Keys[i], true);
        assert(keysHeld() == 0);
    }

    // Two of them, one after the other.
    tap(tic_key_ctrl, true);
    tap(tic_key_shift, true);
    assert(keysHeld() == 2);
    tap(tic_key_ctrl, true);
    assert(keysHeld() == 1 && controls_state()->keys[tic_key_shift]);

    puts("a tap holds a modifier ok");
}

// With two fingers it is the key it always was: held for the other one, on
// the keyboard or on the picture, and let go with its own.
static void testAHeldModifierIsNotATap(void)
{
    const ControlsPointer others[] = {fingerOnKey(tic_key_c).pointers[0], {.x = Width / 2, .y = 100, .down = true}};

    for(s32 i = 0; i < COUNT_OF(others); i++)
    {
        showKeyboard();

        ControlsInput shift = fingerOnKey(tic_key_shift);
        shift.sticky = true;
        frames(&shift, 3);

        ControlsInput both = shift;
        both.pointers[1] = others[i];
        both.pointerCount = 2;
        frames(&both, 3);
        assert(controls_state()->keys[tic_key_shift]);

        frames(&shift, 3);

        ControlsInput up = phone(controls_mode_keyboard);
        up.sticky = true;
        frames(&up, 3);
        assert(keysHeld() == 0);
    }

    puts("a held modifier is not a tap ok");
}

// Nothing stays held where it cannot be seen, nor in a running cart.
static void testAModifierIsLetGo(void)
{
    showKeyboard();
    tap(tic_key_ctrl, true);
    assert(keysHeld() == 1);
    showKeyboard();

    tap(tic_key_ctrl, true);
    tap(tic_key_a, false);
    assert(keysHeld() == 0);

    tap(tic_key_shift, false);
    assert(keysHeld() == 0);

    puts("a modifier is let go ok");
}

int main(void)
{
    tic_cartridge* cart = calloc(1, sizeof(tic_cartridge));

    sg_setup(&(sg_desc){0});
    controls_init(cart);

    testTheWakingTouchTypesNothing();
    testThePictureStaysUnderTheFinger();
    testTheGamepadComesInUnderTheThumb();
    testATapHoldsAModifier();
    testAHeldModifierIsNotATap();
    testAModifierIsLetGo();

    controls_shutdown();
    sg_shutdown();
    free(cart);

    puts("controls ok");
    return 0;
}
