// The API of a cart in Rust: `mod tic80; use tic80::*;` in its main file. It is
// the tic80.rs of TIC-80's template (templates/rust), with the vVPU, print!
// and font! without options, and messages for a panic and a full memory.
// Ticotico puts this file beside the cart's when it calls rustc.

// Because this isn't in a separate crate, we have to allow unused code to silence the warnings.
#![allow(dead_code, unused_macros)]

use std::alloc::{GlobalAlloc, Layout, System};
use std::ffi::CString;
use std::ops::{Add, AddAssign, Div, DivAssign, Mul, MulAssign, Neg, Sub, SubAssign};

pub use sys::MouseInput;

// for the cart's other files: use crate::{print, tic80::*};, as print! is also
// a name of the standard library
pub use crate::{font, print, trace};

// Constants
pub const WIDTH: i32 = 240;
pub const HEIGHT: i32 = 136;

// TIC-80 RAM

#[expect(clippy::zero_ptr, reason = "consistency with others")]
pub const FRAMEBUFFER: *mut [u8; 16320] = 0x00000 as *mut [u8; 16320];
pub const TILES: *mut [u8; 8192] = 0x04000 as *mut [u8; 8192];
pub const SPRITES: *mut [u8; 8192] = 0x06000 as *mut [u8; 8192];
pub const MAP: *mut [u8; 32640] = 0x08000 as *mut [u8; 32640];
pub const GAMEPADS: *mut [u8; 4] = 0x0FF80 as *mut [u8; 4];
pub const MOUSE: *mut [u8; 4] = 0x0FF84 as *mut [u8; 4];
pub const KEYBOARD: *mut [u8; 4] = 0x0FF88 as *mut [u8; 4];
pub const SFX_STATE: *mut [u8; 16] = 0x0FF8C as *mut [u8; 16];
pub const SOUND_REGISTERS: *mut [u8; 72] = 0x0FF9C as *mut [u8; 72];
pub const WAVEFORMS: *mut [u8; 256] = 0x0FFE4 as *mut [u8; 256];
pub const SFX: *mut [u8; 4224] = 0x100E4 as *mut [u8; 4224];
pub const MUSIC_PATTERNS: *mut [u8; 11520] = 0x11164 as *mut [u8; 11520];
pub const MUSIC_TRACKS: *mut [u8; 408] = 0x13E64 as *mut [u8; 408];
pub const SOUND_STATE: *mut [u8; 4] = 0x13FFC as *mut [u8; 4];
pub const STEREO_VOLUME: *mut [u8; 4] = 0x14000 as *mut [u8; 4];
pub const PERSISTENT_RAM: *mut [u8; 1024] = 0x14004 as *mut [u8; 1024];
pub const SPRITE_FLAGS: *mut [u8; 512] = 0x14404 as *mut [u8; 512];
pub const SYSTEM_FONT: *mut [u8; 2048] = 0x14604 as *mut [u8; 2048];
pub const SYSTEM_FONT_ALT: *mut [u8; 2048] = 0x14EA4 as *mut [u8; 2048];

// The functions in the sys module follow the signatures as given in wasm.c.
// The wrapper functions are designed to be similar to the usual TIC-80 api.
pub mod sys {
    #[derive(Default)]
    #[repr(C)]
    pub struct MouseInput {
        pub x: i16,
        pub y: i16,
        pub scroll_x: i8,
        pub scroll_y: i8,
        pub left: bool,
        pub middle: bool,
        pub right: bool,
    }

