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

#include "langlibs.h"
#include "defines.h"
#include "script.h"

#include <string.h>

// clang-format off

// --- Lua, and the languages that run on it

static const char* const LuaGlobals[] =
    {
        "assert(v, message)", "collectgarbage(opt, arg)", "coroutine", "debug", "error(message, level)", "getmetatable(object)", "io", "ipairs(t)", "load(chunk, name, mode, env)", "math", "next(t, key)", "os", "package", "pairs(t)", "pcall(f, ...)", "rawequal(a, b)", "rawget(t, key)", "rawlen(v)", "rawset(t, key, value)", "require(name)", "select(n, ...)", "setmetatable(t, metatable)", "string", "table", "tonumber(v, base)", "tostring(v)", "type(v)", "vec(...)", "xpcall(f, handler, ...)", NULL};

static const char* const LuaMath[] =
    {
        "abs(x)", "acos(x)", "asin(x)", "atan(y, x)", "ceil(x)", "cos(x)", "deg(x)", "exp(x)", "floor(x)", "fmod(x, y)", "frexp(x)", "huge", "ldexp(m, e)", "log(x, base)", "max(x, ...)", "maxinteger", "min(x, ...)", "mininteger", "modf(x)", "pi", "rad(x)", "random(m, n)", "randomseed(x)", "sin(x)", "sqrt(x)", "tan(x)", "tointeger(x)", "type(x)", "ult(m, n)", "atan2(y, x)", "cosh(x)", "log10(x)", "pow(x, y)", "sinh(x)", "tanh(x)", NULL};

static const char* const Lua55Math[] =
    {
        "abs(x)", "acos(x)", "asin(x)", "atan(y, x)", "ceil(x)", "cos(x)", "deg(x)", "exp(x)", "floor(x)", "fmod(x, y)", "frexp(x)", "huge", "ldexp(m, e)", "log(x, base)", "max(x, ...)", "maxinteger", "min(x, ...)", "mininteger", "modf(x)", "pi", "rad(x)", "random(m, n)", "randomseed(x)", "sin(x)", "sqrt(x)", "tan(x)", "tointeger(x)", "type(x)", "ult(m, n)", NULL};

static const char* const LuaString[] =
    {
        "byte(s, i, j)", "char(...)", "dump(f, strip)", "find(s, pattern, init, plain)", "format(format, ...)", "gmatch(s, pattern)", "gsub(s, pattern, repl, n)", "len(s)", "lower(s)", "match(s, pattern, init)", "pack(fmt, ...)", "packsize(fmt)", "rep(s, n, sep)", "reverse(s)", "sub(s, i, j)", "unpack(fmt, s, pos)", "upper(s)", NULL};

static const char* const LuaTable[] =
    {
        "concat(list, sep, i, j)", "insert(list, pos, value)", "move(a, f, e, t, b)", "pack(...)", "remove(list, pos)", "sort(list, comp)", "unpack(list, i, j)", NULL};

static const char* const Lua55Table[] =
    {
        "concat(list, sep, i, j)", "insert(list, pos, value)", "move(a, f, e, t, b)", "pack(...)", "remove(list, pos)", "sort(list, comp)", "unpack(list, i, j)", "create(nseq, nrec)", NULL};

static const char* const LuaOs[] =
    {
        "clock()", "date(format, time)", "difftime(t2, t1)", "time(t)", NULL};

static const char* const LuaIo[] =
    {
        "lines(name, ...)", "open(name, mode)", "type(v)", NULL};

static const char* const LuaFile[] =
    {
        "close()", "lines(...)", "read(...)", "seek(whence, offset)", "write(...)", NULL};

static const char* const LuaCoroutine[] =
    {
        "create(f)", "isyieldable()", "resume(co, ...)", "running()", "status(co)", "wrap(f)", "yield(...)", NULL};

static const char* const Lua55Coroutine[] =
    {
        "create(f)", "isyieldable()", "resume(co, ...)", "running()", "status(co)", "wrap(f)", "yield(...)", "close(co)", NULL};

