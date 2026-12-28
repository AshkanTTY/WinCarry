#include "PEImage.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace wincarry {
namespace {
constexpr uint64_t maximumImage = 64 * 1024 * 1024;
[[noreturn]] void invalid(const char *why) { throw std::runtime_error(why); }
bool inside(uint64_t offset, uint64_t count, uint64_t total) {
    return offset <= total && count <= total - offset;
}
uint64_t integer(std::span<const uint8_t> data, uint64_t offset, unsigned count) {
    if (!inside(offset, count, data.size())) invalid("Truncated PE data");
    uint64_t result = 0;
    for (unsigned i = 0; i < count; ++i) result |= uint64_t(data[offset + i]) << (8 * i);
    return result;
}
bool powerOfTwo(uint32_t value) { return value && !(value & (value - 1)); }
}

PEImage PEImage::read(const char *path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) invalid("Cannot open PE image");
    auto length = stream.tellg();
    if (length < 64 || length > maximumImage) invalid("PE file exceeds diagnostic size limits");
    std::vector<uint8_t> file(static_cast<size_t>(length));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char *>(file.data()), length)) invalid("Cannot read PE image");
    return parse(file);
}

PEImage PEImage::parse(std::span<const uint8_t> file) {
    if (file.size() > maximumImage || integer(file, 0, 2) != 0x5a4d) invalid("Invalid DOS header");
    uint64_t pe = integer(file, 60, 4);
    if (pe < 64 || integer(file, pe, 4) != 0x4550) invalid("Invalid PE signature");
    PEImage image;
    image.fileSize_=uint32_t(file.size());
    image.machine_ = uint16_t(integer(file, pe + 4, 2));
    if (image.machine_ != 0xaa64 && image.machine_ != 0x8664) invalid("Only ARM64 and AMD64 PE32+ images are supported by this loader");
    const auto count = integer(file, pe + 6, 2);
    const auto optionalSize = integer(file, pe + 20, 2);
    const auto flags = integer(file, pe + 22, 2);
    if (!count || count > 96 || !(flags & 2) || optionalSize < 112) invalid("Invalid COFF header");
    image.dll_ = flags & 0x2000;
    const uint64_t optional = pe + 24, table = optional + optionalSize;
    if (!inside(optional, optionalSize, file.size()) || !inside(table, count * 40, file.size()) ||
        integer(file, optional, 2) != 0x20b) invalid("Invalid PE32+ optional header");
    image.entry_ = uint32_t(integer(file, optional + 16, 4));
    image.preferredBase_ = integer(file, optional + 24, 8);
    uint32_t sectionAlign = uint32_t(integer(file, optional + 32, 4)), fileAlign = uint32_t(integer(file, optional + 36, 4));
    uint32_t size = uint32_t(integer(file, optional + 56, 4));
    image.headers_ = uint32_t(integer(file, optional + 60, 4));
    if (!powerOfTwo(sectionAlign) || sectionAlign < 4096 || !powerOfTwo(fileAlign) ||
        fileAlign < 512 || fileAlign > sectionAlign || !size || size > maximumImage || size % sectionAlign ||
        image.headers_ > size || image.headers_ < table + count * 40 || image.headers_ > file.size())
        invalid("Invalid PE image layout");
    image.bytes_.resize(size);
    std::copy_n(file.begin(), image.headers_, image.bytes_.begin());
    for (uint64_t i = 0; i < count; ++i) {
        uint64_t row = table + i * 40;
        uint32_t virtualSize = uint32_t(integer(file, row + 8, 4)), rva = uint32_t(integer(file, row + 12, 4));
        uint32_t rawSize = uint32_t(integer(file, row + 16, 4)), raw = uint32_t(integer(file, row + 20, 4));
        uint32_t extent = std::max(virtualSize, rawSize), sectionFlags = uint32_t(integer(file, row + 36, 4));
        if (!extent) continue;
        if (rva < image.headers_ || rva % sectionAlign || !inside(rva, extent, size) ||
            (rawSize && (!inside(raw, rawSize, file.size()) || raw < image.headers_ || raw % fileAlign)))
            invalid("Invalid PE section range");
        for (const auto &other : image.sections_)
            if (uint64_t(rva) < uint64_t(other.rva) + other.size && uint64_t(other.rva) < uint64_t(rva) + extent)
                invalid("Overlapping PE sections");
        image.sections_.push_back({rva, extent, sectionFlags});
        if (rawSize) std::copy_n(file.begin() + raw, rawSize, image.bytes_.begin() + rva);
    }
    uint64_t directories = integer(file, optional + 108, 4);
    if (directories > 16 || 112 + directories * 8 > optionalSize) invalid("Invalid PE directory table");
    for (unsigned i = 0; i < directories; ++i) {
        auto &directory = image.directories_[i];
        directory.rva = uint32_t(integer(file, optional + 112 + i * 8, 4));
        directory.size = uint32_t(integer(file, optional + 116 + i * 8, 4));
        // Security/certificate directory describes file offsets, not an RVA.
        if (i == 4) {
            if (directory.size && !inside(directory.rva, directory.size, file.size())) invalid("Invalid certificate directory");
        } else if ((directory.rva == 0) != (directory.size == 0) ||
                   (directory.size && !image.mapped(directory.rva, directory.size))) invalid("Invalid PE data directory");
    }
    if (image.entry_ && !image.executable(image.entry_)) invalid("PE entry point is not executable");
    if (!inside(image.preferredBase_, size, UINT64_MAX)) invalid("PE preferred base overflows");
    return image;
}