    #[link(wasm_import_module = "env")]
    unsafe extern "C" {
        pub unsafe fn btn(index: i32) -> i32;
        pub unsafe fn btnp(index: i32, hold: i32, period: i32) -> bool;
        pub unsafe fn clip(x: i32, y: i32, width: i32, height: i32);
        pub unsafe fn cls(color: u8);
        pub unsafe fn circ(x: i32, y: i32, radius: i32, color: u8);
        pub unsafe fn circb(x: i32, y: i32, radius: i32, color: u8);
        pub unsafe fn elli(x: i32, y: i32, a: i32, b: i32, color: u8);
        pub unsafe fn ellib(x: i32, y: i32, a: i32, b: i32, color: u8);
        pub unsafe fn exit();
        pub unsafe fn fget(sprite_index: i32, flag: i8) -> bool;
        pub unsafe fn fset(sprite_index: i32, flag: i8, value: bool);
        pub unsafe fn font(
            text: *const u8,
            x: i32,
            y: i32,
            trans_colors: *const u8,
            trans_count: i8,
            char_width: i8,
            char_height: i8,
            fixed: bool,
            scale: i32,
            alt: bool,
        ) -> i32;
        pub unsafe fn key(index: i32) -> bool;
        pub unsafe fn keyp(index: i32, hold: i32, period: i32) -> bool;
        pub unsafe fn line(x0: f32, y0: f32, x1: f32, y1: f32, color: u8);
        // `remap` is not yet implemented by the TIC-80 WASM runtime, so for now its type is a raw i32.
        pub unsafe fn map(
            x: i32,
            y: i32,
            w: i32,
            h: i32,
            sx: i32,
            sy: i32,
            trans_colors: *const u8,
            color_count: i8,
            scale: i8,
            remap: i32,
        );
        // These clash with rustc builtins, so they are reimplemented in the wrappers.
        // pub fn memcpy(dest: i32, src: i32, length: i32);
        // pub fn memset(address: i32, value: i32, length: i32);
        pub unsafe fn mget(x: i32, y: i32) -> i32;
        pub unsafe fn mset(x: i32, y: i32, value: i32);
        pub unsafe fn mouse(mouse: *mut MouseInput);
        pub unsafe fn music(
            track: i32,
            frame: i32,
            row: i32,
            repeat: bool,
            sustain: bool,
            tempo: i32,
            speed: i32,
        );
        pub unsafe fn pix(x: i32, y: i32, color: i8) -> u8;
        pub unsafe fn peek(address: i32, bits: u8) -> u8;
        pub unsafe fn peek4(address: i32) -> u8;
        pub unsafe fn peek2(address: i32) -> u8;
        pub unsafe fn peek1(address: i32) -> u8;
        pub unsafe fn pmem(address: i32, value: i64) -> i32;
        pub unsafe fn poke(address: i32, value: u8, bits: u8);
        pub unsafe fn poke4(address: i32, value: u8);
        pub unsafe fn poke2(address: i32, value: u8);
        pub unsafe fn poke1(address: i32, value: u8);
        pub unsafe fn print(
            text: *const u8,
            x: i32,
            y: i32,
            color: i32,
            fixed: bool,
            scale: i32,
            alt: bool,
        ) -> i32;
        pub unsafe fn rect(x: i32, y: i32, w: i32, h: i32, color: u8);
        pub unsafe fn rectb(x: i32, y: i32, w: i32, h: i32, color: u8);
        pub unsafe fn sfx(
            sfx_id: i32,
            note: i32,
            octave: i32,
            duration: i32,
            channel: i32,
            volume_left: i32,
            volume_right: i32,
            speed: i32,
        );
        pub fn spr(
            id: i32,
            x: i32,
            y: i32,
            trans_colors: *const u8,
            color_count: i8,
            scale: i32,
            flip: i32,
            rotate: i32,
            w: i32,
            h: i32,
        );
        pub unsafe fn sync(mask: i32, bank: u8, to_cart: bool);
        pub unsafe fn time() -> f32;
        pub unsafe fn tstamp() -> u32;
        pub unsafe fn trace(text: *const u8, color: u8);
        pub unsafe fn menuset(
            id: i32,
            label: *const u8,
            values: *const u8,
            pos: i32,
            parent: i32,
            enabled: bool,
        );
        pub unsafe fn menuget(id: i32) -> i32;
        pub unsafe fn menudel(id: i32);
        pub unsafe fn menuopen(id: i32);
        pub unsafe fn menuclose();
        pub unsafe fn tri(x1: f32, y1: f32, x2: f32, y2: f32, x3: f32, y3: f32, color: u8);
        pub unsafe fn trib(x1: f32, y1: f32, x2: f32, y2: f32, x3: f32, y3: f32, color: u8);
        pub unsafe fn ttri(
            x1: f32,
            y1: f32,
            x2: f32,
            y2: f32,
            x3: f32,
            y3: f32,
            u1: f32,
            v1: f32,
            u2: f32,
            v2: f32,
            u3: f32,
            v3: f32,
            tex_src: i32,
            trans_colors: *const u8,
            color_count: i8,
            z1: f32,
            z2: f32,
            z3: f32,
            depth: bool,
        );
        pub unsafe fn vbank(bank: u8) -> u8;
        // Only Ticotico has it, and only init, below, leads to it.
        pub unsafe fn ticotico_panic(text: *const u8);
        pub unsafe fn paint(x: i32, y: i32, color: u8, border_color: i32);

        // The vVPU: a batch is a number, 0 for none.
        pub unsafe fn vec_new(count: i32, dim: i32) -> i32;
        pub unsafe fn vec_free(v: i32);
        pub unsafe fn vec_shape(v: i32, which: i32) -> i32;
        pub unsafe fn vec_get(v: i32, i: i32, j: i32) -> f32;
        pub unsafe fn vec_set(v: i32, i: i32, j: i32, value: f32);
        pub unsafe fn vec_copy(v: i32, floats: *mut f32, to_batch: bool);
        pub unsafe fn vec_op(op: i32, dst: i32, a: i32, b: i32);
        pub unsafe fn vec_opk(op: i32, dst: i32, a: i32, k: f32);
        pub unsafe fn vec_madd(what: i32, dst: i32, src: i32, k: f32);
        pub unsafe fn vec_do(what: i32, dst: i32, a: i32, b: i32);
    }
}