static const char* const LuaDebug[] =
    {
        "getinfo(f, what)", "getlocal(f, i)", "sethook(hook, mask, count)", "traceback(message, level)", NULL};

static const char* const LuaPackage[] =
    {
        "loaded", "preload", NULL};

static const char* const LuaVec[] =
    {
        "batch(count, dim, ...)", NULL};

static const char* const LuaVecs[] =
    {
        "clamp(lo, hi)", "copy()", "count", "cross(b)", "dim", "dist(b)", "dot(b)", "floor()", "gettheta()", "len()", "lerp(to, t)", "madd(v, k)", "mat(m)", "max(b)", "min(b)", "norm()", "rotate(angle)", "unpack(i)", "w", "wrap(size, ...)", "x", "y", "z", NULL};

// --- JavaScript and TypeScript

static const char* const JsGlobals[] =
    {
        "Array", "Boolean(v)", "Date", "Error(message)", "Float32Array(length)", "Infinity", "Int16Array(length)", "Int32Array(length)", "JSON", "Map", "Math", "NaN", "Number(v)", "Object", "Promise", "RegExp(pattern, flags)", "Set", "String(v)", "Symbol(name)", "Uint16Array(length)", "Uint32Array(length)", "Uint8Array(length)", "Vec(...)", "globalThis", "isFinite(v)", "isNaN(v)", "parseFloat(s)", "parseInt(s, radix)", "readFile(name)", "require(name)", "undefined", NULL};

static const char* const JsMath[] =
    {
        "E", "LN10", "LN2", "LOG10E", "LOG2E", "PI", "SQRT1_2", "SQRT2", "abs(x)", "acos(x)", "acosh(x)", "asin(x)", "asinh(x)", "atan(x)", "atan2(y, x)", "atanh(x)", "cbrt(x)", "ceil(x)", "clz32(x)", "cos(x)", "cosh(x)", "exp(x)", "expm1(x)", "floor(x)", "fround(x)", "hypot(...)", "imul(a, b)", "log(x)", "log10(x)", "log1p(x)", "log2(x)", "max(...)", "min(...)", "pow(x, y)", "random()", "round(x)", "sign(x)", "sin(x)", "sinh(x)", "sqrt(x)", "tan(x)", "tanh(x)", "trunc(x)", NULL};

static const char* const JsJson[] =
    {
        "parse(text, reviver)", "stringify(value, replacer, space)", NULL};

static const char* const JsObject[] =
    {
        "assign(target, ...)", "create(proto)", "defineProperty(o, key, desc)", "entries(o)", "freeze(o)", "fromEntries(list)", "getOwnPropertyNames(o)", "getPrototypeOf(o)", "groupBy(list, f)", "hasOwn(o, key)", "is(a, b)", "isFrozen(o)", "keys(o)", "seal(o)", "setPrototypeOf(o, proto)", "values(o)", NULL};

static const char* const JsArrayOf[] =
    {
        "from(list, f)", "isArray(v)", "of(...)", NULL};

static const char* const JsArray[] =
    {
        "at(i)", "concat(...)", "copyWithin(to, from, end)", "entries()", "every(f)", "fill(value, from, end)", "filter(f)", "find(f)", "findIndex(f)", "findLast(f)", "findLastIndex(f)", "flat(depth)", "flatMap(f)", "forEach(f)", "includes(v)", "indexOf(v)", "join(sep)", "keys()", "lastIndexOf(v)", "length", "map(f)", "pop()", "push(...)", "reduce(f, first)", "reduceRight(f, first)", "reverse()", "shift()", "slice(from, end)", "some(f)", "sort(f)", "splice(from, count, ...)", "toReversed()", "toSorted(f)", "unshift(...)", "values()", NULL};

static const char* const JsStringOf[] =
    {
        "fromCharCode(...)", "fromCodePoint(...)", "raw(s, ...)", NULL};

