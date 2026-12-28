#include "PEImage.h"
#include <cassert>
#include <cstdio>
#include <functional>
#include <stdexcept>

namespace {
using Bytes = std::vector<uint8_t>;
void put(Bytes &bytes, size_t at, uint64_t value, unsigned length = 4) {
    for (unsigned i = 0; i < length; ++i) bytes.at(at + i) = value >> (8 * i);
}
void text(Bytes &bytes, size_t at, const char *string) {
    do { bytes.at(at++) = *string; } while (*string++);
}
uint64_t get(std::span<const uint8_t> bytes, size_t at) {
    uint64_t result = 0;
    for (unsigned i = 0; i < 8; ++i) result |= uint64_t(bytes[at + i]) << (8 * i);
    return result;
}
Bytes fixture() {
    Bytes b(0xc00);
    put(b, 0, 0x5a4d, 2); put(b, 60, 0x80);
    put(b, 0x80, 0x4550); put(b, 0x84, 0xaa64, 2); put(b, 0x86, 4, 2);
    put(b, 0x94, 240, 2); put(b, 0x96, 0x2022, 2);
    constexpr size_t op = 0x98;
    put(b, op, 0x20b, 2); put(b, op + 16, 0x1000);
    put(b, op + 24, 0x180000000ULL, 8);
    put(b, op + 32, 0x1000); put(b, op + 36, 0x200);
    put(b, op + 56, 0x5000); put(b, op + 60, 0x400); put(b, op + 108, 16);
    put(b, op + 112, 0x4000); put(b, op + 116, 0x100); // exports
    put(b, op + 120, 0x3000); put(b, op + 124, 40); // imports
    put(b, op + 152, 0x2000); put(b, op + 156, 12); // relocations
    for (unsigned i = 0; i < 4; ++i) {
        size_t row = op + 240 + i * 40;
        put(b, row + 8, 0x200); put(b, row + 12, (i + 1) * 0x1000);
        put(b, row + 16, 0x200); put(b, row + 20, 0x400 + i * 0x200);
        put(b, row + 36, i == 0 ? 0x60000020 : 0x40000040);
    }
    put(b, 0x410, 0x180001000ULL, 8);
    put(b, 0x600, 0x1000); put(b, 0x604, 12); put(b, 0x608, 0xa010, 2);
    put(b, 0x800, 0x3080); put(b, 0x80c, 0x3060); put(b, 0x810, 0x30a0);
    text(b, 0x860, "ntdll.dll"); put(b, 0x880, 0x30c0, 8);
    text(b, 0x8c2, "RtlCompareMemory");
    put(b, 0xa14, 1); put(b, 0xa18, 1); put(b, 0xa1c, 0x4040);
    put(b, 0xa20, 0x4048); put(b, 0xa24, 0x404c);
    put(b, 0xa40, 0x1000); put(b, 0xa48, 0x4060); text(b, 0xa60, "RtlCompareMemory");
    return b;
}
void rejects(const std::function<void()> &operation) {
    bool rejected = false;
    try { operation(); } catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
}
}