// Input

pub fn btn(index: i32) -> bool {
    unsafe { sys::btn(index) != 0 }
}

pub fn btn_bits() -> u32 {
    unsafe { sys::btn(-1) as u32 }
}

pub fn btnp(index: i32, hold: i32, period: i32) -> bool {
    unsafe { sys::btnp(index, hold, period) }
}

pub fn key(index: i32) -> bool {
    unsafe { sys::key(index) }
}

pub fn keyp(index: i32, hold: i32, period: i32) -> bool {
    unsafe { sys::keyp(index, hold, period) }
}

pub fn mouse() -> MouseInput {
    let mut input = MouseInput::default();
    unsafe {
        sys::mouse(&mut input as *mut _);
    }
    input
}

// Audio

pub struct MusicOptions {
    pub frame: i32,
    pub row: i32,
    pub repeat: bool,
    pub sustain: bool,
    pub tempo: i32,
    pub speed: i32,
}

impl Default for MusicOptions {
    fn default() -> Self {
        Self {
            frame: -1,
            row: -1,
            repeat: true,
            sustain: false,
            tempo: -1,
            speed: -1,
        }
    }
}

pub fn music(track: i32, opts: MusicOptions) {
    unsafe {
        sys::music(
            track,
            opts.frame,
            opts.row,
            opts.repeat,
            opts.sustain,
            opts.tempo,
            opts.speed,
        )
    }
}

pub struct SfxOptions {
    pub note: i32,
    pub octave: i32,
    pub duration: i32,
    pub channel: i32,
    pub volume_left: i32,
    pub volume_right: i32,
    pub speed: i32,
}

impl Default for SfxOptions {
    fn default() -> Self {
        Self {
            note: -1,
            octave: -1,
            duration: -1,
            channel: 0,
            volume_left: 15,
            volume_right: 15,
            speed: 0,
        }
    }
}

pub fn sfx(sfx_id: i32, opts: SfxOptions) {
    unsafe {
        sys::sfx(
            sfx_id,
            opts.note,
            opts.octave,
            opts.duration,
            opts.channel,
            opts.volume_left,
            opts.volume_right,
            opts.speed,
        )
    }
}

// Graphics

pub fn cls(color: u8) {
    unsafe { sys::cls(color) }
}

pub fn clip(x: i32, y: i32, width: i32, height: i32) {
    unsafe { sys::clip(x, y, width, height) }
}

pub fn circ(x: i32, y: i32, radius: i32, color: u8) {
    unsafe { sys::circ(x, y, radius, color) }
}

pub fn circb(x: i32, y: i32, radius: i32, color: u8) {
    unsafe { sys::circb(x, y, radius, color) }
}

pub fn elli(x: i32, y: i32, a: i32, b: i32, color: u8) {
    unsafe { sys::elli(x, y, a, b, color) }
}

pub fn ellib(x: i32, y: i32, a: i32, b: i32, color: u8) {
    unsafe { sys::ellib(x, y, a, b, color) }
}

pub fn line(x0: f32, y0: f32, x1: f32, y1: f32, color: u8) {
    unsafe { sys::line(x0, y0, x1, y1, color) }
}

pub fn pix(x: i32, y: i32, color: u8) {
    unsafe {
        sys::pix(x, y, color as i8);
    }
}

pub fn get_pix(x: i32, y: i32) -> u8 {
    unsafe { sys::pix(x, y, -1) }
}

pub fn rect(x: i32, y: i32, w: i32, h: i32, color: u8) {
    unsafe { sys::rect(x, y, w, h, color) }
}

pub fn rectb(x: i32, y: i32, w: i32, h: i32, color: u8) {
    unsafe { sys::rectb(x, y, w, h, color) }
}

/// Fills the area of the color at x, y.
pub fn paint(x: i32, y: i32, color: u8) {
    unsafe { sys::paint(x, y, color, 255) }
}

/// Fills around x, y up to a border of that color.
pub fn paint_to(x: i32, y: i32, color: u8, border_color: u8) {
    unsafe { sys::paint(x, y, color, border_color as i32) }
}

