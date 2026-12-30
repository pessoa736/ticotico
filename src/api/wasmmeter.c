#include "wasmmeter.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum
{
    SectionType = 1,
    SectionImport = 2,
    SectionFunction = 3,
    SectionGlobal = 6,
    SectionExport = 7,
    SectionCode = 10,
    SectionLast = 13,

    ImportFunction = 0,
    ImportTable = 1,
    ImportMemory = 2,
    ImportGlobal = 3,

    TypeFunction = 0x60,
    TypeI64 = 0x7e,
    BlockEmpty = 0x40,

    OpUnreachable = 0x00,
    OpNop = 0x01,
    OpBlock = 0x02,
    OpLoop = 0x03,
    OpIf = 0x04,
    OpElse = 0x05,
    OpEnd = 0x0b,
    OpBr = 0x0c,
    OpBrIf = 0x0d,
    OpBrTable = 0x0e,
    OpReturn = 0x0f,
    OpCall = 0x10,
    OpCallIndirect = 0x11,
    OpReturnCall = 0x12,
    OpReturnCallIndirect = 0x13,
    OpDrop = 0x1a,
    OpSelect = 0x1b,
    OpSelectTyped = 0x1c,
    OpLocalGet = 0x20,
    OpLocalTee = 0x22,
    OpGlobalGet = 0x23,
    OpGlobalSet = 0x24,
    OpLoadFirst = 0x28,
    OpStoreLast = 0x3e,
    OpMemorySize = 0x3f,
    OpMemoryGrow = 0x40,
    OpI32Const = 0x41,
    OpI64Const = 0x42,
    OpF32Const = 0x43,
    OpF64Const = 0x44,
    OpI64GtS = 0x55,
    OpI64Add = 0x7c,
    OpExtendLast = 0xc4,
    OpExtended = 0xfc,

    ExtendedMemoryCopy = 10,
    ExtendedMemoryFill = 11,
};

typedef struct
{
    const u8* at;
    const u8* end;
    bool failed;
} Reader;

typedef struct
{
    u8* data;
    u32 size;
    u32 room;
    bool failed;
} Writer;

typedef struct
{
    u32 types;
    u32 functions; // the imported ones, then the module's own
    u32 globals;
    u32 limit;
} Module;

static u8 readByte(Reader* in)
{
    if(in->failed || in->at >= in->end)
    {
        in->failed = true;
        return 0;
    }

    return *in->at++;
}

static void skip(Reader* in, u32 count)
{
    if(in->failed || (size_t)(in->end - in->at) < count)
        in->failed = true;
    else
        in->at += count;
}

static u32 readU32(Reader* in)
{
    u32 value = 0;

    for(s32 shift = 0; shift < 35; shift += 7)
    {
        const u8 byte = readByte(in);

        // five bytes hold 35 bits, and the last three say nothing
        if(shift == 28 && byte > 0x0f)
            break;

        value |= (u32)(byte & 0x7f) << shift;

        if(!(byte & 0x80))
            return value;
    }

    in->failed = true;
    return 0;
}

// a signed number, which nobody here needs to know
static void skipSigned(Reader* in, s32 bytes)
{
    while(bytes--)
        if(!(readByte(in) & 0x80))
            return;

    in->failed = true;
}

static void skipLimits(Reader* in)
{
    const u32 flags = readU32(in);

    readU32(in);

    if(flags & 1)
        readU32(in);

    if(flags > 1)
        in->failed = true;
}

static void put(Writer* out, const void* data, size_t size)
{
    if(out->failed)
        return;

    if(size > out->room - out->size)
    {
        const size_t room = ((size_t)out->size + size) * 3 / 2 + 64;
        u8* grown = room < 0x40000000 ? realloc(out->data, room) : NULL;

        if(!grown)
        {
            out->failed = true;
            return;
        }

        out->data = grown;
        out->room = (u32)room;
    }

    if(size)
        memcpy(out->data + out->size, data, size);

    out->size += (u32)size;
}

static void putByte(Writer* out, u8 byte)
{
    put(out, &byte, 1);
}

static void putU32(Writer* out, u32 value)
{
    do
    {
        const u8 byte = value & 0x7f;
        value >>= 7;
        putByte(out, (u8)(value ? byte | 0x80 : byte));
    } while(value);
}

static void putI64Const(Writer* out, u32 value)
{
    putByte(out, OpI64Const);

    // signed: a last byte with the sign's bit set would be a negative number
    for(; value > 0x3f; value >>= 7)
        putByte(out, (u8)((value & 0x7f) | 0x80));

    putByte(out, (u8)value);
}

// a part with its size before it
static void putSized(Writer* out, Writer* part)
{
    putU32(out, part->size);
    put(out, part->data, part->size);

    out->failed |= part->failed;
    free(part->data);
    *part = (Writer){0};
}