static const char* const JsString[] =
    {
        "at(i)", "charAt(i)", "charCodeAt(i)", "codePointAt(i)", "concat(...)", "endsWith(s)", "includes(s)", "indexOf(s, from)", "lastIndexOf(s)", "length", "localeCompare(s)", "match(re)", "matchAll(re)", "normalize(form)", "padEnd(size, fill)", "padStart(size, fill)", "repeat(n)", "replace(what, by)", "replaceAll(what, by)", "search(re)", "slice(from, end)", "split(sep)", "startsWith(s)", "substring(from, end)", "toLowerCase()", "toUpperCase()", "trim()", "trimEnd()", "trimStart()", NULL};

static const char* const JsNumberOf[] =
    {
        "EPSILON", "MAX_SAFE_INTEGER", "MAX_VALUE", "MIN_SAFE_INTEGER", "MIN_VALUE", "NEGATIVE_INFINITY", "POSITIVE_INFINITY", "isFinite(v)", "isInteger(v)", "isNaN(v)", "isSafeInteger(v)", "parseFloat(s)", "parseInt(s, radix)", NULL};

static const char* const JsNumber[] =
    {
        "toExponential(digits)", "toFixed(digits)", "toPrecision(digits)", "toString(radix)", NULL};

static const char* const JsMap[] =
    {
        "clear()", "delete(key)", "entries()", "forEach(f)", "get(key)", "has(key)", "keys()", "set(key, value)", "size", "values()", NULL};

static const char* const JsSet[] =
    {
        "add(v)", "clear()", "delete(v)", "difference(set)", "entries()", "forEach(f)", "has(v)", "intersection(set)", "isSubsetOf(set)", "size", "union(set)", "values()", NULL};

static const char* const JsPromiseOf[] =
    {
        "all(list)", "race(list)", "reject(error)", "resolve(v)", NULL};

static const char* const JsPromise[] =
    {
        "catch(f)", "finally(f)", "then(f)", NULL};

static const char* const JsDateOf[] =
    {
        "now()", NULL};

static const char* const JsDate[] =
    {
        "getDate()", "getDay()", "getFullYear()", "getHours()", "getMilliseconds()", "getMinutes()", "getMonth()", "getSeconds()", "getTime()", "toISOString()", NULL};

static const char* const JsVecOf[] =
    {
        "batch(count, dim, ...)", NULL};

static const char* const JsVec[] =
    {
        "add(b)", "clamp(lo, hi)", "copy()", "count", "cross(b)", "data", "dim", "dist(b)", "div(b)", "dot(b)", "floor()", "get(i)", "gettheta()", "len()", "lerp(to, t)", "madd(v, k)", "mat(m)", "max(b)", "min(b)", "mul(b)", "neg()", "norm()", "rotate(angle)", "set(i, value)", "sub(b)", "w", "wrap(size)", "x", "y", "z", NULL};

// --- Python

static const char* const PyGlobals[] =
    {
        "abs(x)", "all(list)", "any(list)", "bin(x)", "bool(x)", "callable(f)", "chr(i)", "dict()", "dir(o)", "divmod(a, b)", "enumerate(list, start)", "filter(f, list)", "float(x)", "getattr(o, name)", "hasattr(o, name)", "hash(x)", "hex(x)", "id(o)", "int(x)", "isinstance(o, cls)", "issubclass(a, b)", "iter(o)", "len(o)", "list(o)", "map(f, list)", "max(...)", "min(...)", "next(it)", "ord(c)", "range(start, end, step)", "repr(o)", "reversed(list)", "round(x, digits)", "set(o)", "setattr(o, name, value)", "slice(a, b)", "sorted(list, key, reverse)", "str(o)", "sum(list)", "super()", "tuple(o)", "type(o)", "zip(...)", NULL};

static const char* const PyMath[] =
    {
        "acos(x)", "asin(x)", "atan(x)", "atan2(y, x)", "ceil(x)", "copysign(x, y)", "cos(x)", "degrees(x)", "e", "exp(x)", "fabs(x)", "factorial(n)", "floor(x)", "fmod(x, y)", "fsum(list)", "gcd(a, b)", "inf", "isclose(a, b)", "isfinite(x)", "isinf(x)", "isnan(x)", "log(x, base)", "log10(x)", "log2(x)", "modf(x)", "nan", "pi", "pow(x, y)", "radians(x)", "sin(x)", "sqrt(x)", "tan(x)", "trunc(x)", NULL};