pub fn tri(x1: f32, y1: f32, x2: f32, y2: f32, x3: f32, y3: f32, color: u8) {
    unsafe { sys::tri(x1, y1, x2, y2, x3, y3, color) }
}

pub fn trib(x1: f32, y1: f32, x2: f32, y2: f32, x3: f32, y3: f32, color: u8) {
    unsafe { sys::trib(x1, y1, x2, y2, x3, y3, color) }
}

pub enum TextureSource {
    Tiles,
    Map,
    VBank1,
}

pub struct TTriOptions<'a> {
    pub texture_src: TextureSource,
    pub transparent: &'a [u8],
    pub z1: f32,
    pub z2: f32,
    pub z3: f32,
    pub depth: bool,
}

impl Default for TTriOptions<'_> {
    fn default() -> Self {
        Self {
            texture_src: TextureSource::Tiles,
            transparent: &[],
            z1: 0.0,
            z2: 0.0,
            z3: 0.0,
            depth: false,
        }
    }
}

#[expect(
    clippy::too_many_arguments,
    reason = "kept to preserve the original API"
)]
pub fn ttri(
    x1: f32,
    y1: f32,
    x2: f32,
    y2: f32,
    x3: f32,
    y3: f32,
    u1: f32,
    v1: f32,
    u2: f32,
    v2: f32,
    u3: f32,
    v3: f32,
    opts: TTriOptions,
) {
    unsafe {
        sys::ttri(
            x1,
            y1,
            x2,
            y2,
            x3,
            y3,
            u1,
            v1,
            u2,
            v2,
            u3,
            v3,
            opts.texture_src as i32,
            opts.transparent.as_ptr(),
            opts.transparent.len() as i8,
            opts.z1,
            opts.z2,
            opts.z3,
            opts.depth,
        )
    }
}

pub struct MapOptions<'a> {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
    pub sx: i32,
    pub sy: i32,
    pub transparent: &'a [u8],
    pub scale: i8,
}

impl Default for MapOptions<'_> {
    fn default() -> Self {
        Self {
            x: 0,
            y: 0,
            w: 30,
            h: 17,
            sx: 0,
            sy: 0,
            transparent: &[],
            scale: 1,
        }
    }
}

pub fn map(opts: MapOptions) {
    unsafe {
        sys::map(
            opts.x,
            opts.y,
            opts.w,
            opts.h,
            opts.sx,
            opts.sy,
            opts.transparent.as_ptr(),
            opts.transparent.len() as i8,
            opts.scale,
            0,
        )
    }
}

pub fn mget(x: i32, y: i32) -> i32 {
    unsafe { sys::mget(x, y) }
}

pub fn mset(x: i32, y: i32, value: i32) {
    unsafe { sys::mset(x, y, value) }
}

pub enum Flip {
    None,
    Horizontal,
    Vertical,
    Both,
}

pub enum Rotate {
    None,
    By90,
    By180,
    By270,
}

pub struct SpriteOptions<'a> {
    pub transparent: &'a [u8],
    pub scale: i32,
    pub flip: Flip,
    pub rotate: Rotate,
    pub w: i32,
    pub h: i32,
}

impl Default for SpriteOptions<'_> {
    fn default() -> Self {
        Self {
            transparent: &[],
            scale: 1,
            flip: Flip::None,
            rotate: Rotate::None,
            w: 1,
            h: 1,
        }
    }
}

pub fn spr(id: i32, x: i32, y: i32, opts: SpriteOptions) {
    unsafe {
        sys::spr(
            id,
            x,
            y,
            opts.transparent.as_ptr(),
            opts.transparent.len() as i8,
            opts.scale,
            opts.flip as i32,
            opts.rotate as i32,
            opts.w,
            opts.h,
        )
    }
}

pub fn fget(sprite_index: i32, flag: i8) -> bool {
    unsafe { sys::fget(sprite_index, flag) }
}

pub fn fset(sprite_index: i32, flag: i8, value: bool) {
    unsafe { sys::fset(sprite_index, flag, value) }
}

// Text Output
// The *_raw functions require a null terminated string reference.
// The *_alloc functions can handle any AsRef<str> type, but require the overhead of allocation.
// The macros will avoid the allocation if passed a string literal by adding the null terminator at compile time.

fn c_string(text: &str) -> CString {
    // to its first \0, as the console would read it
    CString::new(text.split('\0').next().unwrap_or("")).unwrap_or_default()
}

pub struct PrintOptions {
    pub color: i32,
    pub fixed: bool,
    pub scale: i32,
    pub small_font: bool,
}

