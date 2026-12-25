#include "machine_code.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>

namespace wlang {

McEmitter::McEmitter() {
    sections_.push_back({".text", {}, 0, 0});
    curSec_ = &sections_.back();
}

void McEmitter::startSection(const std::string& name) {
    for (auto& s : sections_) if (s.name == name) { curSec_ = &s; return; }
    sections_.push_back({name, {}, 0, 0});
    curSec_ = &sections_.back();
}

McSection& McEmitter::currentSection() { return *curSec_; }

void McEmitter::setExtern(const std::string& name, const std::string& dll) {
    externs_[name] = 0;
    if (!dll.empty()) externDlls_[name] = dll;
}

bool McEmitter::isExtern(const std::string& name) const {
    return externs_.count(name) > 0;
}

std::string McEmitter::externDll(const std::string& name) const {
    auto it = externDlls_.find(name);
    if (it != externDlls_.end()) return it->second;
    return "";
}

uint32_t McEmitter::currentPC() const {
    return curSec_ ? (uint32_t)curSec_->bytes.size() : 0;
}

uint32_t McEmitter::defineLabel(const std::string& name) {
    if (!curSec_) return 0;
    int secIdx = (int)(curSec_ - sections_.data());
    uint32_t off = currentPC();
    labels_[name] = {secIdx, off};
    if (asmDebug_) asmListing_ += name + ":\n";
    return 0;
}

uint32_t McEmitter::getLabelVA(const std::string& name) const {
    auto it = labels_.find(name);
    if (it != labels_.end()) {
        int idx = it->second.secIdx;
        if (idx >= 0 && idx < (int)sections_.size()) {
            return sections_[idx].va + it->second.offset;
        }
    }
    auto it2 = externs_.find(name);
    if (it2 != externs_.end()) return it2->second;
    return 0;
}

void McEmitter::finalizeSections() {
    uint32_t curVA = 0x1000;
    uint32_t curRaw = 0;
    for (auto& sec : sections_) {
        if (sec.bytes.empty()) continue;
        sec.va = curVA;
        curVA += (uint32_t)((sec.bytes.size() + 0xfff) & ~0xfff);
        sec.raw_off = curRaw;
        curRaw += (uint32_t)((sec.bytes.size() + 0x1ff) & ~0x1ff);
    }
}

void McEmitter::resolveRelocs() {
    for (auto& r : relocs_) {
        if (r.sectionIdx >= sections_.size()) continue;
        McSection& sec = sections_[r.sectionIdx];
        if (r.offset + 4 > sec.bytes.size()) continue;
        uint32_t targetVA = 0;
        bool found = false;
        switch ((McRelocKind)r.kind) {
            case R_X86_64_PC32:
                targetVA = getLabelVA(r.target);
                if (targetVA == 0 && externs_.count(r.target)) {
                    for (auto& imp : imports_) {
                        if (imp.name == r.target) { targetVA = imp.iatSlotVa; break; }
                    }
                }
                found = (targetVA != 0 || labels_.count(r.target) || externs_.count(r.target));
                break;
            case R_X86_64_32:
                targetVA = getLabelVA(r.target);
                found = (targetVA != 0);
                break;
            case R_X86_64_IAT: {
                for (auto& imp : imports_) {
                    if (imp.name == r.target) { targetVA = imp.iatSlotVa; found = true; break; }
                }
                break;
            }
        }
        if (!found) continue;
        if ((McRelocKind)r.kind == R_X86_64_PC32) {
            uint32_t instrVA = sec.va + r.offset;
            int64_t delta = (int64_t)targetVA - (int64_t)(instrVA + 4);
            uint32_t val = (uint32_t)delta + r.addend;
            if (r.target.rfind(".Lstr", 0) == 0 || r.target.rfind(".Lfmt", 0) == 0 || r.target.rfind(".Largv", 0) == 0) {
                fprintf(stderr, "[RELOC] PC32 '%s' instrVA=0x%X targetVA=0x%X delta=0x%X\n", r.target.c_str(), instrVA, targetVA, (uint32_t)delta);
            }
            if (r.target.find("w_plat") == std::string::npos && r.target.find("Create") == std::string::npos && r.target.find("Set") == std::string::npos && r.target.find("Wait") == std::string::npos && r.target.find("Leave") == std::string::npos && r.target.find("Enter") == std::string::npos && r.target.find("Initialize") == std::string::npos && r.target.find("Exit") == std::string::npos && r.target.find("Get") == std::string::npos && r.target.find("Write") == std::string::npos && r.target.rfind(".Lstr", 0) != 0 && r.target.rfind(".Lfmt", 0) != 0 && r.target.rfind(".Largv", 0) != 0) {
                fprintf(stderr, "[RELOC-OTHER] PC32 '%s' instrVA=0x%X targetVA=0x%X delta=0x%X\n", r.target.c_str(), instrVA, targetVA, (uint32_t)delta);
            }
            for (int i = 0; i < 4; i++) sec.bytes[r.offset + i] = (uint8_t)((val >> (i*8)) & 0xff);
        } else if ((McRelocKind)r.kind == R_X86_64_32) {
            uint32_t val = targetVA + (uint32_t)r.addend;
            for (int i = 0; i < 4; i++) sec.bytes[r.offset + i] = (uint8_t)((val >> (i*8)) & 0xff);
        } else if ((McRelocKind)r.kind == R_X86_64_IAT) {
            uint32_t instrVA = sec.va + r.offset;
            int64_t delta = (int64_t)targetVA - (int64_t)(instrVA + 4);
            uint32_t val = (uint32_t)delta;
            fprintf(stderr, "[RELOC] IAT '%s' instrVA=0x%X targetVA=0x%X delta=0x%X\n", r.target.c_str(), instrVA, targetVA, (uint32_t)delta);
            for (int i = 0; i < 4; i++) sec.bytes[r.offset + i] = (uint8_t)((val >> (i*8)) & 0xff);
        }
    }
}

void McEmitter::addReloc(const std::string& target, McRelocKind kind, int32_t addend) {
    McReloc r;
    r.sectionIdx = (uint32_t)(curSec_ - sections_.data());
    r.offset = currentPC();
    r.target = target;
    r.addend = addend;
    r.kind = (uint8_t)kind;
    relocs_.push_back(r);
}

void McEmitter::addImport(const std::string& name, const std::string& dll) {
    std::string eff = dll.empty() ? "kernel32.dll" : dll;
    for (auto& imp : imports_) {
        if (imp.name == name) {
            if (eff != "kernel32.dll") imp.dll = eff;
            return;
        }
    }
    ImportFunc f;
    f.name = name;
    f.dll = eff;
    imports_.push_back(f);
}

static const char* kRegNames[] = {
    "rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi",
    "r8","r9","r10","r11","r12","r13","r14","r15",
    "eax","ecx","edx","ebx","esp","ebp","esi","edi",
    "al","cl","dl","bl","ah","ch","dh","bh",
};

static const char* kReg8Names[] = {
    "al","cl","dl","bl","spl","bpl","sil","dil",
    "r8b","r9b","r10b","r11b","r12b","r13b","r14b","r15b",
};

static const char* reg8Name(int r) {
    if (r >= 0 && r < 16) return kReg8Names[r];
    return "?";
}

int McEmitter::regNum(const std::string& name) {
    for (int i = 0; i < 32; i++) {
        if (name == kRegNames[i]) {
            if (i < 16) return i;
            return i - 8;
        }
    }
    return -1;
}

uint8_t McEmitter::modrm(int mod, int reg, int rm) {
    return (uint8_t)((mod << 6) | ((reg & 7) << 3) | (rm & 7));
}

uint8_t McEmitter::sib(int scale, int index, int base) {
    return (uint8_t)((scale << 6) | ((index & 7) << 3) | (base & 7));
}

bool McEmitter::isExtReg(int r) { return r >= 8; }

void McEmitter::put8(uint8_t b) { curSec_->bytes.push_back(b); }
void McEmitter::put16(uint16_t w) { put8(w & 0xff); put8((w>>8)&0xff); }
void McEmitter::put32(uint32_t d) { for(int i=0;i<4;i++) put8((d>>(i*8))&0xff); }
void McEmitter::put64(uint64_t q) { for(int i=0;i<8;i++) put8((q>>(i*8))&0xff); }

void McEmitter::putBytes(const std::vector<uint8_t>& bs) {
    curSec_->bytes.insert(curSec_->bytes.end(), bs.begin(), bs.end());
}

void McEmitter::padNops(int n) { for (int i = 0; i < n; i++) put8(0x90); }

void McEmitter::emitComment(const std::string& s) {
    if (asmDebug_) asmListing_ += "    # " + s + "\n";
}

void McEmitter::emitPush(int reg) {
    if (asmDebug_) asmListing_ += "    push " + std::string(kRegNames[reg]) + "\n";
    if (reg < 8) put8(0x50 + reg);
    else { put8(0x41); put8(0x50 + (reg & 7)); }
}

void McEmitter::emitPop(int reg) {
    if (asmDebug_) asmListing_ += "    pop " + std::string(kRegNames[reg]) + "\n";
    if (reg < 8) put8(0x58 + reg);
    else { put8(0x41); put8(0x58 + (reg & 7)); }
}

void McEmitter::emitRet() {
    if (asmDebug_) asmListing_ += "    ret\n";
    put8(0xc3);
}

void McEmitter::emitNop() {
    if (asmDebug_) asmListing_ += "    nop\n";
    put8(0x90);
}

void McEmitter::emitCqo() {
    if (asmDebug_) asmListing_ += "    cqo\n";
    put8(0x48); put8(0x99);
}

void McEmitter::emitSyscall() {
    if (asmDebug_) asmListing_ += "    syscall\n";
    put8(0x0f); put8(0x05);
}

void McEmitter::emitXorEaxEax() {
    if (asmDebug_) asmListing_ += "    xor eax, eax\n";
    put8(0x31); put8(0xc0);
}

void McEmitter::emitXorRegReg(int r1, int r2) {
    if (asmDebug_) asmListing_ += "    xor " + std::string(kRegNames[r1]) + ", " + std::string(kRegNames[r2]) + "\n";
    uint8_t rex = 0;
    bool is64 = r1 < 16;
    if (is64) rex |= 0x48;
    if (isExtReg(r1) && is64) rex |= 0x44;
    if (isExtReg(r2) && is64) rex |= 0x41;
    if (rex) put8(rex);
    put8(0x31);
    put8(modrm(3, r2 & 7, r1 & 7));
}

void McEmitter::emitMovRegImm64(int dstReg, uint64_t imm) {
    if (asmDebug_) {
        std::ostringstream ss; ss << "    mov " << kRegNames[dstReg] << ", 0x" << std::hex << imm << "\n";
        asmListing_ += ss.str();
    }
    uint8_t rex = (dstReg >= 8) ? 0x49 : 0x48;
    put8(rex);
    put8(0xb8 + (dstReg & 7));
    put64(imm);
}

void McEmitter::emitMovEaxImm(int32_t imm) {
    if (asmDebug_) {
        std::ostringstream ss; ss << "    mov eax, 0x" << std::hex << imm << "\n";
        asmListing_ += ss.str();
    }
    put8(0x67); put8(0xb8); put32((uint32_t)imm);
}

void McEmitter::emitMovAlImm(uint8_t imm) {
    if (asmDebug_) {
        std::ostringstream ss; ss << "    mov al, 0x" << std::hex << (int)imm << "\n";
        asmListing_ += ss.str();
    }
    put8(0xb0); put8(imm);
}

void McEmitter::emitMovRegReg(int dstReg, int srcReg) {
    if (asmDebug_)
        asmListing_ += "    mov " + std::string(kRegNames[dstReg]) + ", " + std::string(kRegNames[srcReg]) + "\n";
    bool dst64 = dstReg < 16;
    bool src64 = srcReg < 16;
    if (dst64 && src64) {
        uint8_t rex = 0x48;
        if (isExtReg(srcReg)) rex |= 0x44;
        if (isExtReg(dstReg)) rex |= 0x41;
        put8(rex);
        put8(0x89);
        put8(modrm(3, srcReg & 7, dstReg & 7));
    } else {
        put8(0x89);
        put8(modrm(3, srcReg & 7, dstReg & 7));
    }
}

void McEmitter::emitMovRegReg32(int dstReg, int srcReg) {
    if (asmDebug_)
        asmListing_ += "    mov " + std::string(kRegNames[dstReg + 16]) + ", " + std::string(kRegNames[srcReg + 16]) + "\n";
    put8(0x67);
    put8(0x89);
    put8(modrm(3, srcReg & 7, dstReg & 7));
}

void McEmitter::emitMovRegMem64(int dstReg, int baseReg, int32_t disp) {
    if (asmDebug_) {
        asmListing_ += "    mov " + std::string(kRegNames[dstReg]) + ", [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "]\n";
    }
    uint8_t rex = 0x48;
    if (isExtReg(dstReg)) rex |= 0x44;
    if (isExtReg(baseReg)) rex |= 0x41;
    put8(rex);
    put8(0x8b);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, dstReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitMovRegMem32(int dstReg, int baseReg, int32_t disp) {
    if (asmDebug_) {
        asmListing_ += "    mov " + std::string(kRegNames[dstReg + 16]) + ", [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "]\n";
    }
    put8(0x8b);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, dstReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitMovRegMem16(int dstReg, int baseReg, int32_t disp) {
    if (asmDebug_) {
        asmListing_ += "    mov " + std::string(kRegNames[dstReg + 24]) + ", [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "]\n";
    }
    put8(0x66);
    put8(0x8b);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, dstReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitMovRegMem8(int dstReg, int baseReg, int32_t disp) {
    if (asmDebug_) {
        asmListing_ += "    mov " + std::string(reg8Name(dstReg)) + ", [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "]\n";
    }
    bool needRex = isExtReg(dstReg) || isExtReg(baseReg) || (dstReg >= 4 && dstReg < 8);
    if (needRex) {
        uint8_t rex = 0x40;
        if (isExtReg(dstReg)) rex |= 0x44;
        if (isExtReg(baseReg)) rex |= 0x41;
        put8(rex);
    }
    put8(0x8a);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, dstReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitMovMemReg64(int baseReg, int32_t disp, int srcReg) {
    if (asmDebug_) {
        asmListing_ += "    mov [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "], " + std::string(kRegNames[srcReg]) + "\n";
    }
    uint8_t rex = 0x48;
    if (isExtReg(srcReg)) rex |= 0x44;
    if (isExtReg(baseReg)) rex |= 0x41;
    put8(rex);
    put8(0x89);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, srcReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitMovMemReg32(int baseReg, int32_t disp, int srcReg) {
    if (asmDebug_) {
        asmListing_ += "    mov [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "], " + std::string(kRegNames[srcReg + 16]) + "\n";
    }
    if (isExtReg(srcReg) || isExtReg(baseReg)) {
        uint8_t rex = 0x40;
        if (isExtReg(srcReg)) rex |= 0x44;
        if (isExtReg(baseReg)) rex |= 0x41;
        put8(rex);
    }
    put8(0x89);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, srcReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitMovMemReg16(int baseReg, int32_t disp, int srcReg) {
    if (asmDebug_) {
        asmListing_ += "    mov [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "], " + std::string(kRegNames[srcReg + 16]) + "\n";
    }
    put8(0x66);
    if (isExtReg(srcReg) || isExtReg(baseReg)) {
        uint8_t rex = 0x40;
        if (isExtReg(srcReg)) rex |= 0x44;
        if (isExtReg(baseReg)) rex |= 0x41;
        put8(rex);
    }
    put8(0x89);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, srcReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitMovMemReg8(int baseReg, int32_t disp, int srcReg) {
    if (asmDebug_) {
        asmListing_ += "    mov [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "], " + std::string(reg8Name(srcReg)) + "\n";
    }
    bool needRex = isExtReg(srcReg) || isExtReg(baseReg) || (srcReg >= 4 && srcReg < 8);
    if (needRex) {
        uint8_t rex = 0x40;
        if (isExtReg(srcReg)) rex |= 0x44;
        if (isExtReg(baseReg)) rex |= 0x41;
        put8(rex);
    }
    put8(0x88);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, srcReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitLeaRipRel(int dstReg, const std::string& label) {
    if (asmDebug_)
        asmListing_ += "    lea " + std::string(kRegNames[dstReg]) + ", [rip + " + label + "]\n";
    uint8_t rex = 0x48;
    if (isExtReg(dstReg)) rex |= 0x44;
    put8(rex);
    put8(0x8d);
    put8(modrm(0, dstReg & 7, 5));
    addReloc(label, R_X86_64_PC32);
    put32(0);
}

void McEmitter::emitLeaRegMem(int dstReg, int baseReg, int32_t disp) {
    if (asmDebug_)
        asmListing_ += "    lea " + std::string(kRegNames[dstReg]) + ", [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "]\n";
    uint8_t rex = 0x48;
    if (isExtReg(dstReg)) rex |= 0x44;
    if (isExtReg(baseReg)) rex |= 0x41;
    put8(rex);
    put8(0x8d);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, dstReg & 7, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

static void emitBinOp64(McEmitter& m, int opc89, int grp32, int dst, int src, const char* name) {
    (void)grp32;
    (void)name;
    uint8_t rex = 0x48;
    if (McEmitter::isExtReg(src)) rex |= 0x44;
    if (McEmitter::isExtReg(dst)) rex |= 0x41;
    m.put8(rex);
    m.put8(opc89);
    m.put8(McEmitter::modrm(3, src & 7, dst & 7));
}

void McEmitter::emitAddRegReg64(int dst, int src) {
    if (asmDebug_) asmListing_ += "    add " + std::string(kRegNames[dst]) + ", " + std::string(kRegNames[src]) + "\n";
    emitBinOp64(*this, 0x01, 0, dst, src, "add");
}

void McEmitter::emitSubRegReg64(int dst, int src) {
    if (asmDebug_) asmListing_ += "    sub " + std::string(kRegNames[dst]) + ", " + std::string(kRegNames[src]) + "\n";
    emitBinOp64(*this, 0x29, 5, dst, src, "sub");
}

void McEmitter::emitAndRegReg64(int dst, int src) {
    if (asmDebug_) asmListing_ += "    and " + std::string(kRegNames[dst]) + ", " + std::string(kRegNames[src]) + "\n";
    emitBinOp64(*this, 0x21, 4, dst, src, "and");
}

void McEmitter::emitOrRegReg64(int dst, int src) {
    if (asmDebug_) asmListing_ += "    or " + std::string(kRegNames[dst]) + ", " + std::string(kRegNames[src]) + "\n";
    emitBinOp64(*this, 0x09, 1, dst, src, "or");
}

void McEmitter::emitXorRegReg64(int dst, int src) {
    if (asmDebug_) asmListing_ += "    xor " + std::string(kRegNames[dst]) + ", " + std::string(kRegNames[src]) + "\n";
    emitBinOp64(*this, 0x31, 6, dst, src, "xor");
}

void McEmitter::emitCmpRegReg64(int a, int b) {
    if (asmDebug_) asmListing_ += "    cmp " + std::string(kRegNames[a]) + ", " + std::string(kRegNames[b]) + "\n";
    emitBinOp64(*this, 0x39, 7, a, b, "cmp");
}

void McEmitter::emitTestRegReg64(int a, int b) {
    if (asmDebug_) asmListing_ += "    test " + std::string(kRegNames[a]) + ", " + std::string(kRegNames[b]) + "\n";
    uint8_t rex = 0x48;
    if (isExtReg(a)) rex |= 0x44;
    if (isExtReg(b)) rex |= 0x41;
    put8(rex);
    put8(0x85);
    put8(modrm(3, b & 7, a & 7));
}

void McEmitter::emitAddRegImm64(int reg, int32_t imm) {
    if (asmDebug_)
        asmListing_ += "    add " + std::string(kRegNames[reg]) + ", " + std::to_string(imm) + "\n";
    uint8_t grp = 0;
    if (imm >= -128 && imm <= 127) {
        put8(0x48); put8(0x83);
        put8(modrm(3, grp, reg & 7));
        put8((uint8_t)(imm & 0xff));
    } else {
        put8(0x48); put8(0x81);
        put8(modrm(3, grp, reg & 7));
        put32((uint32_t)imm);
    }
}

void McEmitter::emitSubRegImm64(int reg, int32_t imm) {
    if (asmDebug_)
        asmListing_ += "    sub " + std::string(kRegNames[reg]) + ", " + std::to_string(imm) + "\n";
    uint8_t grp = 5;
    if (imm >= -128 && imm <= 127) {
        put8(0x48); put8(0x83);
        put8(modrm(3, grp, reg & 7));
        put8((uint8_t)(imm & 0xff));
    } else {
        put8(0x48); put8(0x81);
        put8(modrm(3, grp, reg & 7));
        put32((uint32_t)imm);
    }
}

void McEmitter::emitImulRegReg64(int dst, int src) {
    if (asmDebug_)
        asmListing_ += "    imul " + std::string(kRegNames[dst]) + ", " + std::string(kRegNames[src]) + "\n";
    put8(0x48); put8(0x0f); put8(0xaf);
    put8(modrm(3, dst & 7, src & 7));
}

void McEmitter::emitImulRegImm64(int reg, int32_t imm) {
    if (asmDebug_)
        asmListing_ += "    imul " + std::string(kRegNames[reg]) + ", " + std::string(kRegNames[reg]) + ", " + std::to_string(imm) + "\n";
    uint8_t rex = 0x48;
    if (isExtReg(reg)) { rex |= 0x44; rex |= 0x41; }
    put8(rex);
    put8(0x69);
    put8(modrm(3, reg & 7, reg & 7));
    put32((uint32_t)imm);
}

void McEmitter::emitNeg64(int reg) {
    if (asmDebug_) asmListing_ += "    neg " + std::string(kRegNames[reg]) + "\n";
    put8(0x48); put8(0xf7);
    put8(modrm(3, 3, reg & 7));
}

void McEmitter::emitNot64(int reg) {
    if (asmDebug_) asmListing_ += "    not " + std::string(kRegNames[reg]) + "\n";
    put8(0x48); put8(0xf7);
    put8(modrm(3, 2, reg & 7));
}

void McEmitter::emitShl64(int reg) {
    if (asmDebug_) asmListing_ += "    shl " + std::string(kRegNames[reg]) + ", cl\n";
    put8(0x48); put8(0xd3);
    put8(modrm(3, 4, reg & 7));
}

void McEmitter::emitShr64(int reg) {
    if (asmDebug_) asmListing_ += "    shr " + std::string(kRegNames[reg]) + ", cl\n";
    put8(0x48); put8(0xd3);
    put8(modrm(3, 5, reg & 7));
}

void McEmitter::emitIdiv64(int reg) {
    if (asmDebug_) asmListing_ += "    idiv " + std::string(kRegNames[reg]) + "\n";
    put8(0x48); put8(0xf7);
    put8(modrm(3, 7, reg & 7));
}

void McEmitter::emitSetcc(int opc, uint8_t imm) {
    (void)imm;
    put8(0x0f); put8(opc); put8(0xc0);
}

void McEmitter::emitSetE()  { if(asmDebug_) asmListing_+="    sete al\n"; emitSetcc(0x94,0); }
void McEmitter::emitSetNE() { if(asmDebug_) asmListing_+="    setne al\n"; emitSetcc(0x95,0); }
void McEmitter::emitSetL()  { if(asmDebug_) asmListing_+="    setl al\n"; emitSetcc(0x9c,0); }
void McEmitter::emitSetG()  { if(asmDebug_) asmListing_+="    setg al\n"; emitSetcc(0x9f,0); }
void McEmitter::emitSetLE() { if(asmDebug_) asmListing_+="    setle al\n"; emitSetcc(0x9e,0); }
void McEmitter::emitSetGE() { if(asmDebug_) asmListing_+="    setge al\n"; emitSetcc(0x9d,0); }
void McEmitter::emitSetB()  { if(asmDebug_) asmListing_+="    setb al\n"; emitSetcc(0x92,0); }
void McEmitter::emitSetA()  { if(asmDebug_) asmListing_+="    seta al\n"; emitSetcc(0x97,0); }
void McEmitter::emitSetAE() { if(asmDebug_) asmListing_+="    setae al\n"; emitSetcc(0x93,0); }
void McEmitter::emitSetBE() { if(asmDebug_) asmListing_+="    setbe al\n"; emitSetcc(0x96,0); }
void McEmitter::emitSetS()   { if(asmDebug_) asmListing_+="    sets al\n"; emitSetcc(0x98,0); }
void McEmitter::emitSetNS() { if(asmDebug_) asmListing_+="    setns al\n"; emitSetcc(0x99,0); }

void McEmitter::emitMovzxEaxAl() {
    if (asmDebug_) asmListing_ += "    movzx eax, al\n";
    put8(0x0f); put8(0xb6); put8(0xc0);
}

void McEmitter::emitMovzxEaxAx() {
    if (asmDebug_) asmListing_ += "    movzx eax, ax\n";
    put8(0x0f); put8(0xb7); put8(0xc0);
}

void McEmitter::emitMovzxEaxMem(int baseReg, int32_t disp) {
    if (asmDebug_) {
        asmListing_ += "    movzx eax, byte [" + std::string(kRegNames[baseReg]) + " + " + std::to_string(disp) + "]\n";
    }
    put8(0x0f); put8(0xb6);
    int rm = baseReg & 7;
    int mod;
    if (disp == 0 && rm != 5 && rm != 4) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    put8(modrm(mod, 0, rm));
    if (rm == 4) put8(0x24);
    if (mod == 1) put8((uint8_t)(disp & 0xff));
    else if (mod == 2) put32((uint32_t)disp);
}

void McEmitter::emitJmp(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jmp " + label + "\n";
    put8(0xe9); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJmpIndirect(const std::string& externName) {
    if (asmDebug_) asmListing_ += "    jmp qword [rip + " + externName + "@IAT]\n";
    put8(0xff); put8(0x25); addReloc(externName, R_X86_64_IAT);
    put8(0x00); put8(0x00); put8(0x00); put8(0x00);
    externs_[externName] = 0;
}

void McEmitter::emitJz(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jz " + label + "\n";
    put8(0x0f); put8(0x84); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJnz(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jnz " + label + "\n";
    put8(0x0f); put8(0x85); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJe(const std::string& label)  { emitJz(label); }
void McEmitter::emitJne(const std::string& label) { emitJnz(label); }

void McEmitter::emitJl(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jl " + label + "\n";
    put8(0x0f); put8(0x8c); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJge(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jge " + label + "\n";
    put8(0x0f); put8(0x8d); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJle(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jle " + label + "\n";
    put8(0x0f); put8(0x8e); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJg(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jg " + label + "\n";
    put8(0x0f); put8(0x8f); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJb(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jb " + label + "\n";
    put8(0x0f); put8(0x82); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJa(const std::string& label) {
    if (asmDebug_) asmListing_ += "    ja " + label + "\n";
    put8(0x0f); put8(0x87); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJae(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jae " + label + "\n";
    put8(0x0f); put8(0x83); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitJbe(const std::string& label) {
    if (asmDebug_) asmListing_ += "    jbe " + label + "\n";
    put8(0x0f); put8(0x86); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitCall(const std::string& label) {
    if (asmDebug_) asmListing_ += "    call " + label + "\n";
    put8(0xe8); addReloc(label, R_X86_64_PC32); put32(0);
}

void McEmitter::emitCallIndirect(const std::string& externName) {
    if (asmDebug_) asmListing_ += "    call qword [rip + " + externName + "@IAT]\n";
    put8(0xff); put8(0x15); addReloc(externName, R_X86_64_IAT);
    put8(0x00); put8(0x00); put8(0x00); put8(0x00);
    externs_[externName] = 0;
}

void McEmitter::emitCallReg(int reg) {
    put8(0xFF); put8(modrm(3, 2, reg));
}

void McEmitter::emitString(const std::string& s) {
    for (char c : s) put8((uint8_t)c);
    put8(0);
}

// ============ PE Writer ============

#define PE_HEADER_MACHINE_AMD64 0x8664
#define IMAGE_FILE_EXECUTABLE_IMAGE 0x0002
#define IMAGE_FILE_LARGE_ADDRESS_AWARE 0x0020
#define IMAGE_SUBSYSTEM_WINDOWS_CUI 3
#define PE_OPTIONAL_HEADER_SIZE 0xf0

static void putLE(std::ofstream& f, uint32_t v) {
    for (int i = 0; i < 4; i++) f.put((char)((v >> (i*8)) & 0xff));
}
static void putLE16(std::ofstream& f, uint16_t v) {
    f.put((char)(v & 0xff)); f.put((char)((v >> 8) & 0xff));
}
static void putLE64(std::ofstream& f, uint64_t v) {
    for (int i = 0; i < 8; i++) f.put((char)((v >> (i*8)) & 0xff));
}

static std::string dllForCrtFunc(const std::string& name) {
    (void)name;
    return "";
}

static std::string dllForWinFunc(const std::string& name) {
    static const std::pair<const char*, const char*> map[] = {
        {"ExitProcess","kernel32.dll"},{"GetStdHandle","kernel32.dll"},
        {"WriteConsoleA","wlangrt.dll"},{"WriteConsoleW","kernel32.dll"},
        {"ReadConsoleA","kernel32.dll"},{"CreateFileA","kernel32.dll"},
        {"CreateFileW","kernel32.dll"},{"ReadFile","kernel32.dll"},
        {"WriteFile","kernel32.dll"},{"CloseHandle","kernel32.dll"},
        {"GetLastError","kernel32.dll"},{"SetLastError","kernel32.dll"},
        {"Sleep","kernel32.dll"},{"GetModuleHandleA","kernel32.dll"},
        {"GetModuleHandleW","kernel32.dll"},{"GetProcAddress","kernel32.dll"},
        {"LoadLibraryA","kernel32.dll"},{"LoadLibraryW","kernel32.dll"},
        {"FreeLibrary","kernel32.dll"},{"VirtualAlloc","kernel32.dll"},
        {"VirtualFree","kernel32.dll"},{"VirtualProtect","kernel32.dll"},
        {"GetSystemTime","kernel32.dll"},{"GetTickCount","kernel32.dll"},
        {"GetCommandLineA","kernel32.dll"},
        {"MultiByteToWideChar","kernel32.dll"},{"WideCharToMultiByte","kernel32.dll"},
        {"MessageBoxA","user32.dll"},{"MessageBoxW","user32.dll"},
        {"FindWindowA","user32.dll"},{"FindWindowW","user32.dll"},
        {"GetWindowTextA","user32.dll"},{"GetWindowTextW","user32.dll"},
        {"SetWindowTextA","user32.dll"},{"SetWindowTextW","user32.dll"},
        {"ShowWindow","user32.dll"},{"DestroyWindow","user32.dll"},
        {"CreateWindowExA","user32.dll"},{"CreateWindowExW","user32.dll"},
        {"RegisterClassExA","user32.dll"},{"RegisterClassExW","user32.dll"},
        {"UnregisterClassA","user32.dll"},{"UnregisterClassW","user32.dll"},
        {"DefWindowProcA","user32.dll"},{"DefWindowProcW","user32.dll"},
        {"GetMessageA","user32.dll"},{"GetMessageW","user32.dll"},
        {"TranslateMessage","user32.dll"},{"DispatchMessageA","user32.dll"},
        {"DispatchMessageW","user32.dll"},{"PostQuitMessage","user32.dll"},
        {"WSAStartup","ws2_32.dll"},{"WSACleanup","ws2_32.dll"},
        {"WSAGetLastError","ws2_32.dll"},{"socket","ws2_32.dll"},
        {"closesocket","ws2_32.dll"},{"shutdown","ws2_32.dll"},
        {"bind","ws2_32.dll"},{"connect","ws2_32.dll"},
        {"listen","ws2_32.dll"},{"accept","ws2_32.dll"},
        {"send","ws2_32.dll"},{"recv","ws2_32.dll"},
        {"inet_addr","ws2_32.dll"},{"inet_ntoa","ws2_32.dll"},
        {"inet_pton","ws2_32.dll"},{"inet_ntop","ws2_32.dll"},
        {"gethostbyname","ws2_32.dll"},{"getaddrinfo","ws2_32.dll"},
        {"htons","ws2_32.dll"},{"htonl","ws2_32.dll"},
        {"ntohs","ws2_32.dll"},{"ntohl","ws2_32.dll"},
        {"setsockopt","ws2_32.dll"},{"getsockopt","ws2_32.dll"},
        {"select","ws2_32.dll"},{"ioctlsocket","ws2_32.dll"},
        {"CreateThread","kernel32.dll"},{"InitializeCriticalSection","kernel32.dll"},
        {"EnterCriticalSection","kernel32.dll"},{"LeaveCriticalSection","kernel32.dll"},
        {"DeleteCriticalSection","kernel32.dll"},{"CreateEventA","kernel32.dll"},
        {"SetEvent","kernel32.dll"},{"ResetEvent","kernel32.dll"},
        {"WaitForSingleObject","kernel32.dll"},{"WaitForMultipleObjects","kernel32.dll"},
        {"CloseHandle","kernel32.dll"},{"GetCurrentThreadId","kernel32.dll"},
        {"TlsAlloc","kernel32.dll"},{"TlsGetValue","kernel32.dll"},
        {"TlsSetValue","kernel32.dll"},{"TlsFree","kernel32.dll"},
        {"Sleep","kernel32.dll"},
        {"ExitThread","kernel32.dll"},
        {"dbg_create_process","wdbshim.dll"},
        {"dbg_wait_event","wdbshim.dll"},
        {"dbg_continue","wdbshim.dll"},
        {"dbg_read_mem","wdbshim.dll"},
        {"dbg_write_mem","wdbshim.dll"},
        {"dbg_get_context","wdbshim.dll"},
        {"dbg_set_context","wdbshim.dll"},
        {"dbg_terminate","wdbshim.dll"},
        {"dbg_close_handle","wdbshim.dll"},
    };
    for (auto& p : map) if (name == p.first) return p.second;
    return "";
}

struct IdataBuilder {
    struct DllGroup {
        std::string dllName;
        std::vector<std::string> funcs;
        uint32_t dllNameRva = 0;
        uint32_t iltRva = 0;
        uint32_t iatRva = 0;
        uint32_t hintNameBaseRva = 0;
        std::vector<uint32_t> hintNameOffsets;
    };

    std::vector<DllGroup> groups;
    std::vector<uint8_t> rawBytes;
    uint32_t importDirRva = 0;
    uint32_t importDirSize = 0;
    uint32_t totalSize = 0;
    uint32_t iatRva = 0;
    uint32_t iatSize = 0;

    void build(const McEmitter& em, uint32_t startRva) {
        std::map<std::string, std::vector<std::string>> dllMap;
        for (auto& imp : em.imports()) {
            dllMap[imp.dll].push_back(imp.name);
        }

        for (auto& kv : dllMap) {
            DllGroup g;
            g.dllName = kv.first;
            g.funcs = kv.second;
            std::sort(g.funcs.begin(), g.funcs.end());
            groups.push_back(std::move(g));
        }

        fprintf(stderr, "[Idata] startRva=0x%X dlls=%zu\n", startRva, groups.size());
        rawBytes.clear();
        uint32_t p = 0;
        auto putB = [&](uint8_t b) { rawBytes.push_back(b); p++; };
        auto putU16 = [&](uint16_t w) { putB(w & 0xff); putB((w >> 8) & 0xff); };
        auto putU32 = [&](uint32_t d) { for (int i = 0; i < 4; i++) putB((d >> (i*8)) & 0xff); };
        auto putU64 = [&](uint64_t q) { for (int i = 0; i < 8; i++) putB((q >> (i*8)) & 0xff); };

        for (auto& g : groups) {
            fprintf(stderr, "[Idata] dll '%s' funcs=%zu p_before_name=0x%X\n", g.dllName.c_str(), g.funcs.size(), p);
            g.dllNameRva = startRva + p;
            for (char c : g.dllName) putB((uint8_t)c);
            putB(0);
        }
        fprintf(stderr, "[Idata] after dll names p=0x%X\n", p);
        while (p & 7) putB(0);
        fprintf(stderr, "[Idata] after dll names align p=0x%X\n", p);

        for (auto& g : groups) {
            for (auto& fn : g.funcs) {
                uint32_t entryRva = startRva + p;
                g.hintNameOffsets.push_back(entryRva);
                putU16(0);
                for (char c : fn) putB((uint8_t)c);
                putB(0);
                while (p & 7) putB(0);
            }
        }

        for (auto& g : groups) {
            g.iltRva = startRva + p;
            for (size_t i = 0; i < g.funcs.size(); i++) {
                putU64(g.hintNameOffsets[i]);
            }
            putU64(0);
        }

        for (auto& g : groups) {
            g.iatRva = startRva + p;
            fprintf(stderr, "[Idata] dll '%s' iatRva=0x%X p_before=0x%X\n", g.dllName.c_str(), g.iatRva, p);
            for (size_t i = 0; i < g.funcs.size(); i++) {
                fprintf(stderr, "[Idata]   func '%s' slotVa=0x%X\n", g.funcs[i].c_str(), g.iatRva + (uint32_t)i * 8);
                putU64(g.hintNameOffsets[i]);
            }
            putU64(0);
        }

        importDirRva = startRva + p;
        for (auto& g : groups) {
            putU32(g.iltRva);
            putU32(0);
            putU32(0);
            putU32(g.dllNameRva);
            putU32(g.iatRva);
        }
        putU32(0); putU32(0); putU32(0); putU32(0); putU32(0);

        importDirSize = (uint32_t)(groups.size() + 1) * 20;
        totalSize = p;

        if (!groups.empty()) {
            iatRva = groups.front().iatRva;
            auto& last = groups.back();
            iatSize = (uint32_t)((last.funcs.size() + 1) * 8);
            for (size_t i = 0; i + 1 < groups.size(); i++) {
                iatSize += (uint32_t)(groups[i].funcs.size() * 8 + 8);
            }
        }
    }

    uint32_t findIatSlotVa(const std::string& funcName) const {
        for (auto& g : groups) {
            for (size_t i = 0; i < g.funcs.size(); i++) {
                if (g.funcs[i] == funcName) {
                    return g.iatRva + (uint32_t)i * 8;
                }
            }
        }
        return 0;
    }
};

bool writePE(const std::string& outPath,
             const McEmitter& emitter,
             const std::string& errMsg,
             std::string& errOut) {
    (void)errMsg;
    std::ofstream f(outPath, std::ios::binary);
    if (!f) { errOut = "cannot create PE output: " + outPath; return false; }

    uint32_t nextVa = 0;
    for (auto& s : emitter.sections()) {
        if (s.bytes.empty()) continue;
        uint32_t end = s.va + (uint32_t)((s.bytes.size() + 0xfff) & ~0xfff);
        if (end > nextVa) nextVa = end;
    }

    McEmitter tmpCopy = emitter;

    IdataBuilder idata;

    for (auto& kv : emitter.externs()) {
        if (tmpCopy.externDll(kv.first).empty()) {
            std::string dll = dllForWinFunc(kv.first);
            if (dll.empty()) dll = dllForCrtFunc(kv.first);
            if (dll.empty()) {
                const std::string& fn = kv.first;
                if (fn.rfind("w_plat_", 0) == 0 || fn.rfind("w_zlib_", 0) == 0 || fn == "print" || fn == "WriteConsoleA")
                    dll = "wlangrt.dll";
                else
                    dll = "msvcrt.dll";
            }
            tmpCopy.setExtern(kv.first, dll);
            tmpCopy.addImport(kv.first, dll);
        }
    }
    for (auto& imp : emitter.imports()) {
        bool found = false;
        for (auto& imp2 : tmpCopy.imports()) if (imp2.name == imp.name) { found = true; break; }
        if (!found) tmpCopy.addImport(imp.name, imp.dll);
    }

    idata.build(tmpCopy, nextVa);

    for (auto& imp : tmpCopy.imports()) {
        uint32_t slotVa = idata.findIatSlotVa(imp.name);
        const_cast<ImportFunc&>(imp).iatSlotVa = slotVa;
    }

    tmpCopy.resolveRelocs();

    const auto& secs = tmpCopy.sections();

    int sectionCount = 0;
    uint32_t sizeOfRawData = 0;
    uint32_t sizeOfImage = 0;
    uint32_t idataRawSize = (uint32_t)((idata.rawBytes.size() + 0x1ff) & ~0x1ff);
    for (auto& s : secs) {
        if (s.bytes.empty()) continue;
        sectionCount++;
        sizeOfRawData += (uint32_t)((s.bytes.size() + 0x1ff) & ~0x1ff);
    }
    for (auto& s : secs) {
        if (s.bytes.empty()) continue;
        sizeOfImage = s.va + (uint32_t)((s.bytes.size() + 0xfff) & ~0xfff);
    }
    if (!idata.rawBytes.empty()) {
        sectionCount++;
        sizeOfRawData += idataRawSize;
        sizeOfImage = nextVa + (uint32_t)((idata.rawBytes.size() + 0xfff) & ~0xfff);
    }
    if (sectionCount == 0) sectionCount = 1;

    uint32_t peOffset = 0x80;
    uint32_t sizeOfHeaders = peOffset + 0x18 + PE_OPTIONAL_HEADER_SIZE + sectionCount * 0x40;
    sizeOfHeaders = (sizeOfHeaders + 0x1ff) & ~0x1ff;

    uint32_t fileSize = sizeOfHeaders + sizeOfRawData;
    uint64_t imageBase = 0x140000000ULL;

    uint32_t sizeOfCode = 0;
    uint32_t baseOfCode = 0;
    uint32_t sizeOfInitData = 0;
    for (auto& s : secs) {
        if (s.bytes.empty()) continue;
        uint32_t rawSz = (uint32_t)((s.bytes.size() + 0x1ff) & ~0x1ff);
        if (s.name == ".text") {
            sizeOfCode = rawSz;
            baseOfCode = s.va;
        } else {
            sizeOfInitData += rawSz;
        }
    }
    if (!idata.rawBytes.empty()) sizeOfInitData += idataRawSize;

    uint32_t entryRva = baseOfCode;
    {
        uint32_t mainVa = tmpCopy.getLabelVA("__entry");
        if (mainVa == 0) mainVa = tmpCopy.getLabelVA("wmain");
        if (mainVa == 0) mainVa = tmpCopy.getLabelVA("main");
        if (mainVa != 0 && (uint64_t)mainVa >= imageBase) entryRva = (uint32_t)(mainVa - (uint32_t)imageBase);
        else if (mainVa != 0) entryRva = mainVa;
    }

    f.write("MZ", 2);
    for (int i = 2; i < 0x3c; i++) f.put(0);
    putLE(f, peOffset);
    for (uint32_t i = 0x40; i < peOffset; i++) f.put(0);

    f.write("PE\0\0", 4);

    putLE16(f, PE_HEADER_MACHINE_AMD64);
    putLE16(f, (uint16_t)sectionCount);
    putLE(f, 0);
    putLE(f, 0);
    putLE(f, 0);
    putLE16(f, PE_OPTIONAL_HEADER_SIZE);
    putLE16(f, IMAGE_FILE_EXECUTABLE_IMAGE | IMAGE_FILE_LARGE_ADDRESS_AWARE);

    putLE16(f, 0x20b);
    f.put(14); f.put(0);
    putLE(f, sizeOfCode);
    putLE(f, sizeOfInitData);
    putLE(f, 0);
    putLE(f, entryRva);
    putLE(f, baseOfCode);
    putLE64(f, imageBase);
    putLE(f, 0x1000);
    putLE(f, 0x200);
    putLE16(f, 6); putLE16(f, 0);
    putLE16(f, 1); putLE16(f, 0);
    putLE16(f, 6); putLE16(f, 0);
    putLE(f, 0);
    putLE(f, sizeOfImage);
    putLE(f, sizeOfHeaders);
    putLE(f, 0);
    putLE16(f, IMAGE_SUBSYSTEM_WINDOWS_CUI);
    putLE16(f, 0x0100);
    putLE64(f, 0x100000);
    putLE64(f, 0x1000);
    putLE64(f, 0x100000);
    putLE64(f, 0x1000);
    putLE(f, 0);
    putLE(f, 16);

    putLE(f, 0); putLE(f, 0);
    putLE(f, idata.importDirRva); putLE(f, idata.importDirSize);
    for (int i = 2; i < 12; i++) { putLE(f, 0); putLE(f, 0); }
    putLE(f, idata.iatRva); putLE(f, idata.iatSize);
    for (int i = 13; i < 16; i++) { putLE(f, 0); putLE(f, 0); }

    uint32_t rawOffset = 0;
    for (auto& s : secs) {
        if (s.bytes.empty()) continue;
        char name[8] = {0};
        for (int i = 0; i < 8 && i < (int)s.name.size(); i++) name[i] = s.name[i];
        f.write(name, 8);
        uint32_t rawSize = (uint32_t)((s.bytes.size() + 0x1ff) & ~0x1ff);
        uint32_t virtSize = (uint32_t)((s.bytes.size() + 0xfff) & ~0xfff);
        putLE(f, virtSize);
        putLE(f, s.va);
        putLE(f, rawSize);
        putLE(f, sizeOfHeaders + rawOffset);
        rawOffset += rawSize;
        putLE(f, 0);
        putLE(f, 0);
        putLE16(f, 0);
        putLE16(f, 0);
        uint32_t flags = 0x40000040;
        if (s.name == ".text") flags = 0x60000060;
        else if (s.name == ".data" || s.name == ".rodata") flags = 0xC0000040;
        putLE(f, flags);
    }
    if (!idata.rawBytes.empty()) {
        char name[8] = {'.', 'i', 'd', 'a', 't', 'a', 0, 0};
        f.write(name, 8);
        uint32_t rawSize = (uint32_t)((idata.rawBytes.size() + 0x1ff) & ~0x1ff);
        uint32_t virtSize = (uint32_t)((idata.rawBytes.size() + 0xfff) & ~0xfff);
        putLE(f, virtSize);
        putLE(f, nextVa);
        putLE(f, rawSize);
        putLE(f, sizeOfHeaders + rawOffset);
        rawOffset += rawSize;
        putLE(f, 0);
        putLE(f, 0);
        putLE16(f, 0);
        putLE16(f, 0);
        putLE(f, (uint32_t)0xC0000040);
    }
    for (int i = sectionCount; i < 96; i++) {
        for (int j = 0; j < 40; j++) f.put(0);
    }

    f.seekp(0, std::ios::end);
    uint32_t curFile = (uint32_t)f.tellp();
    while (curFile < sizeOfHeaders) { f.put(0); curFile++; }

    uint32_t woff = 0;
    for (auto& s : secs) {
        if (s.bytes.empty()) continue;
        uint32_t start = sizeOfHeaders + woff;
        uint32_t rawSize = (uint32_t)((s.bytes.size() + 0x1ff) & ~0x1ff);
        f.seekp(start);
        f.write((const char*)s.bytes.data(), s.bytes.size());
        for (size_t i = s.bytes.size(); i < rawSize; i++) f.put(0);
        woff += rawSize;
    }
    if (!idata.rawBytes.empty()) {
        uint32_t start = sizeOfHeaders + woff;
        uint32_t rawSize = (uint32_t)((idata.rawBytes.size() + 0x1ff) & ~0x1ff);
        f.seekp(start);
        f.write((const char*)idata.rawBytes.data(), idata.rawBytes.size());
        for (size_t i = idata.rawBytes.size(); i < rawSize; i++) f.put(0);
    }

    f.close();
    return true;
}

// SSE/SSE2 浮点指令实现
void McEmitter::emitMovssXmmMem(int xmmReg, int baseReg, int32_t disp) {
    put8(0x0F); put8(0x10); put8(modrm(0, xmmReg, baseReg)); put32(disp);
}
void McEmitter::emitMovsdXmmMem(int xmmReg, int baseReg, int32_t disp) {
    put8(0x0F); put8(0x10); put8(modrm(0, xmmReg, baseReg)); put32(disp);
}
void McEmitter::emitMovMemXmm32(int baseReg, int32_t disp, int xmmReg) {
    put8(0x0F); put8(0x11); put8(modrm(0, xmmReg, baseReg)); put32(disp);
}
void McEmitter::emitMovMemXmm64(int baseReg, int32_t disp, int xmmReg) {
    put8(0x0F); put8(0x11); put8(modrm(0, xmmReg, baseReg)); put32(disp);
}
void McEmitter::emitAddss(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x58); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitAddsd(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x58); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitSubss(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x5C); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitSubsd(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x5C); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitMulss(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x59); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitMulsd(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x59); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitDivss(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x5E); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitDivsd(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x5E); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitUcomiss(int xmmA, int xmmB) {
    put8(0x0F); put8(0x2E); put8(modrm(3, xmmA, xmmB));
}
void McEmitter::emitUcomisd(int xmmA, int xmmB) {
    put8(0x0F); put8(0x2E); put8(modrm(3, xmmA, xmmB));
}
void McEmitter::emitCvtsi2ss(int xmmDst, int intReg) {
    put8(0x0F); put8(0x2A); put8(modrm(3, xmmDst, intReg));
}
void McEmitter::emitCvtsi2sd(int xmmDst, int intReg) {
    put8(0x0F); put8(0x2A); put8(modrm(3, xmmDst, intReg));
}
void McEmitter::emitCvttss2si(int intReg, int xmmSrc) {
    put8(0x0F); put8(0x2C); put8(modrm(3, intReg, xmmSrc));
}
void McEmitter::emitCvttsd2si(int intReg, int xmmSrc) {
    put8(0x0F); put8(0x2C); put8(modrm(3, intReg, xmmSrc));
}
void McEmitter::emitMovssXmmReg(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x10); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitMovsdXmmReg(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x10); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitMovXmmXmm(int xmmDst, int xmmSrc) {
    put8(0x0F); put8(0x10); put8(modrm(3, xmmDst, xmmSrc));
}
void McEmitter::emitMovImmToXmm(int xmmReg, uint64_t bits) {
    emitSubRegImm64(4, 8);
    emitMovRegImm64(0, bits);
    emitMovMemReg64(4, 0, 0);
    emitMovssXmmMem(xmmReg, 4, 0);
    emitAddRegImm64(4, 8);
}
void McEmitter::emitMovqGprToXmm(int xmmDst, int gprSrc) {
    put8(0x48); put8(0x66); put8(0x0F); put8(0x6E); put8(modrm(3, xmmDst, gprSrc));
}
void McEmitter::emitMovqXmmToGpr(int gprDst, int xmmSrc) {
    put8(0x48); put8(0x66); put8(0x0F); put8(0x7E); put8(modrm(3, xmmSrc, gprDst));
}

} // namespace wlang