static const char* const PyRandom[] =
    {
        "choice(list)", "choices(list, weights, k)", "randint(a, b)", "random()", "seed(x)", "shuffle(list)", "uniform(a, b)", NULL};

static const char* const PyStr[] =
    {
        "count(s)", "encode()", "endswith(s)", "find(s, start)", "format(...)", "index(s)", "join(list)", "ljust(size, fill)", "lower()", "lstrip(chars)", "replace(old, new)", "rjust(size, fill)", "rstrip(chars)", "split(sep)", "startswith(s)", "strip(chars)", "upper()", "zfill(size)", NULL};

static const char* const PyList[] =
    {
        "append(v)", "clear()", "copy()", "count(v)", "extend(list)", "index(v)", "insert(i, v)", "pop(i)", "remove(v)", "reverse()", "sort(key, reverse)", NULL};

static const char* const PyDict[] =
    {
        "clear()", "copy()", "get(key, default)", "items()", "keys()", "pop(key, default)", "update(other)", "values()", NULL};

static const char* const PySet[] =
    {
        "add(v)", "clear()", "copy()", "difference(s)", "discard(v)", "intersection(s)", "isdisjoint(s)", "issubset(s)", "issuperset(s)", "remove(v)", "symmetric_difference(s)", "union(s)", "update(s)", NULL};

// --- Ruby

static const char* const RbGlobals[] =
    {
        "Array", "Comparable", "Enumerable", "Float", "Hash", "Integer", "Math", "Random", "Range", "String", "Struct", "Time", "lambda", "loop", "proc", "raise(message)", "rand(n)", NULL};

static const char* const RbMath[] =
    {
        "E", "PI", "acos(x)", "asin(x)", "atan(x)", "atan2(y, x)", "cbrt(x)", "cos(x)", "cosh(x)", "exp(x)", "hypot(x, y)", "log(x)", "log10(x)", "log2(x)", "sin(x)", "sinh(x)", "sqrt(x)", "tan(x)", "tanh(x)", NULL};

static const char* const RbArray[] =
    {
        "all?", "any?", "at(i)", "clear", "collect", "combination(n)", "compact", "concat(list)", "count", "cycle", "delete(v)", "delete_at(i)", "delete_if", "detect", "dig(i)", "drop(n)", "each", "each_cons(n)", "each_slice(n)", "each_with_index", "each_with_object(o)", "empty?", "fetch(i)", "fill(v)", "filter", "filter_map", "find", "find_all", "find_index", "first", "flat_map", "flatten", "group_by", "include?(v)", "index(v)", "inject", "insert(i, v)", "join(sep)", "last", "length", "map", "map!", "max", "max_by", "min", "min_by", "minmax", "none?", "one?", "partition", "permutation(n)", "pop", "product(list)", "push(v)", "reduce", "reject", "reject!", "replace(list)", "reverse", "reverse_each", "rotate(n)", "sample", "select", "select!", "shift", "shuffle", "shuffle!", "size", "slice(i, n)", "sort", "sort!", "sort_by", "sort_by!", "sum", "take(n)", "take_while", "tally", "to_a", "to_h", "transpose", "uniq", "unshift(v)", "values_at(...)", "zip(list)", NULL};

static const char* const RbString[] =
    {
        "bytes", "capitalize", "center(size)", "chars", "chomp", "chop", "chr", "count(s)", "delete(s)", "downcase", "each_char", "empty?", "end_with?(s)", "gsub(what, by)", "hex", "include?(s)", "index(s)", "insert(i, s)", "length", "lines", "ljust(size)", "lstrip", "ord", "replace(s)", "reverse", "rindex(s)", "rjust(size)", "rstrip", "size", "slice(i, n)", "split(sep)", "squeeze", "start_with?(s)", "strip", "sub(what, by)", "swapcase", "to_f", "to_i", "to_sym", "tr(from, to)", "upcase", NULL};

