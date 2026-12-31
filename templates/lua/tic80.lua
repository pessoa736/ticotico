---@meta

-- TIC-80's API for a `-- script: lua` cart, for LuaLS (lua-language-server):
-- the editor gives it to the server with the cart's files. Ticotico itself
-- does not run this file. tests/lsp.c checks that every function of the API
-- (TIC_API_LIST in src/api.h) is here.

-- A color is a palette index, 0 to 15; a colorkey is the colors drawn as
-- transparent, one or several.

-- drawing

---@param color? number
function cls(color) end

---@param x number
---@param y number
---@param color? number
---@return number
---@overload fun(p: vec, color?: number): number
function pix(x, y, color) end

---@param x0 number
---@param y0 number
---@param x1 number
---@param y1 number
---@param color number
---@overload fun(p0: vec, p1: vec, color: number)
function line(x0, y0, x1, y1, color) end

---@param x number
---@param y number
---@param w number
---@param h number
---@param color number
---@overload fun(p: vec, w: number, h: number, color: number)
function rect(x, y, w, h, color) end

---@param x number
---@param y number
---@param w number
---@param h number
---@param color number
---@overload fun(p: vec, w: number, h: number, color: number)
function rectb(x, y, w, h, color) end

---@param x number
---@param y number
---@param w number
---@param h number
---@param color number
---@param radius? number
---@param exponent? number
function rrect(x, y, w, h, color, radius, exponent) end

---@param x number
---@param y number
---@param w number
---@param h number
---@param color number
---@param radius? number
---@param exponent? number
function rrectb(x, y, w, h, color, radius, exponent) end

---@param x number
---@param y number
---@param radius number
---@param color number
---@overload fun(p: vec, radius: number, color: number)
function circ(x, y, radius, color) end

---@param x number
---@param y number
---@param radius number
---@param color number
---@overload fun(p: vec, radius: number, color: number)
function circb(x, y, radius, color) end

---@param x number
---@param y number
---@param a number
---@param b number
---@param color number
---@overload fun(p: vec, a: number, b: number, color: number)
function elli(x, y, a, b, color) end

---@param x number
---@param y number
---@param a number
---@param b number
---@param color number
---@overload fun(p: vec, a: number, b: number, color: number)
function ellib(x, y, a, b, color) end

---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param x3 number
---@param y3 number
---@param color number
---@overload fun(p1: vec, p2: vec, p3: vec, color: number)
function tri(x1, y1, x2, y2, x3, y3, color) end

---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param x3 number
---@param y3 number
---@param color number
---@overload fun(p1: vec, p2: vec, p3: vec, color: number)
function trib(x1, y1, x2, y2, x3, y3, color) end

---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param x3 number
---@param y3 number
---@param u1 number
---@param v1 number
---@param u2 number
---@param v2 number
---@param u3 number
---@param v3 number
---@param texsrc? number|boolean
---@param chromakey? number|number[]
---@param z1? number
---@param z2? number
---@param z3? number
function ttri(x1, y1, x2, y2, x3, y3, u1, v1, u2, v2, u3, v3, texsrc, chromakey, z1, z2, z3) end

---@param x number
---@param y number
---@param color number
---@param bordercolor? number
function paint(x, y, color, bordercolor) end

---@param x number
---@param y number
---@param width number
---@param height number
---@overload fun(p: vec, width: number, height: number)
---@overload fun()
function clip(x, y, width, height) end

---@param id number
---@param x number
---@param y number
---@param colorkey? number|number[]
---@param scale? number
---@param flip? number
---@param rotate? number
---@param w? number
---@param h? number
---@overload fun(id: number, p: vec, colorkey?: number|number[], scale?: number, flip?: number, rotate?: number, w?: number, h?: number)
function spr(id, x, y, colorkey, scale, flip, rotate, w, h) end

---@param x? number
---@param y? number
---@param w? number
---@param h? number
---@param sx? number
---@param sy? number
---@param colorkey? number|number[]
---@param scale? number
---@param remap? fun(tile: integer, x: integer, y: integer): number?, number?, number?
---@overload fun(cell: vec, w?: number, h?: number, sx?: number|vec, sy?: number|number|number[], colorkey?: number|number[], scale?: number, remap?: function)
---@overload fun(x: number, y: number, w: number, h: number, s: vec, colorkey?: number|number[], scale?: number, remap?: function)
function map(x, y, w, h, sx, sy, colorkey, scale, remap) end

