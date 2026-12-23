#include "emitter.h"
#include <fstream>
#include <algorithm>

namespace wlang {

static uint32_t signExtend32(uint32_t v, int bits) {
    uint32_t mask = 1u << (bits - 1);
    return (v ^ mask) - mask;
}

A64Emitter::A64Emitter() {}

void A64Emitter::startSection(const std::string& name, uint64_t align) {
    McSection64 s;
    s.name = name;
    s.align = align;
    sections_.push_back(s);
    curSec_ = &sections_.back();
    curVA_ = sections_.size() > 1
        ? (int64_t)(sections_.size() - 1) * 0x10000 + 0x40000
        : 0x40000;
}

McSection64& A64Emitter::currentSection() { return *curSec_; }

uint32_t A64Emitter::currentPC() const {
    return (uint32_t)curSec_->bytes.size();
}

uint32_t A64Emitter::defineLabel(const std::string& name) {
    uint32_t off = (uint32_t)curSec_->bytes.size();
    labels_[name] = { (int)(sections_.size() - 1), off };
    return off;
}

uint64_t A64Emitter::getLabelVA(const std::string& name) const {
    auto it = labels_.find(name);
    if (it == labels_.end()) return 0;
    const auto& loc = it->second;
    if (loc.secIdx >= (int)sections_.size()) return 0;
    return sections_[loc.secIdx].va + loc.offset;
}

void A64Emitter::finalizeSections() {
    uint64_t va = 0x40000;
    for (auto& s : sections_) {
        uint64_t pad = (s.align - (va & (s.align - 1))) & (s.align - 1);
        va += pad;
        s.va = va;
        va += s.bytes.size();
    }
}

void A64Emitter::resolveRelocs() {
    for (const auto& r : relocs_) {
        if (r.sectionIdx >= sections_.size()) continue;
        McSection64& sec = sections_[r.sectionIdx];
        uint32_t instOff = r.offset;
        if (instOff + 4 > sec.bytes.size()) continue;

        uint32_t inst = 0;
        for (int i = 0; i < 4; i++)
            inst |= ((uint32_t)sec.bytes[instOff + i]) << (i * 8);

        uint64_t tgtVA = getLabelVA(r.target);
        uint64_t curVA = sec.va + instOff;
        int64_t delta = (int64_t)tgtVA - (int64_t)curVA + r.addend;

        switch (r.kind) {
        case R_AARCH64_CALL26:
        case R_AARCH64_JUMP26: {
            int64_t imm = delta >> 2;
            uint32_t imm26 = (uint32_t)(imm & 0x3FFFFFF);
            inst = (inst & ~0x03FFFFFFu) | imm26;
            break;
        }
        case R_AARCH64_ADR_GOT_PAGE: {
            int64_t page_target = (int64_t)(tgtVA & ~0xFFF);
            int64_t page_cur = (int64_t)(curVA & ~0xFFF);
            int64_t diff = page_target - page_cur;
            diff >>= 12;
            uint32_t immLo = (uint32_t)(diff & 0x3);
            uint32_t immHi = (uint32_t)((diff >> 2) & 0x7FFFF);
            inst = (inst & ~(0x3u << 29 | 0x7FFFFu << 5)) |
                   (immLo << 29) | (immHi << 5);
            break;
        }
        case R_AARCH64_LD64_GOT_LO12_NC: {
            int64_t lo12 = (int64_t)tgtVA & 0xFFF;
            inst = (inst & ~(0xFFFu << 10)) | ((uint32_t)lo12 << 10);
            break;
        }
        case R_AARCH64_ABS64: {
            uint64_t absVal = (uint64_t)delta;
            for (int i = 0; i < 8; i++) sec.bytes[instOff + i] = (uint8_t)(absVal >> (i * 8));
            continue;
        }
        }
        for (int i = 0; i < 4; i++)
            sec.bytes[instOff + i] = (uint8_t)(inst >> (i * 8));
    }
}

void A64Emitter::addReloc(const std::string& target, uint8_t kind, int64_t addend) {
    McReloc64 r;
    r.sectionIdx = (uint32_t)(sections_.size() - 1);
    r.offset = (uint32_t)curSec_->bytes.size();
    r.target = target;
    r.addend = addend;
    r.kind = kind;
    relocs_.push_back(r);
}

void A64Emitter::put32(uint32_t w) {
    for (int i = 0; i < 4; i++) curSec_->bytes.push_back((uint8_t)(w >> (i * 8)));
}
void A64Emitter::put64(uint64_t q) {
    for (int i = 0; i < 8; i++) curSec_->bytes.push_back((uint8_t)(q >> (i * 8)));
}
void A64Emitter::putBytes(const std::vector<uint8_t>& bs) {
    curSec_->bytes.insert(curSec_->bytes.end(), bs.begin(), bs.end());
}
void A64Emitter::padNops(int n) { for (int i = 0; i < n; i++) put32(0xD503201Fu); }
void A64Emitter::emitBytes(const std::string& s) {
    curSec_->bytes.insert(curSec_->bytes.end(), s.begin(), s.end());
}

void A64Emitter::emitComment(const std::string&) {}

void A64Emitter::emitNop()  { put32(0xD503201Fu); }
void A64Emitter::emitRet()  { put32(0xD65F03C0u); }

void A64Emitter::emitMovReg(int xd, int xn) {
    if (xd == xn) return;
    put32(0xAA0003E0u | ((xn & 0x1Fu) << 16) | (xd & 0x1Fu));
}

void A64Emitter::emitMovImm(int xd, uint64_t imm) {
    if (imm == 0) {
        put32(0xD2800000u | (xd & 0x1Fu));
        return;
    }
    bool allOnes = (imm == 0xFFFFFFFFFFFFFFFFULL);
    if (allOnes) {
        put32(0x92800000u | (xd & 0x1Fu));
        return;
    }
    uint64_t mask = imm;
    bool isPositive = false, isNegative = false;
    if ((mask & (1ULL << 63)) == 0) isPositive = true;
    else isNegative = true;

    bool ok = true;
    int hw = 0;
    if (isPositive) {
        uint64_t test = imm;
        int hw0 = -1;
        for (int h = 0; h < 4; h++) {
            uint64_t slice = (test >> (h * 16)) & 0xFFFF;
            if (slice != 0) {
                if (hw0 >= 0) { ok = false; break; }
                hw0 = h;
            }
        }
        if (ok) {
            put32(0xD2800000u | ((hw0 & 0x3) << 21) | ((imm >> (hw0 * 16)) & 0xFFFFu) << 5 | (xd & 0x1Fu));
            return;
        }
    }
    put32(0xD2800000u | (xd & 0x1Fu));
    put32(0xF2A00000u | (((imm >> 16) & 0xFFFFu) << 5) | (xd & 0x1Fu));
    put32(0xF2C00000u | (((imm >> 32) & 0xFFFFu) << 5) | (xd & 0x1Fu));
    put32(0xF2E00000u | (((imm >> 48) & 0xFFFFu) << 5) | (xd & 0x1Fu));
}

void A64Emitter::emitAddImm(int xd, int xn, int64_t imm) {
    uint64_t absImm = (imm < 0) ? (uint64_t)(-imm) : (uint64_t)imm;
    bool useSub = (imm < 0);

    if (absImm <= 0xFFF) {
        uint32_t base = useSub ? 0xD1000000u : 0x91000000u;
        put32(base | ((absImm & 0xFFFu) << 10) | ((xn & 0x1Fu) << 5) | (xd & 0x1Fu));
        return;
    }
    if ((absImm & 0xFFF) == 0 && (absImm >> 12) <= 0xFFF) {
        uint32_t base = useSub ? 0xD1400000u : 0x91400000u;
        put32(base | (((absImm >> 12) & 0xFFFu) << 10) | ((xn & 0x1Fu) << 5) | (xd & 0x1Fu));
        return;
    }
    emitMovImm(X16, absImm);
    if (useSub) put32(0xCB000000u | ((xn & 0x1Fu) << 16) | ((X16 & 0x1Fu) << 5) | (xd & 0x1Fu));
    else        put32(0x8B000000u | ((xn & 0x1Fu) << 16) | ((X16 & 0x1Fu) << 5) | (xd & 0x1Fu));
}

void A64Emitter::emitSubImm(int xd, int xn, int64_t imm) {
    emitAddImm(xd, xn, -imm);
}

void A64Emitter::emitAddReg(int xd, int xn, int xm) {
    put32(0x8B000000u | ((xn & 0x1Fu) << 16) | ((xm & 0x1Fu) << 5) | (xd & 0x1Fu));
}
void A64Emitter::emitSubReg(int xd, int xn, int xm) {
    put32(0xCB000000u | ((xn & 0x1Fu) << 16) | ((xm & 0x1Fu) << 5) | (xd & 0x1Fu));
}
void A64Emitter::emitMulReg(int xd, int xn, int xm) {
    put32(0x9B000000u | ((xn & 0x1Fu) << 16) | ((xm & 0x1Fu) << 5) | (xd & 0x1Fu));
}

void A64Emitter::emitLdurReg(int xd, int xn, int32_t imm12) {
    if (imm12 >= -256 && imm12 <= 255) {
        int off = (imm12 < 0) ? (-imm12) : imm12;
        uint32_t imm9 = (uint32_t)(off & 0x1FF);
        uint32_t sign = (imm12 < 0) ? 0 : 1;
        put32(0xF8400000u | (sign << 23) | (imm9 << 12) | ((xn & 0x1Fu) << 5) | (xd & 0x1Fu));
        return;
    }
    emitMovImm(X16, (uint64_t)std::abs((int64_t)imm12));
    if (imm12 < 0) put32(0xCB000000u | ((xn & 0x1Fu) << 16) | ((X16 & 0x1Fu) << 5) | X16);
    else           put32(0x8B000000u | ((xn & 0x1Fu) << 16) | ((X16 & 0x1Fu) << 5) | X16);
    put32(0xF8400000u | ((X16 & 0x1Fu) << 5) | (xd & 0x1Fu));
}

void A64Emitter::emitSturReg(int xd, int xn, int32_t imm12) {
    if (imm12 >= -256 && imm12 <= 255) {
        int off = (imm12 < 0) ? (-imm12) : imm12;
        uint32_t imm9 = (uint32_t)(off & 0x1FF);
        uint32_t sign = (imm12 < 0) ? 0 : 1;
        put32(0xF8000000u | (sign << 23) | (imm9 << 12) | ((xn & 0x1Fu) << 5) | (xd & 0x1Fu));
        return;
    }
    emitMovImm(X16, (uint64_t)std::abs((int64_t)imm12));
    if (imm12 < 0) put32(0xCB000000u | ((xn & 0x1Fu) << 16) | ((X16 & 0x1Fu) << 5) | X16);
    else           put32(0x8B000000u | ((xn & 0x1Fu) << 16) | ((X16 & 0x1Fu) << 5) | X16);
    put32(0xF8000000u | ((X16 & 0x1Fu) << 5) | (xd & 0x1Fu));
}

void A64Emitter::emitLdrReg(int xd, int xn, int32_t imm12) { emitLdurReg(xd, xn, imm12); }
void A64Emitter::emitStrReg(int xd, int xn, int32_t imm12) { emitSturReg(xd, xn, imm12); }

void A64Emitter::emitCmpReg(int xn, int xm) {
    put32(0xEB000000u | ((xn & 0x1Fu) << 16) | ((xm & 0x1Fu) << 5) | XZR);
}
void A64Emitter::emitCmpImm(int xn, int64_t imm) {
    if (imm >= 0 && imm <= 0xFFF) {
        put32(0xF1000000u | ((imm & 0xFFFu) << 10) | ((xn & 0x1Fu) << 5) | XZR);
        return;
    }
    emitMovImm(X16, (uint64_t)imm);
    put32(0xEB000000u | ((xn & 0x1Fu) << 16) | ((X16 & 0x1Fu) << 5) | XZR);
}

void A64Emitter::emitB(const std::string& label)  { addReloc(label, R_AARCH64_JUMP26); put32(0x14000000u); }
void A64Emitter::emitBl(const std::string& label) { addReloc(label, R_AARCH64_CALL26); put32(0x94000000u); }
void A64Emitter::emitBeq(const std::string& label){ addReloc(label, R_AARCH64_JUMP26); put32(0x54000000u); }
void A64Emitter::emitBne(const std::string& label){ addReloc(label, R_AARCH64_JUMP26); put32(0x54000001u); }
void A64Emitter::emitBlt(const std::string& label){ addReloc(label, R_AARCH64_JUMP26); put32(0x54000002u); }
void A64Emitter::emitBge(const std::string& label){ addReloc(label, R_AARCH64_JUMP26); put32(0x54000042u); }
void A64Emitter::emitBle(const std::string& label){ addReloc(label, R_AARCH64_JUMP26); put32(0x54000063u); }
void A64Emitter::emitBgt(const std::string& label){ addReloc(label, R_AARCH64_JUMP26); put32(0x54000077u); }

static void write64(std::ofstream& f, uint64_t v) {
    f.write(reinterpret_cast<const char*>(&v), 8);
}
static void write32(std::ofstream& f, uint32_t v) {
    f.write(reinterpret_cast<const char*>(&v), 4);
}
static void write16(std::ofstream& f, uint16_t v) {
    f.write(reinterpret_cast<const char*>(&v), 2);
}

bool writeELF64(const std::string& outPath, const A64Emitter& emitter, std::string& errOut) {
    std::ofstream f(outPath, std::ios::binary);
    if (!f) { errOut = "cannot open output file"; return false; }

    const auto& secs = emitter.sections();
    uint64_t textVA = 0x400750;
    uint64_t dataVA = 0x401000;

    std::vector<uint64_t> secOffsets(secs.size());
    uint64_t hdrSize = 64;
    uint64_t phdrSize = 56;
    uint64_t shdrSize = 64;
    uint64_t shstrSize = 0;

    std::vector<std::string> shNames;
    for (const auto& s : secs) shNames.push_back(s.name);
    shNames.push_back("");
    shNames.push_back(".shstrtab");

    std::vector<uint8_t> shstrtab;
    for (const auto& n : shNames) {
        for (char c : n) shstrtab.push_back((uint8_t)c);
        shstrtab.push_back(0);
    }

    uint64_t cur = hdrSize + phdrSize * 2;
    uint64_t secFileOff = cur;
    for (size_t i = 0; i < secs.size(); i++) {
        secOffsets[i] = cur;
        cur += secs[i].bytes.size();
        uint64_t pad = (cur % 16);
        if (pad) cur += 16 - pad;
    }

    uint64_t shstrOff = cur;
    uint64_t shstrRawOff = shstrOff;
    cur += shstrtab.size();

    uint64_t shdrOff = cur;

    f.write("\x7f""ELF", 4);
    f.write("\x02", 1);
    f.write("\x01", 1);
    f.write("\x01", 1);
    f.write("\x00", 1);
    f.write("\x00", 8);
    write16(f, 2);
    write16(f, 183);
    write32(f, 1);
    write64(f, textVA);
    write64(f, phdrSize);
    write64(f, shdrOff);
    write32(f, 0);
    write16(f, hdrSize);
    write16(f, phdrSize);
    write16(f, 2);
    write16(f, shdrSize);
    write16(f, 3 + (int)secs.size());
    write16(f, 3 + (int)secs.size() - 1);

    uint64_t totalTextSize = secs[0].bytes.size();
    uint64_t textFileOff = secOffsets[0];
    for (size_t i = 1; i < secs.size(); i++) {
        uint64_t start = secOffsets[i];
        if (start > secOffsets[0] && (start - secOffsets[0]) > totalTextSize) break;
        totalTextSize = start - secOffsets[0] + secs[i].bytes.size();
    }

    write32(f, 1);
    write32(f, 5);
    write64(f, textVA);
    write64(f, textVA);
    write64(f, textFileOff);
    write64(f, totalTextSize);
    write64(f, totalTextSize);
    write64(f, 0x10000);

    write32(f, 1);
    write32(f, 6);
    write64(f, dataVA);
    write64(f, dataVA);
    write64(f, secFileOff + totalTextSize);
    uint64_t dataSize = 0;
    for (size_t i = 1; i < secs.size(); i++) dataSize += secs[i].bytes.size();
    write64(f, dataSize);
    write64(f, dataSize);
    write64(f, 0x10000);

    f.seekp((std::streamoff)secOffsets[0]);
    f.write(reinterpret_cast<const char*>(secs[0].bytes.data()), secs[0].bytes.size());
    for (size_t i = 1; i < secs.size(); i++) {
        f.seekp((std::streamoff)secOffsets[i]);
        f.write(reinterpret_cast<const char*>(secs[i].bytes.data()), secs[i].bytes.size());
    }

    f.seekp((std::streamoff)shstrRawOff);
    f.write(reinterpret_cast<const char*>(shstrtab.data()), shstrtab.size());

    f.seekp((std::streamoff)shdrOff);
    for (size_t i = 0; i < shNames.size(); i++) {
        uint32_t nameOff = 0;
        uint32_t pos = 0;
        for (size_t j = 0; j < i; j++) pos += (uint32_t)(shNames[j].size() + 1);
        nameOff = pos;

        uint32_t type = 0;
        uint64_t flags = 0;
        uint64_t addr = 0;
        uint64_t offset = 0;
        uint64_t size = 0;
        uint32_t link = 0;
        uint32_t info = 0;
        uint64_t addralign = 0;
        uint64_t entsize = 0;

        if (i == 0) {
            type = 0;
        } else if (i < secs.size() + 1) {
            size_t secIdx = i - 1;
            offset = secOffsets[secIdx];
            size = secs[secIdx].bytes.size();
            addralign = secs[secIdx].align;
            if (secIdx == 0) { type = 1; flags = 6; addr = textVA; }
            else { type = 1; flags = 3; addr = dataVA; dataVA += (size + 0xFFF) & ~0xFFFULL; }
        } else {
            offset = shstrRawOff;
            size = shstrtab.size();
            addralign = 1;
            type = 3;
        }

        write32(f, nameOff);
        write32(f, type);
        write64(f, flags);
        write64(f, addr);
        write64(f, offset);
        write64(f, size);
        write32(f, link);
        write32(f, info);
        write64(f, addralign);
        write64(f, entsize);
    }

    return true;
}

} // namespace wlang