static const char* const RbHash[] =
    {
        "all?", "any?", "clear", "compact", "count", "default", "delete(key)", "delete_if", "each", "each_key", "each_pair", "each_value", "each_with_index", "empty?", "except(key)", "fetch(key)", "filter", "find", "group_by", "has_key?(key)", "has_value?(v)", "include?(key)", "invert", "keep_if", "key(v)", "key?(key)", "keys", "length", "map", "max_by", "merge(other)", "merge!(other)", "min_by", "none?", "reduce", "reject", "reject!", "select", "select!", "size", "sort_by", "store(key, v)", "sum", "to_a", "transform_values", "update(other)", "value?(v)", "values", NULL};

// --- C and Rust: the vVPU of tic80.h and tic80.rs. A cart has no library but these

static const char* const CGlobals[] =
    {
        "VEC_ADD", "VEC_DIV", "VEC_MAX", "VEC_MIN", "VEC_MUL", "VEC_SUB", "Vec", "vec_clamp(dst, lo, hi)", "vec_count(v)", "vec_cross(dst, a, b)", "vec_dim(v)", "vec_distance(dst, a, b)", "vec_dot(dst, a, b)", "vec_floor(dst, a)", "vec_free(v)", "vec_get(v, i, j)", "vec_gettheta(dst, a)", "vec_length(dst, a)", "vec_lerp(dst, to, t)", "vec_madd(dst, src, k)", "vec_matmul(dst, a, m)", "vec_new(count, dim)", "vec_normalize(dst, a)", "vec_op(op, dst, a, b)", "vec_opk(op, dst, a, k)", "vec_read(v, floats)", "vec_rotate(dst, a, angle)", "vec_set(v, i, j, value)", "vec_wrap(dst, size)", "vec_write(v, floats)", NULL};

static const char* const RustGlobals[] =
    {
        "Batch", "VecOp", NULL};

static const char* const RustBatchOf[] =
    {
        "from(floats, dim)", "new(count, dim)", "vec(floats)", NULL};

static const char* const RustBatch[] =
    {
        "clamp(lo, hi)", "clone()", "count()", "cross(b)", "dim()", "dist(b)", "dot(b)", "floor()", "get(i, j)", "gettheta()", "len()", "lerp(to, t)", "madd(v, k)", "mat(m)", "max(b)", "min(b)", "norm()", "put(op, a, b)", "put_k(op, a, k)", "read(floats)", "rotate(angle)", "set(i, j, value)", "to_vec()", "wrap(size)", "write(floats)", NULL};

static const char* const RustVecOp[] =
    {
        "Add", "Div", "Max", "Min", "Mul", "Sub", NULL};

// --- Rhai: its vectors

static const char* const RhaiGlobals[] =
    {
        "vec(...)", NULL};

static const char* const RhaiVec[] =
    {
        "clamp(lo, hi)", "copy()", "count", "cross(b)", "dim", "dist(b)", "dot(b)", "floor()", "gettheta()", "len()", "lerp(to, t)", "list()", "madd(v, k)", "mat(m)", "max(b)", "min(b)", "neg()", "norm()", "rotate(angle)", "w", "wrap(size)", "x", "y", "z", NULL};