---Returns the width of the text in pixels.
---@param text any
---@param x? number
---@param y? number
---@param color? number
---@param fixed? any
---@param scale? number
---@param smallfont? any
---@return integer
---@overload fun(text: any, p: vec, color?: number, fixed?: any, scale?: number, smallfont?: any): integer
function print(text, x, y, color, fixed, scale, smallfont) end

---Returns the width of the text in pixels.
---@param text any
---@param x? number
---@param y? number
---@param chromakey? number
---@param char_width? number
---@param char_height? number
---@param fixed? any
---@param scale? number
---@param alt? any
---@return integer
---@overload fun(text: any, p: vec, chromakey?: number, char_width?: number, char_height?: number, fixed?: any, scale?: number, alt?: any): integer
function font(text, x, y, chromakey, char_width, char_height, fixed, scale, alt) end

---Returns the bank of before.
---@param bank? number
---@return integer
function vbank(bank) end

-- input

---With no id, every button as a bit mask.
---@param id number
---@return boolean
---@overload fun(): integer
function btn(id) end

---@param id number
---@param hold? number
---@param period? number
---@return boolean
---@overload fun(): integer
function btnp(id, hold, period) end

---@param id number
---@return boolean
---@overload fun(): integer
function btnr(id) end

---@param code? number
---@return boolean
function key(code) end

---@param code? number
---@param hold? number
---@param period? number
---@return boolean
function keyp(code, hold, period) end

---@param code? number
---@return boolean
function keyr(code) end

---@return integer x
---@return integer y
---@return boolean left
---@return boolean middle
---@return boolean right
---@return integer scrollx
---@return integer scrolly
function mouse() end

-- sound

---@param id number
---@param note? number|string
---@param duration? number
---@param channel? number
---@param volume? number|number[]
---@param speed? number
function sfx(id, note, duration, channel, volume, speed) end

---@param track? number
---@param frame? number
---@param row? number
---@param loop? any
---@param sustain? any
---@param tempo? number
---@param speed? number
function music(track, frame, row, loop, sustain, tempo, speed) end

---@param start_freq number
---@param end_freq? number
---@return number
function fft(start_freq, end_freq) end

---@param start_freq number
---@param end_freq? number
---@return number
function ffts(start_freq, end_freq) end

---@param start_freq number
---@param end_freq? number
---@return number
function fftr(start_freq, end_freq) end

---@param start_freq number
---@param end_freq? number
---@return number
function fftrs(start_freq, end_freq) end

---@param bin number
---@return number
function vqt(bin) end

---@param bin number
---@return number
function vqts(bin) end

---@param bin number
---@return number
function vqtr(bin) end

---@param bin number
---@return number
function vqtrs(bin) end

---@param bin number
---@return number
function vqtw(bin) end

---@param bin number
---@return number
function vqtsw(bin) end

---@param bin number
---@return number
function vqtrw(bin) end

---@param bin number
---@return number
function vqtrsw(bin) end

-- map and sprite flags

---@param x number
---@param y number
---@return integer
---@overload fun(p: vec): integer
function mget(x, y) end

---@param x number
---@param y number
---@param tile_id number
---@overload fun(p: vec, tile_id: number)
function mset(x, y, tile_id) end

---@param sprite_id number
---@param flag number
---@return boolean
function fget(sprite_id, flag) end

---@param sprite_id number
---@param flag number
---@param bool any
function fset(sprite_id, flag, bool) end

-- memory

---@param addr number
---@param bits? number
---@return integer
function peek(addr, bits) end

---@param addr number
---@param value number
---@param bits? number
function poke(addr, value, bits) end

---@param addr number
---@return integer
function peek1(addr) end

---@param addr number
---@param value number
function poke1(addr, value) end

---@param addr number
---@return integer
function peek2(addr) end

---@param addr number
---@param value number
function poke2(addr, value) end

---@param addr number
---@return integer
function peek4(addr) end

---@param addr number
---@param value number
function poke4(addr, value) end

---@param dest number
---@param source number
---@param size number
function memcpy(dest, source, size) end

---@param dest number
---@param value number
---@param size number
function memset(dest, value, size) end

---Returns the value of before.
---@param index number
---@param value? number
---@return integer
function pmem(index, value) end

---@param mask? number
---@param bank? number
---@param tocart? any
function sync(mask, bank, tocart) end

-- system

---@param message any
---@param color? number
function trace(message, color) end

---Milliseconds since the cart started.
---@return number
function time() end

---Seconds since 1 January 1970.
---@return integer
function tstamp() end

function exit() end

function reset() end

-- the game menu