impl Default for PrintOptions {
    fn default() -> Self {
        Self {
            color: 15,
            fixed: false,
            scale: 1,
            small_font: false,
        }
    }
}

pub fn print_raw(text: &str, x: i32, y: i32, opts: PrintOptions) -> i32 {
    unsafe {
        sys::print(
            text.as_ptr(),
            x,
            y,
            opts.color,
            opts.fixed,
            opts.scale,
            opts.small_font,
        )
    }
}

pub fn print_alloc(text: impl AsRef<str>, x: i32, y: i32, opts: PrintOptions) -> i32 {
    let text = c_string(text.as_ref());
    unsafe {
        sys::print(
            text.as_ptr() as *const u8,
            x,
            y,
            opts.color,
            opts.fixed,
            opts.scale,
            opts.small_font,
        )
    }
}

// "use tic80::*" causes this to shadow std::print, but that isn't useful here anyway.
#[macro_export]
macro_rules! print {
    ($text: literal, $x: expr, $y: expr $(,)?) => {
        $crate::tic80::print_raw(
            concat!($text, "\0"),
            $x,
            $y,
            $crate::tic80::PrintOptions::default(),
        )
    };
    ($text: expr, $x: expr, $y: expr $(,)?) => {
        $crate::tic80::print_alloc($text, $x, $y, $crate::tic80::PrintOptions::default())
    };
    ($text: literal, $x: expr, $y: expr, $options: expr $(,)?) => {
        $crate::tic80::print_raw(concat!($text, "\0"), $x, $y, $options)
    };
    ($text: expr, $x: expr, $y: expr, $options: expr $(,)?) => {
        $crate::tic80::print_alloc($text, $x, $y, $options)
    };
}

pub struct FontOptions<'a> {
    pub transparent: &'a [u8],
    pub char_width: i8,
    pub char_height: i8,
    pub fixed: bool,
    pub scale: i32,
    pub alt_font: bool,
}

impl Default for FontOptions<'_> {
    fn default() -> Self {
        Self {
            transparent: &[],
            char_width: 8,
            char_height: 8,
            fixed: false,
            scale: 1,
            alt_font: false,
        }
    }
}

pub fn font_raw(text: &str, x: i32, y: i32, opts: FontOptions) -> i32 {
    unsafe {
        sys::font(
            text.as_ptr(),
            x,
            y,
            opts.transparent.as_ptr(),
            opts.transparent.len() as i8,
            opts.char_width,
            opts.char_height,
            opts.fixed,
            opts.scale,
            opts.alt_font,
        )
    }
}

pub fn font_alloc(text: impl AsRef<str>, x: i32, y: i32, opts: FontOptions) -> i32 {
    let text = c_string(text.as_ref());
    unsafe {
        sys::font(
            text.as_ptr() as *const u8,
            x,
            y,
            opts.transparent.as_ptr(),
            opts.transparent.len() as i8,
            opts.char_width,
            opts.char_height,
            opts.fixed,
            opts.scale,
            opts.alt_font,
        )
    }
}

// Print a string, avoiding allocation if a literal is passed.
#[macro_export]
macro_rules! font {
    ($text: literal, $x: expr, $y: expr $(,)?) => {
        $crate::tic80::font_raw(
            concat!($text, "\0"),
            $x,
            $y,
            $crate::tic80::FontOptions::default(),
        )
    };
    ($text: expr, $x: expr, $y: expr $(,)?) => {
        $crate::tic80::font_alloc($text, $x, $y, $crate::tic80::FontOptions::default())
    };
    ($text: literal, $x: expr, $y: expr, $options: expr $(,)?) => {
        $crate::tic80::font_raw(concat!($text, "\0"), $x, $y, $options)
    };
    ($text: expr, $x: expr, $y: expr, $options: expr $(,)?) => {
        $crate::tic80::font_alloc($text, $x, $y, $options)
    };
}

// The GAME MENU: its items have ids from 0 to 63 and show in their order. The
// "menu:" line makes the first ones; MENU(index), exported by the cart, gets
// the id of the item chosen, or whose value changed.

/// Creates or changes an item. `values` is what it can be, as "OFF|ON", or "";
/// `pos` which of them it starts at, -1 to keep; `parent` the id of the item it
/// is inside, -1 for the top; `enabled` false draws it in grey.
pub fn menuset(
    id: i32,
    label: impl AsRef<str>,
    values: impl AsRef<str>,
    pos: i32,
    parent: i32,
    enabled: bool,
) {
    let label = c_string(label.as_ref());
    let values = c_string(values.as_ref());
    unsafe {
        sys::menuset(
            id,
            label.as_ptr() as *const u8,
            values.as_ptr() as *const u8,
            pos,
            parent,
            enabled,
        )
    }
}