static const LangLib LuaLibs[] =
    {
        {NULL, LuaGlobals, NULL},
        {"math", LuaMath, NULL},
        {"string", LuaString, NULL},
        {"table", LuaTable, NULL},
        {"os", LuaOs, NULL},
        {"io", LuaIo, NULL},
        {"io.open()", LuaFile, NULL},
        {"coroutine", LuaCoroutine, NULL},
        {"debug", LuaDebug, NULL},
        {"package", LuaPackage, NULL},
        {"vec", LuaVec, NULL},
        {"vec()", LuaVecs, NULL},
        {"string.format()", NULL, "string"},
        {"string.rep()", NULL, "string"},
        {"string.sub()", NULL, "string"},
        {"string.lower()", NULL, "string"},
        {"string.upper()", NULL, "string"},
        {"string.reverse()", NULL, "string"},
        {"string.char()", NULL, "string"},
        {"string.gsub()", NULL, "string"},
        {"string.match()", NULL, "string"},
        {"table.concat()", NULL, "string"},
        {"tostring()", NULL, "string"},
        {"type()", NULL, "string"},
        {"vec().norm()", NULL, "vec()"},
        {"vec().copy()", NULL, "vec()"},
        {"vec().madd()", NULL, "vec()"},
        {"vec().lerp()", NULL, "vec()"},
        {"vec().wrap()", NULL, "vec()"},
        {"vec().clamp()", NULL, "vec()"},
        {"vec().floor()", NULL, "vec()"},
        {"vec().min()", NULL, "vec()"},
        {"vec().max()", NULL, "vec()"},
        {"vec().mat()", NULL, "vec()"},
        {"vec().rotate()", NULL, "vec()"},
        {"vec().cross()", NULL, "vec()"},
        {"vec.batch()", NULL, "vec()"},
        {NULL, NULL, NULL}};

static const LangLib Lua55Libs[] =
    {
        {NULL, LuaGlobals, NULL},
        {"math", Lua55Math, NULL},
        {"string", LuaString, NULL},
        {"table", Lua55Table, NULL},
        {"os", LuaOs, NULL},
        {"io", LuaIo, NULL},
        {"io.open()", LuaFile, NULL},
        {"coroutine", Lua55Coroutine, NULL},
        {"debug", LuaDebug, NULL},
        {"package", LuaPackage, NULL},
        {"vec", LuaVec, NULL},
        {"vec()", LuaVecs, NULL},
        {"string.format()", NULL, "string"},
        {"string.rep()", NULL, "string"},
        {"string.sub()", NULL, "string"},
        {"string.lower()", NULL, "string"},
        {"string.upper()", NULL, "string"},
        {"string.reverse()", NULL, "string"},
        {"string.char()", NULL, "string"},
        {"string.gsub()", NULL, "string"},
        {"string.match()", NULL, "string"},
        {"table.concat()", NULL, "string"},
        {"tostring()", NULL, "string"},
        {"type()", NULL, "string"},
        {"vec().norm()", NULL, "vec()"},
        {"vec().copy()", NULL, "vec()"},
        {"vec().madd()", NULL, "vec()"},
        {"vec().lerp()", NULL, "vec()"},
        {"vec().wrap()", NULL, "vec()"},
        {"vec().clamp()", NULL, "vec()"},
        {"vec().floor()", NULL, "vec()"},
        {"vec().min()", NULL, "vec()"},
        {"vec().max()", NULL, "vec()"},
        {"vec().mat()", NULL, "vec()"},
        {"vec().rotate()", NULL, "vec()"},
        {"vec().cross()", NULL, "vec()"},
        {"vec.batch()", NULL, "vec()"},
        {NULL, NULL, NULL}};