---Creates or changes an item of the GAME MENU, by its id, 0 to 63.
---@param id number
---@param label any
---@param values? string what it can be, as "OFF|ON"
---@param pos? number which of them it starts at, -1 to keep
---@param parent? number the id of the item it is inside
---@param enabled? any false draws it in grey
function menuset(id, label, values, pos, parent, enabled) end

---Which of its values an item is at, from 0, or -1.
---@param id number
---@return integer
function menuget(id) end

---Removes an item and what is inside it, or all of them.
---@param id? number
function menudel(id) end

---Pauses the game and opens its menu, or an item's submenu.
---@param id? number
function menuopen(id) end

---In MENU(index), after a value changed: back to the game.
function menuclose() end

-- the vVPU

---Count vectors of dim floats, in the vVPU RAM: a vector is a batch of one,
---a matrix a batch whose vectors are its rows.
---@class vec
---@field x number
---@field y number
---@field z number
---@field w number
---@field count integer
---@field dim integer
---@field [integer] any a number of a vector, or a vector of a batch
---@operator add(vec|number): vec
---@operator sub(vec|number): vec
---@operator mul(vec|number): vec
---@operator div(vec|number): vec
---@operator unm: vec
---@operator len: integer
local batch = {}

---In place: self = self + v * k.
---@param v vec
---@param k? number
---@return vec
function batch:madd(v, k) end

---In place: self = self + (to - self) * t.
---@param to vec
---@param t number
---@return vec
function batch:lerp(to, t) end

---In place: every component into 0 to size.
---@param size number|vec
---@param ... number
---@return vec
function batch:wrap(size, ...) end

---In place.
---@param lo number|vec
---@param hi number|vec
---@return vec
function batch:clamp(lo, hi) end

---A number for one vector, a batch of dim 1 for more.
---@param b vec
---@return any
function batch:dot(b) end

---The distance to b, or one for each vector of a batch.
---@param b vec
---@return any
function batch:dist(b) end

---The length (magnitude) of the vector, or of each one in a batch of dim 1.
---@return any
function batch:len() end

---@param b vec
---@return any
function batch:cross(b) end

---@param m vec
---@return vec
function batch:mat(m) end

---2D vectors turned around 0, 0, as new ones: `dir:rotate(math.pi / 2)`.
---Clockwise on the screen.
---@param angle number in radians
---@return vec
function batch:rotate(angle) end

---The angle of the 2D vector, or of each one in a batch of dim 1: in radians
---from -pi to pi, 0 along x, and growing as rotate turns.
---@return any
function batch:gettheta() end

---The same directions with a length of 1.
---@return vec
function batch:norm() end

---@param b vec|number
---@return vec
function batch:min(b) end

---@param b vec|number
---@return vec
function batch:max(b) end

---@return vec
function batch:floor() end

---@return vec
function batch:copy() end

---The components of a vector, or of the vector i of a batch.
---@param i? number
---@return number ...
function batch:unpack(i) end

---`vec(1, 2)`, `vec{1, 2}` and `vec{{1, 2}, {3, 4}}`.
---@class veclib
---@overload fun(...: number): vec
---@overload fun(components: number[]|number[][]): vec
vec = {}

---Count vectors of dim components, all of the same value.
---@param count number
---@param dim number
---@param ... number
---@return vec
function vec.batch(count, dim, ...) end

-- The libraries that are not Lua's own: io reads the cart's files and writes
-- nothing, os only tells the time.

---@class cartfile
local file = {}

---@param ... string|number
---@return any ...
function file:read(...) end

---@param ... string|number
---@return fun(): any, ...
function file:lines(...) end

---@param whence? "set"|"cur"|"end"
---@param offset? number
---@return integer?
---@return string? message
function file:seek(whence, offset) end

---@return boolean
function file:close() end

---@class iolib
io = {}

---A file of the cart, by its name with the extension: "levels.txt".
---@param name string
---@param mode? "r"|"rb"
---@return cartfile?
---@return string? message
---@return integer? code
function io.open(name, mode) end

---@param name string
---@param ... string|number
---@return fun(): any, ...
function io.lines(name, ...) end

---@param value any
---@return "file"|"closed file"|nil
function io.type(value) end

---@class oslib
os = {}

---@return number
function os.clock() end

---@param format? string
---@param time? integer
---@return any
function os.date(format, time) end

---@param t2 integer
---@param t1 integer
---@return number
function os.difftime(t2, t1) end

---@param parts? table
---@return integer
function os.time(parts) end