static void putCharge(Writer* out, const Module* module, u32 cycles)
{
    if(!cycles)
        return;

    putByte(out, OpGlobalGet);
    putU32(out, module->globals);
    putI64Const(out, cycles);
    putByte(out, OpI64Add);
    putByte(out, OpGlobalSet);
    putU32(out, module->globals);
}

static void putQuestion(Writer* out, const Module* module)
{
    if(!module->limit)
        return;

    putByte(out, OpGlobalGet);
    putU32(out, module->globals);
    putI64Const(out, module->limit);
    putByte(out, OpI64GtS);
    putByte(out, OpIf);
    putByte(out, BlockEmpty);
    putByte(out, OpCall);
    putU32(out, module->functions);
    putByte(out, OpEnd);
}

// Reads what comes after an instruction's code, and gives its cycles. What only
// says where a value is takes none: wasm3 puts it into the instruction that
// uses it, as the compilers of the other languages' VMs do.
static u32 readOperands(Reader* in, u8 op)
{
    switch(op)
    {
        case OpNop:
        case OpElse:
        case OpEnd:
        case OpDrop:
            return 0;

        case OpBlock:
        case OpLoop:
            skipSigned(in, 5);
            return 0;

        case OpIf:
            skipSigned(in, 5);
            return 1;

        case OpUnreachable:
        case OpReturn:
        case OpSelect:
            return 1;

        case OpBr:
        case OpBrIf:
        case OpCall:
        case OpReturnCall:
        case OpGlobalGet:
        case OpGlobalSet:
            readU32(in);
            return 1;

        case OpBrTable:
            for(u32 count = readU32(in); count && !in->failed; count--)
                readU32(in);

            readU32(in);
            return 1;

        case OpCallIndirect:
        case OpReturnCallIndirect:
            readU32(in);
            readU32(in);
            return 1;

        case OpSelectTyped:
            for(u32 count = readU32(in); count && !in->failed; count--)
                readByte(in);

            return 1;

        case OpMemorySize:
        case OpMemoryGrow:
            readByte(in);
            return 1;

        case OpI32Const:
            skipSigned(in, 5);
            return 0;

        case OpI64Const:
            skipSigned(in, 10);
            return 0;

        case OpF32Const:
            skip(in, 4);
            return 0;

        case OpF64Const:
            skip(in, 8);
            return 0;

        case OpExtended:
        {
            const u32 extended = readU32(in);

            // the first eight are conversions, with nothing after them
            if(extended == ExtendedMemoryCopy)
                skip(in, 2);
            else if(extended == ExtendedMemoryFill)
                skip(in, 1);
            else if(extended >= 8)
                in->failed = true;

            return 1;
        }

        default:
            break;
    }

    if(op >= OpLocalGet && op <= OpLocalTee)
    {
        readU32(in);
        return 0;
    }

    if(op >= OpLoadFirst && op <= OpStoreLast)
    {
        readU32(in);
        readU32(in);
        return 1;
    }

    // the arithmetic
    if(op > OpF64Const && op <= OpExtendLast)
        return 1;

    in->failed = true;
    return 0;
}

// A function's locals and code. A run of instructions goes out, with its charge
// before it, where it ends: at a branch, or where one may land.
static void meterBody(Reader* in, Writer* out, const Module* module)
{
    const u8* start = in->at;

    for(u32 count = readU32(in); count && !in->failed; count--)
    {
        readU32(in);
        readByte(in);
    }

    if(in->failed)
        return;

    put(out, start, (size_t)(in->at - start));
    putQuestion(out, module);

    start = in->at;

    u32 cycles = 0;
    s32 depth = 1;

    // how many blocks deep the code after a jump is, which nothing runs; 0 for
    // code that runs
    s32 dead = 0;

    while(depth && !in->failed)
    {
        const u8 op = readByte(in);
        const u32 cost = readOperands(in, op);
        bool ends = false, jumps = false;

        if(!dead)
            cycles += cost;

        switch(op)
        {
            case OpBlock:
                depth++;
                break;

            case OpLoop:
            case OpIf:
                depth++;
                ends = true;
                break;

            case OpElse:
            case OpEnd:
                ends = true;
                break;

            case OpBrIf:
                ends = true;
                break;

            case OpUnreachable:
            case OpBr:
            case OpBrTable:
            case OpReturn:
            case OpReturnCall:
            case OpReturnCallIndirect:
                ends = jumps = true;
                break;

            default:
                break;
        }

        if(in->failed)
            return;

        if(!ends)
            continue;

        putCharge(out, module, cycles);
        put(out, start, (size_t)(in->at - start));
        start = in->at;
        cycles = 0;

        if(op == OpLoop && !dead)
            putQuestion(out, module);

        if((op == OpElse || op == OpEnd) && dead == depth)
            dead = 0;

        if(op == OpEnd)
            depth--;

        if(jumps && !dead)
            dead = depth;
    }

    // the last end is the body's
    if(in->at != in->end)
        in->failed = true;
}