static const LangLib JsLibs[] =
    {
        {NULL, JsGlobals, NULL},
        {"Math", JsMath, NULL},
        {"JSON", JsJson, NULL},
        {"Object", JsObject, NULL},
        {"Array", JsArrayOf, NULL},
        {"Array()", JsArray, NULL},
        {"String", JsStringOf, NULL},
        {"String()", JsString, NULL},
        {"Number", JsNumberOf, NULL},
        {"Number()", JsNumber, NULL},
        {"Map()", JsMap, NULL},
        {"Set()", JsSet, NULL},
        {"Promise", JsPromiseOf, NULL},
        {"Promise()", JsPromise, NULL},
        {"Date", JsDateOf, NULL},
        {"Date()", JsDate, NULL},
        {"Vec", JsVecOf, NULL},
        {"Vec()", JsVec, NULL},
        {"Float32Array()", NULL, "Array()"},
        {"Int16Array()", NULL, "Array()"},
        {"Int32Array()", NULL, "Array()"},
        {"Uint8Array()", NULL, "Array()"},
        {"Uint16Array()", NULL, "Array()"},
        {"Uint32Array()", NULL, "Array()"},
        {"Object.keys()", NULL, "Array()"},
        {"Object.values()", NULL, "Array()"},
        {"Object.entries()", NULL, "Array()"},
        {"Array.from()", NULL, "Array()"},
        {"Array.of()", NULL, "Array()"},
        {"Array().concat()", NULL, "Array()"},
        {"Array().filter()", NULL, "Array()"},
        {"Array().map()", NULL, "Array()"},
        {"Array().slice()", NULL, "Array()"},
        {"Array().sort()", NULL, "Array()"},
        {"Array().reverse()", NULL, "Array()"},
        {"Array().splice()", NULL, "Array()"},
        {"Array().flat()", NULL, "Array()"},
        {"Array().flatMap()", NULL, "Array()"},
        {"Array().fill()", NULL, "Array()"},
        {"Array().join()", NULL, "String()"},
        {"JSON.stringify()", NULL, "String()"},
        {"String.fromCharCode()", NULL, "String()"},
        {"Number().toFixed()", NULL, "String()"},
        {"Number().toString()", NULL, "String()"},
        {"readFile()", NULL, "String()"},
        {"String().charAt()", NULL, "String()"},
        {"String().concat()", NULL, "String()"},
        {"String().padEnd()", NULL, "String()"},
        {"String().padStart()", NULL, "String()"},
        {"String().repeat()", NULL, "String()"},
        {"String().replace()", NULL, "String()"},
        {"String().replaceAll()", NULL, "String()"},
        {"String().slice()", NULL, "String()"},
        {"String().substring()", NULL, "String()"},
        {"String().toLowerCase()", NULL, "String()"},
        {"String().toUpperCase()", NULL, "String()"},
        {"String().trim()", NULL, "String()"},
        {"String().trimEnd()", NULL, "String()"},
        {"String().trimStart()", NULL, "String()"},
        {"String().split()", NULL, "Array()"},
        {"Vec().add()", NULL, "Vec()"},
        {"Vec().sub()", NULL, "Vec()"},
        {"Vec().mul()", NULL, "Vec()"},
        {"Vec().div()", NULL, "Vec()"},
        {"Vec().min()", NULL, "Vec()"},
        {"Vec().max()", NULL, "Vec()"},
        {"Vec().neg()", NULL, "Vec()"},
        {"Vec().floor()", NULL, "Vec()"},
        {"Vec().copy()", NULL, "Vec()"},
        {"Vec().norm()", NULL, "Vec()"},
        {"Vec().madd()", NULL, "Vec()"},
        {"Vec().lerp()", NULL, "Vec()"},
        {"Vec().wrap()", NULL, "Vec()"},
        {"Vec().clamp()", NULL, "Vec()"},
        {"Vec().cross()", NULL, "Vec()"},
        {"Vec().mat()", NULL, "Vec()"},
        {"Vec().rotate()", NULL, "Vec()"},
        {"Vec.batch()", NULL, "Vec()"},
        {NULL, NULL, NULL}};

static const LangLib PythonLibs[] =
    {
        {NULL, PyGlobals, NULL},
        {"math", PyMath, NULL},
        {"random", PyRandom, NULL},
        {"str()", PyStr, NULL},
        {"list()", PyList, NULL},
        {"dict()", PyDict, NULL},
        {"set()", PySet, NULL},
        {"str().lower()", NULL, "str()"},
        {"str().upper()", NULL, "str()"},
        {"str().strip()", NULL, "str()"},
        {"str().lstrip()", NULL, "str()"},
        {"str().rstrip()", NULL, "str()"},
        {"str().replace()", NULL, "str()"},
        {"str().join()", NULL, "str()"},
        {"str().ljust()", NULL, "str()"},
        {"str().rjust()", NULL, "str()"},
        {"str().zfill()", NULL, "str()"},
        {"str().format()", NULL, "str()"},
        {"str().split()", NULL, "list()"},
        {"sorted()", NULL, "list()"},
        {"list().copy()", NULL, "list()"},
        {NULL, NULL, NULL}};