/// Which of its values an item is at, from 0; -1 for none.
pub fn menuget(id: i32) -> i32 {
    unsafe { sys::menuget(id) }
}

/// Removes an item and what is inside it; -1 removes them all.
pub fn menudel(id: i32) {
    unsafe { sys::menudel(id) }
}

/// Pauses the game and opens the menu, or an item's submenu; -1 for the top.
pub fn menuopen(id: i32) {
    unsafe { sys::menuopen(id) }
}

/// In MENU(), after a value changed: closes the menu, back to the game.
pub fn menuclose() {
    unsafe { sys::menuclose() }
}

pub fn trace_alloc(text: impl AsRef<str>, color: u8) {
    let text = c_string(text.as_ref());
    unsafe { sys::trace(text.as_ptr() as *const u8, color) }
}

#[macro_export]
macro_rules! trace {
    ($text: literal $(,)?) => {
        $crate::trace!($text, 15)
    };
    ($text: expr $(,)?) => {
        $crate::tic80::trace_alloc($text, 15)
    };
    ($text: literal, $color: expr) => {
        unsafe { $crate::tic80::sys::trace(concat!($text, "\0").as_ptr(), $color) }
    };
    ($text: expr, $color: expr) => {
        $crate::tic80::trace_alloc($text, $color)
    };
}

// Memory Access
// These functions (except pmem) are unsafe, because they can be used to access
// any of the WASM linear memory being used by the program.

pub unsafe fn memcpy(dest: i32, src: i32, length: usize) {
    unsafe { core::ptr::copy(src as *const u8, dest as *mut u8, length) }
}

pub unsafe fn memset(address: i32, value: u8, length: usize) {
    unsafe { core::ptr::write_bytes(address as *mut u8, value, length) }
}

pub unsafe fn peek(address: i32) -> u8 {
    unsafe { sys::peek(address, 8) }
}

pub unsafe fn peek4(address: i32) -> u8 {
    unsafe { sys::peek4(address) }
}

pub unsafe fn peek2(address: i32) -> u8 {
    unsafe { sys::peek2(address) }
}

pub unsafe fn peek1(address: i32) -> u8 {
    unsafe { sys::peek1(address) }
}

pub unsafe fn poke(address: i32, value: u8) {
    unsafe {
        sys::poke(address, value, 8);
    }
}

pub unsafe fn poke4(address: i32, value: u8) {
    unsafe {
        sys::poke4(address, value);
    }
}

pub unsafe fn poke2(address: i32, value: u8) {
    unsafe {
        sys::poke2(address, value);
    }
}

pub unsafe fn poke1(address: i32, value: u8) {
    unsafe {
        sys::poke1(address, value);
    }
}

pub unsafe fn sync(mask: i32, bank: u8, to_cart: bool) {
    unsafe {
        sys::sync(mask, bank, to_cart);
    }
}

pub unsafe fn vbank(bank: u8) {
    unsafe {
        sys::vbank(bank);
    }
}

pub fn pmem_set(address: i32, value: i32) {
    unsafe {
        sys::pmem(address, value as i64);
    }
}

pub fn pmem_get(address: i32) -> i32 {
    unsafe { sys::pmem(address, -1) }
}

// System Functions
pub fn exit() {
    unsafe { sys::exit() }
}

pub fn time() -> f32 {
    unsafe { sys::time() }
}

pub fn tstamp() -> u32 {
    unsafe { sys::tstamp() }
}

// The vVPU
// Vectors in batches: count vectors of dim floats, in the vVPU's own 64 KB,
// which the cart's memory doesn't hold. A batch of one vector, or of one
// component, stands for every vector, or every component. An index out of a
// batch, or batches that don't go together, stop the cart. (track_caller gives
// a panic the cart's line, not one of this file.)

#[derive(Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum VecOp {
    Add,
    Sub,
    Mul,
    Div,
    Min,
    Max,
}

/// A batch of vectors; it leaves the vVPU when it is dropped.
#[derive(PartialEq, Eq)]
pub struct Batch(i32);

impl Batch {
    /// `count` vectors of `dim` zeros.
    #[track_caller]
    pub fn new(count: i32, dim: i32) -> Self {
        let name = unsafe { sys::vec_new(count, dim) };
        assert!(
            name != 0,
            "the vVPU has no room for {count} vectors of {dim}"
        );
        Self(name)
    }

    /// One vector: `Batch::vec(&[1.0, 2.0])`.
    #[track_caller]
    pub fn vec(floats: &[f32]) -> Self {
        Self::from(floats, floats.len() as i32)
    }