int main() {
    auto file = fixture();
    auto image = wincarry::PEImage::parse(file);
    auto rights=image.pageProtections(16384);
    assert(rights==std::vector<uint32_t>({0x20,2}));
    rejects([&]{image.pageProtections(4097);});
    auto metadata=image.imageInformation(0x200000000ULL);
    assert(get(metadata,0)==0x200001000ULL && metadata[48]==0x64 && metadata[49]==0xaa && metadata[50]==1);
    assert((metadata[51]&4) && get(metadata,56)==file.size());
    rejects([&]{image.imageInformation(UINT64_MAX);});
    assert(image.machine() == 0xaa64 && image.isDLL() && image.entryPoint() == 0x1000);
    assert(image.exportedFunction("RtlCompareMemory") == 0x1000);
    assert(image.bytes()[0x1200] == 0); // unmapped tail is zero-initialized
    unsigned resolutions = 0;
    image.prepare(0x200000000ULL, [&](const auto &module, const auto &symbol, uint16_t ordinal) {
        ++resolutions;
        assert(module == "ntdll.dll" && symbol == "RtlCompareMemory" && !ordinal);
        return 0x200001234ULL;
    });
    assert(resolutions == 1);
    assert(get(image.bytes(), 0x1010) == 0x200001000ULL);
    assert(get(image.bytes(), 0x30a0) == 0x200001234ULL);
    rejects([&] { image.prepare(0x200000000ULL, {}); });
    rejects([&] { image.exportedFunction("MissingExport"); });
    rejects([&] { auto i = wincarry::PEImage::parse(file); i.prepare(0x200000000ULL, {}); });
    auto check = [&](size_t offset, uint64_t value, unsigned count = 4) {
        auto bad = file; put(bad, offset, value, count);
        rejects([&] {
            auto i = wincarry::PEImage::parse(bad);
            i.prepare(0x200000000ULL, [](const auto &, const auto &, uint16_t) { return 0x200001234ULL; });
        });
    };
    check(60, 0xfffffff0); // overflowing header
    check(0x86, 97, 2); // section limit
    check(0x98 + 56, 0x80000000); // oversized image
    check(0x98 + 240 + 40 + 12, 0x1000); // section overlap
    check(0x98 + 240 + 20, 0xfffffe00); // raw data outside file
    check(0x98 + 120, 0x1800); // import directory in an unmapped gap
    check(0x604, 6); // invalid relocation block
    check(0x608, 0x3010, 2); // unsupported relocation type
    check(0x600, 0xfffff000); // overflowing relocation target
    check(0x880, 0xfffffff0ULL, 8); // invalid import-name pointer
    check(0x80c, 0x4fff); // unterminated/unmapped module string
    {
        auto bad = file; put(bad, 0xa40, 0x4060); // forwarded export, never call as code
        rejects([&] { wincarry::PEImage::parse(bad).exportedFunction("RtlCompareMemory"); });
    }
    {
        auto bad = file; put(bad, 0xa4c, 4, 2); // invalid export ordinal
        rejects([&] { wincarry::PEImage::parse(bad).exportedFunction("RtlCompareMemory"); });
    }
    rejects([&]{image.exportedWritableData("RtlCompareMemory",8);});
    {auto writable=file;put(writable,0xa40,0x3180);put(writable,0x98+240+2*40+36,0xc0000040);
        auto data=wincarry::PEImage::parse(writable);
        assert(data.exportedWritableData("RtlCompareMemory",8)==0x3180);
        rejects([&]{data.exportedFunction("RtlCompareMemory");});
        rejects([&]{data.exportedWritableData("RtlCompareMemory",129);});}
    // Shared metadata rebinding requires one aligned pointer in writable,
    // non-executable data, never an unbounded byte-pattern patch.
    {auto data=file;put(data,0x98+240+2*40+36,0xc0000040);put(data,0x980,0x7ffe0000,8);
        put(data,0x480,0x7ffe0000,8); // Code occurrence must be ignored.
        assert(wincarry::PEImage::parse(data).uniqueWritablePointer(0x7ffe0000)==0x3180);
        auto missing=data;put(missing,0x980,0,8);rejects([&]{wincarry::PEImage::parse(missing).uniqueWritablePointer(0x7ffe0000);});
        auto duplicate=data;put(duplicate,0x988,0x7ffe0000,8);rejects([&]{wincarry::PEImage::parse(duplicate).uniqueWritablePointer(0x7ffe0000);});
        auto readonly=data;put(readonly,0x98+240+2*40+36,0x40000040);rejects([&]{wincarry::PEImage::parse(readonly).uniqueWritablePointer(0x7ffe0000);});
        auto unaligned=data;put(unaligned,0x980,0,8);put(unaligned,0x981,0x7ffe0000,8);rejects([&]{wincarry::PEImage::parse(unaligned).uniqueWritablePointer(0x7ffe0000);});}
    // TLS directory and pointers are validated after relocation/import setup.
    auto tlsFile=fixture();
    put(tlsFile,0x98+112+9*8,0x4100); put(tlsFile,0x98+116+9*8,40);
    put(tlsFile,0x98+240+2*40+36,0xc0000040); // writable TLS index section
    constexpr uint64_t base=0x180000000ULL;
    put(tlsFile,0xb00,base+0x3188,8);put(tlsFile,0xb08,base+0x318c,8);
    put(tlsFile,0xb10,base+0x3180,8);put(tlsFile,0xb18,base+0x4180,8);
    put(tlsFile,0xb20,8);put(tlsFile,0xb80,base+0x1000,8);
    auto tlsImage=[&](const Bytes &bytes){auto value=wincarry::PEImage::parse(bytes);
        value.prepare(base,[](const auto &,const auto &,uint16_t){return base+0x1234;});return value;};
    auto tls=tlsImage(tlsFile).tls(base);
    assert(tls.indexRVA==0x3180 && tls.data.size()==4 && tls.zeroFill==8 && tls.callbacks==std::vector<uint32_t>{0x1000});
    rejects([&]{wincarry::PEImage::parse(tlsFile).tls(base);});
    auto badTLS=[&](size_t at,uint64_t value,unsigned count=8){auto bad=tlsFile;put(bad,at,value,count);
        rejects([&]{tlsImage(bad).tls(base);});};
    badTLS(0x98+116+9*8,39,4); // short directory
    badTLS(0xb00,base+0x318d); // reversed template
    badTLS(0xb08,base+0x5000); // template spans an unmapped gap
    badTLS(0xb20,1024*1024,4); // combined template/zero-fill limit
    badTLS(0xb10,base-1); // index before image
    badTLS(0xb10,base+0x1000); // read-only/executable index
    badTLS(0xb18,base+0x4fff); // callback table outside mapped range
    badTLS(0xb80,base+0x3188); // non-executable callback
    {auto bad=tlsFile;put(bad,0xbf8,base+0x1000,8);put(bad,0xb18,base+0x41f8,8);
        rejects([&]{tlsImage(bad).tls(base);});}
    // Every truncated prefix must fail before execution or resolver callbacks.
    for (size_t length = 0; length < file.size(); ++length)
        rejects([&] { wincarry::PEImage::parse(std::span(file.data(), length)); });
    std::puts("PE loader: mapping, relocations, imports, exports, malformed images and all truncated prefixes passed");
}