static const LangLib RubyLibs[] =
    {
        {NULL, RbGlobals, NULL},
        {"Math", RbMath, NULL},
        {"Array.new()", RbArray, NULL},
        {"String.new()", RbString, NULL},
        {"Hash.new()", RbHash, NULL},
        {NULL, NULL, NULL}};

static const LangLib CLibs[] =
    {
        {NULL, CGlobals, NULL},
        {NULL, NULL, NULL}};

static const LangLib RustLibs[] =
    {
        {NULL, RustGlobals, NULL},
        {"Batch", RustBatchOf, NULL},
        {"Batch()", RustBatch, NULL},
        {"VecOp", RustVecOp, NULL},
        {"Batch.from()", NULL, "Batch()"},
        {"Batch.new()", NULL, "Batch()"},
        {"Batch.vec()", NULL, "Batch()"},
        {"Batch().clamp()", NULL, "Batch()"},
        {"Batch().clone()", NULL, "Batch()"},
        {"Batch().cross()", NULL, "Batch()"},
        {"Batch().dist()", NULL, "Batch()"},
        {"Batch().dot()", NULL, "Batch()"},
        {"Batch().floor()", NULL, "Batch()"},
        {"Batch().gettheta()", NULL, "Batch()"},
        {"Batch().len()", NULL, "Batch()"},
        {"Batch().lerp()", NULL, "Batch()"},
        {"Batch().madd()", NULL, "Batch()"},
        {"Batch().mat()", NULL, "Batch()"},
        {"Batch().max()", NULL, "Batch()"},
        {"Batch().min()", NULL, "Batch()"},
        {"Batch().norm()", NULL, "Batch()"},
        {"Batch().put()", NULL, "Batch()"},
        {"Batch().put_k()", NULL, "Batch()"},
        {"Batch().rotate()", NULL, "Batch()"},
        {"Batch().wrap()", NULL, "Batch()"},
        {NULL, NULL, NULL}};

static const LangLib RhaiLibs[] =
    {
        {NULL, RhaiGlobals, NULL},
        {"vec", LuaVec, NULL},
        {"vec()", RhaiVec, NULL},
        {"vec.batch()", NULL, "vec()"},
        {"vec().clamp()", NULL, "vec()"},
        {"vec().copy()", NULL, "vec()"},
        {"vec().cross()", NULL, "vec()"},
        {"vec().floor()", NULL, "vec()"},
        {"vec().lerp()", NULL, "vec()"},
        {"vec().madd()", NULL, "vec()"},
        {"vec().mat()", NULL, "vec()"},
        {"vec().max()", NULL, "vec()"},
        {"vec().min()", NULL, "vec()"},
        {"vec().neg()", NULL, "vec()"},
        {"vec().norm()", NULL, "vec()"},
        {"vec().rotate()", NULL, "vec()"},
        {"vec().wrap()", NULL, "vec()"},
        {NULL, NULL, NULL}};

// clang-format on

const LangLib* lang_libs(const tic_script* script)
{
    static const LangLib None[] = {{NULL, NULL, NULL}};
    static const struct
    {
        const char* name;
        const LangLib* libs;

    } Languages[] = {
        {"lua", LuaLibs},
        {"lua55", Lua55Libs},
        {"moon", LuaLibs},
        {"yue", LuaLibs},
        {"js", JsLibs},
        {"ts", JsLibs},
        {"python", PythonLibs},
        {"ruby", RubyLibs},
        {"c", CLibs},
        {"rust", RustLibs},
        {"rhai", RhaiLibs},
    };

    for(s32 i = 0; script && script->name && i < (s32)COUNT_OF(Languages); i++)
        if(strcmp(script->name, Languages[i].name) == 0)
            return Languages[i].libs;

    return None;
}

s32 lang_lib_size(const char* name)
{
    return (s32)strcspn(name, "(");
}