    /// Vectors of `dim`, one after another in `floats`.
    #[track_caller]
    pub fn from(floats: &[f32], dim: i32) -> Self {
        assert!(
            dim > 0 && floats.len() % dim as usize == 0,
            "{} floats don't make vectors of {dim}",
            floats.len()
        );
        let batch = Self::new(floats.len() as i32 / dim, dim);
        batch.write(floats);
        batch
    }

    pub fn count(&self) -> i32 {
        unsafe { sys::vec_shape(self.0, 0) }
    }

    pub fn dim(&self) -> i32 {
        unsafe { sys::vec_shape(self.0, 1) }
    }

    /// Component `j` of vector `i`.
    pub fn get(&self, i: i32, j: i32) -> f32 {
        unsafe { sys::vec_get(self.0, i, j) }
    }

    pub fn set(&self, i: i32, j: i32, value: f32) {
        unsafe { sys::vec_set(self.0, i, j, value) }
    }

    #[track_caller]
    fn check(&self, floats: usize) {
        let size = (self.count() * self.dim()) as usize;
        assert!(floats == size, "the batch has {size} floats, not {floats}");
    }

    /// Every float, vector after vector, into `floats`, which has room for just them.
    #[track_caller]
    pub fn read(&self, floats: &mut [f32]) {
        self.check(floats.len());
        unsafe { sys::vec_copy(self.0, floats.as_mut_ptr(), false) }
    }

    /// Every float, vector after vector, from `floats`.
    #[track_caller]
    pub fn write(&self, floats: &[f32]) {
        self.check(floats.len());
        unsafe { sys::vec_copy(self.0, floats.as_ptr() as *mut f32, true) }
    }

    pub fn to_vec(&self) -> Vec<f32> {
        let mut floats = vec![0.0; (self.count() * self.dim()) as usize];
        self.read(&mut floats);
        floats
    }

    // What changes the batch itself gives it back, for the next step:
    // stars.madd(&speed, 0.5).wrap(&screen);

    /// self = a op b; self may be a or b.
    pub fn put(&self, op: VecOp, a: &Batch, b: &Batch) -> &Self {
        unsafe { sys::vec_op(op as i32, self.0, a.0, b.0) };
        self
    }

    /// self = a op k.
    pub fn put_k(&self, op: VecOp, a: &Batch, k: f32) -> &Self {
        unsafe { sys::vec_opk(op as i32, self.0, a.0, k) };
        self
    }

    /// self += v * k: a step of movement.
    pub fn madd(&self, v: &Batch, k: f32) -> &Self {
        unsafe { sys::vec_madd(0, self.0, v.0, k) };
        self
    }

    /// Moves by t of the way to `to`.
    pub fn lerp(&self, to: &Batch, t: f32) -> &Self {
        unsafe { sys::vec_madd(1, self.0, to.0, t) };
        self
    }

    /// Wraps into 0 to size: a screen that loops.
    pub fn wrap(&self, size: &Batch) -> &Self {
        unsafe { sys::vec_do(2, self.0, size.0, 0) };
        self
    }

    pub fn clamp(&self, lo: &Batch, hi: &Batch) -> &Self {
        unsafe { sys::vec_do(3, self.0, lo.0, hi.0) };
        self
    }

    // What makes another batch.

    fn make(&self, what: i32, count: i32, dim: i32, b: i32) -> Self {
        let out = Self::new(count, dim);
        unsafe { sys::vec_do(what, out.0, self.0, b) };
        out
    }

    fn both(&self, op: VecOp, b: &Batch) -> Self {
        let out = Self::new(self.count().max(b.count()), self.dim().max(b.dim()));
        out.put(op, self, b);
        out
    }

    fn with(&self, op: VecOp, k: f32) -> Self {
        let out = Self::new(self.count(), self.dim());
        out.put_k(op, self, k);
        out
    }

    pub fn min(&self, b: &Batch) -> Self {
        self.both(VecOp::Min, b)
    }

    pub fn max(&self, b: &Batch) -> Self {
        self.both(VecOp::Max, b)
    }

    pub fn floor(&self) -> Self {
        self.make(4, self.count(), self.dim(), 0)
    }

    /// The vectors with a length of 1.
    pub fn norm(&self) -> Self {
        self.make(5, self.count(), self.dim(), 0)
    }

    /// The length (magnitude) of each vector: a batch of dim 1, as dot and dist give.
    pub fn len(&self) -> Self {
        self.make(6, self.count(), 1, 0)
    }