bool PEImage::mapped(uint64_t rva, uint64_t count) const {
    if (!inside(rva, count, bytes_.size())) return false;
    if (inside(rva, count, headers_)) return true;
    for (const auto &section : sections_)
        if (rva >= section.rva && inside(rva - section.rva, count, section.size)) return true;
    return false;
}

std::vector<uint8_t> PEImage::apiSetSchema() const {
    if(prepared_)invalid("API-set extraction requires an unmodified image");
    uint64_t nt=u32(0x3c),table=nt+24+u16(nt+20);
    uint32_t found=0,extent=0;
    for(unsigned i=0;i<u16(nt+6);++i) {
        uint64_t row=table+i*40;
        if(std::memcmp(bytes_.data()+row,".apiset",8))continue;
        if(found)invalid("Duplicate API-set section");
        found=u32(row+12);extent=u32(row+8);
        uint32_t flags=u32(row+36);
        if(!(flags&0x40000000)||(flags&0xa0000000))invalid("API-set section must be read-only data");
    }
    if(!found||extent<28||extent>2*1024*1024||!mapped(found,extent))invalid("Invalid API-set section");
    uint32_t size=u32(found+4),count=u32(found+12),entries=u32(found+16),hashes=u32(found+20);
    if(u32(found)!=6||size<28||size>extent||!count||count>4096||!u32(found+24))invalid("Invalid API-set header");
    auto range=[&](uint32_t offset,uint64_t bytes){if(offset<28||offset>size||bytes>size-offset)invalid("Invalid API-set range");};
    if(entries%4||hashes%4)invalid("Unaligned API-set tables");
    range(entries,uint64_t(count)*24);range(hashes,uint64_t(count)*8);
    auto string=[&](uint32_t offset,uint32_t length,bool empty) {
        if(!length){if(!empty||offset>size)invalid("Invalid empty API-set string");return;}
        if(offset%2||length%2||length>1024)invalid("Invalid API-set string length");
        range(offset,length);
        for(unsigned i=0;i<length;i+=2){uint16_t c=u16(uint64_t(found)+offset+i);
            if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'))invalid("Invalid API-set name");}
    };
    uint32_t previousHash=0;
    std::vector<bool> indices(count);
    for(unsigned i=0;i<count;++i) {
        uint64_t hash=uint64_t(found)+hashes+i*8;
        uint32_t value=u32(hash),index=u32(hash+4);
        if((i&&value<previousHash)||index>=count||indices[index])invalid("Invalid API-set hash table");
        indices[index]=true;previousHash=value;
        uint64_t entry=uint64_t(found)+entries+i*24;
        uint32_t length=u32(entry+8),hashed=u32(entry+12),values=u32(entry+16),valueCount=u32(entry+20);
        string(u32(entry+4),length,false);
        if(!hashed||hashed%2||hashed>length||valueCount>32)invalid("Invalid API-set entry");
        if(valueCount){if(values%4)invalid("Unaligned API-set values");range(values,uint64_t(valueCount)*20);}
        for(unsigned j=0;j<valueCount;++j) {
            uint64_t valueEntry=uint64_t(found)+values+j*20;
            string(u32(valueEntry+4),u32(valueEntry+8),true);
            string(u32(valueEntry+12),u32(valueEntry+16),true);
        }
    }
    return {bytes_.begin()+found,bytes_.begin()+found+size};
}
bool PEImage::executable(uint32_t rva) const {
    for (const auto &section : sections_)
        if ((section.flags & 0x20000000) && rva >= section.rva && rva - section.rva < section.size) return true;
    return false;
}
uint16_t PEImage::u16(uint64_t rva) const { if (!mapped(rva, 2)) invalid("Unmapped PE word"); return uint16_t(integer(bytes_, rva, 2)); }
uint32_t PEImage::u32(uint64_t rva) const { if (!mapped(rva, 4)) invalid("Unmapped PE dword"); return uint32_t(integer(bytes_, rva, 4)); }
uint64_t PEImage::u64(uint64_t rva) const { if (!mapped(rva, 8)) invalid("Unmapped PE pointer"); return integer(bytes_, rva, 8); }
void PEImage::set64(uint64_t rva, uint64_t value) {
    if (!mapped(rva, 8)) invalid("Unmapped PE relocation or import slot");
    for (unsigned i = 0; i < 8; ++i) bytes_[rva + i] = uint8_t(value >> (8 * i));
}
std::string PEImage::stringAt(uint32_t rva) const {
    std::string result;
    for (uint64_t i = rva; i < uint64_t(rva) + 4096; ++i) {
        if (!mapped(i, 1)) invalid("Unmapped PE string");
        if (!bytes_[i]) return result;
        result.push_back(bytes_[i]);
    }
    invalid("Unterminated PE string");
}

void PEImage::prepare(uint64_t loadBase, const Resolver &resolve) {
    if (prepared_) invalid("PE image already prepared");
    // Poison on any failure too: never retry a partially modified image.
    prepared_ = true;
    if (!inside(loadBase, size(), UINT64_MAX)) invalid("PE load address overflows");
    if (directories_[13].size || directories_[14].size) invalid("Delay imports and managed PE images are not supported yet");
    const auto relocation = directories_[5];
    const uint64_t delta = loadBase - preferredBase_;
    if (delta && !relocation.size) invalid("PE image has no relocation table for this load address");
    for (uint64_t at = relocation.rva, end = at + relocation.size; at < end;) {
        if (end - at < 8) invalid("Truncated PE relocation block");
        uint32_t page = u32(at), block = u32(at + 4);
        if (block < 8 || block % 2 || block > end - at) invalid("Invalid PE relocation block");
        for (uint64_t item = at + 8; item < at + block; item += 2) {
            uint16_t fixup = u16(item), type = fixup >> 12;
            if (!type) continue;
            if (type != 10) invalid("Unsupported PE relocation type");
            uint64_t target = uint64_t(page) + (fixup & 0xfff);
            set64(target, u64(target) + delta);
        }
        at += block;
    }
    const auto imports = directories_[1];
    if (!imports.size) return;
    if (imports.size / 20 > 1024) invalid("Too many PE imports");
    for (uint64_t at = imports.rva, end = at + imports.size; at + 20 <= end; at += 20) {
        uint32_t names = u32(at), stamp = u32(at + 4), chain = u32(at + 8), library = u32(at + 12), slots = u32(at + 16);
        if (!(names | stamp | chain | library | slots)) return;
        if (!library || !slots) invalid("Invalid PE import descriptor");
        std::string module = stringAt(library);
        if (module.empty() || module.find_first_of("/\\:") != std::string::npos) invalid("Invalid PE import module name");
        if (!names) names = slots;
        bool terminated = false;
        for (uint64_t index = 0; index < 65536; ++index) {
            uint64_t token = u64(uint64_t(names) + index * 8);
            if (!token) { terminated = true; break; }
            uint16_t ordinal = 0;
            std::string symbol;
            if (token & (uint64_t(1) << 63)) {
                if (token & 0x7fffffffffff0000ULL) invalid("Invalid PE import ordinal");
                ordinal = token & 0xffff;
            } else {
                if (token > UINT32_MAX - 2) invalid("Invalid PE import name RVA");
                (void)u16(token);
                symbol = stringAt(uint32_t(token + 2));
                if (symbol.empty()) invalid("Empty PE import name");
            }
            uint64_t address = resolve ? resolve(module, symbol, ordinal) : 0;
            if (!address) invalid("Unresolved PE import");
            set64(uint64_t(slots) + index * 8, address);
        }
        if (!terminated) invalid("Unterminated PE import table");
    }
    invalid("Unterminated PE import descriptors");
}

uint32_t PEImage::exportedRVA(const std::string &name) const {
    auto table = directories_[0];
    if (table.size < 40) invalid("PE image has no export table");
    uint32_t functions = u32(table.rva + 20), names = u32(table.rva + 24);
    uint32_t addresses = u32(table.rva + 28), strings = u32(table.rva + 32), ordinals = u32(table.rva + 36);
    if (functions > 65536 || names > 65536) invalid("PE export table exceeds limits");
    for (uint64_t i = 0; i < names; ++i) {
        if (stringAt(u32(uint64_t(strings) + i * 4)) != name) continue;
        uint16_t index = u16(uint64_t(ordinals) + i * 2);
        if (index >= functions) invalid("Invalid PE export ordinal");
        uint32_t rva = u32(uint64_t(addresses) + index * 4);
        if (rva >= table.rva && uint64_t(rva) < uint64_t(table.rva) + table.size) invalid("Forwarded PE exports are not supported yet");
        return rva;
    }
    invalid("PE export not found");
}

uint32_t PEImage::exportedFunction(const std::string &name) const {
    uint32_t rva=exportedRVA(name);
    if(!executable(rva))invalid("PE export is not executable");
    return rva;
}
uint32_t PEImage::exportedWritableData(const std::string &name,size_t bytes) const {
    uint32_t rva=exportedRVA(name);
    if(!bytes||!mapped(rva,bytes)||executable(rva))invalid("PE data export is not writable data");
    for(const auto &section:sections_)
        if((section.flags&0x80000000u)&&rva>=section.rva&&uint64_t(rva)+bytes<=uint64_t(section.rva)+section.size)return rva;
    invalid("PE data export is not writable data");
}
uint32_t PEImage::uniqueWritablePointer(uint64_t value) const {
    uint32_t result=0;unsigned matches=0;
    for(const auto &section:sections_) {
        if(!(section.flags&0x80000000u)||(section.flags&0x20000000u))continue;
        for(uint64_t at=(uint64_t(section.rva)+7)&~7ull;at+8<=uint64_t(section.rva)+section.size;at+=8)
            if(u64(at)==value){result=uint32_t(at);if(++matches>1)invalid("Ambiguous PE writable pointer");}
    }
    if(matches!=1)invalid("Missing PE writable pointer");return result;
}

std::vector<PEImage::Export> PEImage::exports() const {
    std::vector<Export> result;
    auto table = directories_[0];
    if (!table.size) return result;
    if (table.size < 40) invalid("Truncated export table");
    uint32_t functions = u32(table.rva+20), names = u32(table.rva+24);
    if (functions > 65536 || names > 65536) invalid("Too many PE exports");
    uint32_t addresses=u32(table.rva+28), strings=u32(table.rva+32), ordinals=u32(table.rva+36);
    for (uint64_t i=0;i<names;++i) {
        std::string name = stringAt(u32(uint64_t(strings)+4*i));
        uint16_t index = u16(uint64_t(ordinals)+2*i);
        if (index >= functions) invalid("Invalid export ordinal");
        uint32_t rva=u32(uint64_t(addresses)+4*index);
        if (executable(rva) && !(rva >= table.rva && uint64_t(rva) < uint64_t(table.rva)+table.size)) result.push_back({std::move(name),rva});
    }
    return result;
}

std::vector<uint32_t> PEImage::pageProtections(uint64_t page) const {
    if(page<4096||page>65536||(page&(page-1)))invalid("Invalid guest page size");
    std::vector<uint32_t> flags((size()+page-1)/page),result(flags.size());
    for(uint64_t i=0;i<(headers_+page-1)/page;++i)flags[i]|=1;
    for(const auto &section:sections_) {
        uint32_t value=((section.flags&0x40000000)?1:0)|((section.flags&0x80000000)?2:0)|((section.flags&0x20000000)?4:0);
        for(uint64_t i=section.rva/page;i<(uint64_t(section.rva)+section.size+page-1)/page;++i)flags[i]|=value;
    }
    for(size_t i=0;i<flags.size();++i) {
        auto value=flags[i];
        result[i]=(value&4)?((value&2)?0x80:((value&1)?0x20:0x10)):((value&2)?8:((value&1)?2:1));
    }
    return result;
}

std::array<uint8_t,64> PEImage::imageInformation(uint64_t base) const {
    if(base>UINT64_MAX-size())invalid("Image information address overflow");
    std::array<uint8_t,64> info{};
    const uint32_t pe=u32(60),optional=pe+24;
    auto set=[&](size_t offset,auto value){std::memcpy(info.data()+offset,&value,sizeof(value));};
    set(0,entry_?base+entry_:uint64_t(0));set(16,u64(optional+72));set(24,u64(optional+80));
    set(32,uint32_t(u16(optional+68)));set(36,u16(optional+50));set(38,u16(optional+48));
    set(40,u16(optional+40));set(42,u16(optional+42));set(44,u16(pe+22));
    set(46,u16(optional+70));set(48,machine_);
    for(const auto &section:sections_)if(section.flags&0x20)info[50]=1;
    info[51]=(base!=preferredBase_?4:0)|(base<0x100000000ULL?16:0);
    set(56,fileSize_);set(60,u32(optional+64));return info;
}

PEImage::TLS PEImage::tls(uint64_t base) const {
    TLS result;
    const auto directory=directories_[9];
    if (!directory.size) return result;
    if (!prepared_) invalid("TLS image is not prepared");
    if (directory.size < 40) invalid("Truncated TLS directory");
    auto relative = [&](uint64_t va, uint64_t size) -> uint32_t {
        if (va < base || va-base > UINT32_MAX || !mapped(va-base,size)) invalid("Invalid TLS address");
        return uint32_t(va-base);
    };
    uint64_t first=u64(directory.rva), last=u64(directory.rva+8), index=u64(directory.rva+16), callbacks=u64(directory.rva+24);
    if (last < first || last-first > 1024*1024) invalid("Invalid TLS template size");
    result.zeroFill=u32(directory.rva+32);
    if (result.zeroFill > 1024*1024 || last-first+result.zeroFill > 1024*1024) invalid("TLS allocation too large");
    result.indexRVA=relative(index,4);
    bool writableIndex=false;
    for (const auto &section:sections_)
        if ((section.flags & 0x80000000u) && result.indexRVA >= section.rva &&
            uint64_t(result.indexRVA)+4 <= uint64_t(section.rva)+section.size) writableIndex=true;
    if (!writableIndex) invalid("TLS index is not writable");
    if (last>first) { uint32_t at=relative(first,last-first); result.data.assign(bytes_.begin()+at,bytes_.begin()+at+(last-first)); }
    if (callbacks) {
        uint64_t at=relative(callbacks,8);
        for (unsigned i=0;i<128;++i) {
            uint64_t callback=u64(at+8*i);
            if (!callback) return result;
            uint32_t rva=relative(callback,1);
            if (!executable(rva)) invalid("TLS callback is not executable");
            result.callbacks.push_back(rva);
        }
        invalid("Unterminated TLS callbacks");
    }
    return result;
}
}