static void meterCode(Reader* in, Writer* out, const Module* module)
{
    const u32 count = readU32(in);

    putU32(out, count + (module->limit ? 1 : 0));

    for(u32 i = 0; i < count && !in->failed && !out->failed; i++)
    {
        const u32 size = readU32(in);
        Reader body = {in->at, in->at, false};
        Writer metered = {0};

        skip(in, size);
        body.end = in->at;

        if(!in->failed)
            meterBody(&body, &metered, module);

        in->failed |= body.failed;
        putSized(out, &metered);
    }

    // the host's function: no locals, and nothing until the host is in
    if(module->limit)
    {
        static const u8 Empty[] = {2, 0, OpEnd};
        put(out, Empty, sizeof Empty);
    }
}

static void readImports(Reader* in, Module* module)
{
    for(u32 count = readU32(in); count && !in->failed; count--)
    {
        skip(in, readU32(in));
        skip(in, readU32(in));

        switch(readByte(in))
        {
            case ImportFunction:
                readU32(in);
                module->functions++;
                break;

            case ImportTable:
                readByte(in);
                skipLimits(in);
                break;

            case ImportMemory:
                skipLimits(in);
                break;

            case ImportGlobal:
                readByte(in);
                readByte(in);
                module->globals++;
                break;

            default:
                in->failed = true;
        }
    }
}

// a list with one more at its end
static void putList(Reader* in, Writer* out, const u8* added, u32 size)
{
    putU32(out, readU32(in) + 1);
    put(out, in->at, (size_t)(in->end - in->at));
    put(out, added, size);
}

WasmMeter wasm_meter(const u8* wasm, u32 size, u32 limit)
{
    static const u8 Magic[] = {0, 'a', 's', 'm', 1, 0, 0, 0};
    static const u8 Counter[] = {TypeI64, 1, OpI64Const, 0, OpEnd};
    static const u8 Host[] = {TypeFunction, 0, 0};

    if(!wasm || size < sizeof Magic || memcmp(wasm, Magic, sizeof Magic) != 0)
        return (WasmMeter){0};

    Module module = {.limit = limit};
    Reader in = {wasm + sizeof Magic, wasm + size, false};

    // the indexes come first: the code is after the lists, but a custom section
    // may be anywhere
    bool has[SectionLast + 1] = {false};

    while(in.at < in.end && !in.failed)
    {
        const u8 id = readByte(&in);
        const u32 length = readU32(&in);
        Reader part = {in.at, in.at, false};

        skip(&in, length);
        part.end = in.at;

        if(in.failed || id > SectionLast || (id && has[id]))
            return (WasmMeter){0};

        has[id] = true;

        if(id == SectionType)
            module.types = readU32(&part);
        else if(id == SectionImport)
            readImports(&part, &module);
        else if(id == SectionFunction)
            module.functions += readU32(&part);
        else if(id == SectionGlobal)
            module.globals += readU32(&part);

        if(part.failed)
            return (WasmMeter){0};
    }

    if(in.failed || !has[SectionType] || !has[SectionFunction] || !has[SectionCode])
        return (WasmMeter){0};

    Writer out = {0};
    put(&out, wasm, sizeof Magic);
    in.at = wasm + sizeof Magic;

    bool counter = has[SectionGlobal];

    while(in.at < in.end && !in.failed && !out.failed)
    {
        const u8* start = in.at;
        const u8 id = readByte(&in);
        const u32 length = readU32(&in);
        Reader part = {in.at, in.at, false};
        Writer changed = {0};

        skip(&in, length);
        part.end = in.at;

        // the first section that comes after the globals
        if(!counter && id >= SectionExport && id < SectionLast)
        {
            Writer globals = {0};
            putU32(&globals, 1);
            put(&globals, Counter, sizeof Counter);
            putByte(&out, SectionGlobal);
            putSized(&out, &globals);
            counter = true;
        }

        if(id == SectionType && limit)
            putList(&part, &changed, Host, sizeof Host);
        else if(id == SectionFunction && limit)
        {
            Writer type = {0};
            putU32(&type, module.types);
            putList(&part, &changed, type.data, type.size);
            changed.failed |= type.failed;
            free(type.data);
        }
        else if(id == SectionGlobal)
            putList(&part, &changed, Counter, sizeof Counter);
        else if(id == SectionCode)
            meterCode(&part, &changed, &module);
        else
        {
            put(&out, start, (size_t)(in.at - start));
            continue;
        }

        in.failed |= part.failed;
        putByte(&out, id);
        putSized(&out, &changed);
    }

    if(in.failed || out.failed || !counter)
    {
        free(out.data);
        return (WasmMeter){0};
    }

    return (WasmMeter){out.data, out.size, module.globals, module.functions};
}