    pub fn dot(&self, b: &Batch) -> Self {
        self.make(7, self.count().max(b.count()), 1, b.0)
    }

    pub fn dist(&self, b: &Batch) -> Self {
        self.make(8, self.count().max(b.count()), 1, b.0)
    }

    /// 3D vectors give 3D ones, 2D ones a float.
    pub fn cross(&self, b: &Batch) -> Self {
        let dim = if self.dim() == 3 { 3 } else { 1 };
        self.make(9, self.count().max(b.count()), dim, b.0)
    }

    /// Each vector times m, whose vectors are its rows.
    pub fn mat(&self, m: &Batch) -> Self {
        self.make(10, self.count(), m.dim(), m.0)
    }

    /// 2D vectors turned around 0, 0 by angle, in radians: clockwise on the screen.
    pub fn rotate(&self, angle: f32) -> Self {
        let out = Self::new(self.count(), self.dim());
        unsafe { sys::vec_madd(11, out.0, self.0, angle) };
        out
    }

    /// The angle of each 2D vector, a batch of dim 1, in radians from -PI to
    /// PI: 0 along x, and growing as rotate turns.
    pub fn gettheta(&self) -> Self {
        self.make(12, self.count(), 1, 0)
    }
}

impl Clone for Batch {
    fn clone(&self) -> Self {
        self.with(VecOp::Add, 0.0)
    }
}

impl Drop for Batch {
    fn drop(&mut self) {
        unsafe { sys::vec_free(self.0) }
    }
}

// &a + &b and &a * 2.0 make another batch; a += &b and a *= 2.0 change a.
macro_rules! batch_operator {
    ($($op: ident, $name: ident, $assign: ident, $assign_name: ident;)*) => {
        $(
            impl $op<&Batch> for &Batch {
                type Output = Batch;
                fn $name(self, b: &Batch) -> Batch {
                    self.both(VecOp::$op, b)
                }
            }

            impl $op<f32> for &Batch {
                type Output = Batch;
                fn $name(self, k: f32) -> Batch {
                    self.with(VecOp::$op, k)
                }
            }

            impl $assign<&Batch> for Batch {
                fn $assign_name(&mut self, b: &Batch) {
                    self.put(VecOp::$op, self, b);
                }
            }

            impl $assign<f32> for Batch {
                fn $assign_name(&mut self, k: f32) {
                    self.put_k(VecOp::$op, self, k);
                }
            }
        )*
    };
}

batch_operator! {
    Add, add, AddAssign, add_assign;
    Sub, sub, SubAssign, sub_assign;
    Mul, mul, MulAssign, mul_assign;
    Div, div, DivAssign, div_assign;
}

impl Neg for &Batch {
    type Output = Batch;
    fn neg(self) -> Batch {
        self.with(VecOp::Mul, -1.0)
    }
}

// Ticotico calls this before BOOT: a panic then stops the cart with its message
// and the cart's line. TIC-80 doesn't call it, and there the cart only stops.
#[unsafe(export_name = "ticotico_init")]
extern "C" fn init() {
    std::panic::set_hook(Box::new(|info| {
        let text = if let Some(text) = info.payload().downcast_ref::<&str>() {
            text
        } else if let Some(text) = info.payload().downcast_ref::<String>() {
            text.as_str()
        } else {
            "panic"
        };

        // the lines of the cart's files are the cart's
        let message = match info.location() {
            Some(at) if at.file().starts_with('/') || at.file().ends_with("tic80.rs") => {
                format!("{} ({}:{})", text, at.file(), at.line())
            }
            Some(at) => format!("cart:{}:{}: {}", at.line(), at.column(), text),
            None => text.to_string(),
        };

        unsafe { sys::ticotico_panic(c_string(&message).as_ptr() as *const u8) }
    }));
}

// The memory for Vec, String and Box is what the cart's 256 KB leave; the end
// of it would stop the cart without a word.
struct Memory;

fn out_of_memory() {
    unsafe { sys::trace(c"out of memory".as_ptr() as *const u8, 2) }
}

unsafe impl GlobalAlloc for Memory {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        let made = unsafe { System.alloc(layout) };
        if made.is_null() {
            out_of_memory();
        }
        made
    }

    unsafe fn dealloc(&self, memory: *mut u8, layout: Layout) {
        unsafe { System.dealloc(memory, layout) }
    }

    unsafe fn realloc(&self, memory: *mut u8, layout: Layout, size: usize) -> *mut u8 {
        let made = unsafe { System.realloc(memory, layout, size) };
        if made.is_null() {
            out_of_memory();
        }
        made
    }
}

#[global_allocator]
static MEMORY: Memory = Memory;
