#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <sstream>

namespace wlang {

struct McSection64 {
    std::string name;
    std::vector<uint8_t> bytes;
    uint64_t va = 0;
    uint64_t raw_off = 0;
    uint64_t align = 16;
};

struct McReloc64 {
    uint32_t sectionIdx;
    uint32_t offset;
    std::string target;
    int64_t  addend = 0;
    uint8_t  kind = 0;
};

enum Reloc64 {
    R_AARCH64_CALL26,
    R_AARCH64_JUMP26,
    R_AARCH64_ADR_GOT_PAGE,
    R_AARCH64_LD64_GOT_LO12_NC,
    R_AARCH64_ABS64,
    R_AARCH64_ADR_PREL_PG_HI21,
    R_AARCH64_ADD_ABS_LO12_NC,
};

class A64Emitter {
public:
    struct LabelLoc { int secIdx; uint32_t offset; };

    A64Emitter();

    void startSection(const std::string& name, uint64_t align = 16);
    McSection64& currentSection();

    uint32_t defineLabel(const std::string& name);
    uint64_t getLabelVA(const std::string& name) const;
    uint32_t currentPC() const;

    const std::vector<McSection64>& sections() const { return sections_; }
    const std::unordered_map<std::string, LabelLoc>& labels() const { return labels_; }
    const std::vector<McReloc64>& relocs() const { return relocs_; }
    std::vector<McReloc64> unresolvedRelocs() const;
    std::vector<std::string> externSymbols() const;

    void finalizeSections();
    void resolveRelocs();

    void put8(uint8_t b);
    void put32(uint32_t w);
    void put64(uint64_t q);
    void putBytes(const std::vector<uint8_t>& bs);
    void padNops(int n);
    void emitBytes(const std::string& s);

    void emitRet();
    void emitNop();

    void emitMovImm(int xd, uint64_t imm);
    void emitMovReg(int xd, int xn);

    void emitAddImm(int xd, int xn, int64_t imm);
    void emitSubImm(int xd, int xn, int64_t imm);
    void emitAddReg(int xd, int xn, int xm);
    void emitSubReg(int xd, int xn, int xm);
    void emitMulReg(int xd, int xn, int xm);

    void emitLdurReg(int xd, int xn, int32_t imm12);
    void emitSturReg(int xd, int xn, int32_t imm12);
    void emitLdrReg(int xd, int xn, int32_t imm12);
    void emitStrReg(int xd, int xn, int32_t imm12);

    void emitCmpReg(int xn, int xm);
    void emitCmpImm(int xn, int64_t imm);

    void emitB(const std::string& label);
    void emitBl(const std::string& label);
    void emitBeq(const std::string& label);
    void emitBne(const std::string& label);
    void emitBlt(const std::string& label);
    void emitBge(const std::string& label);
    void emitBle(const std::string& label);
    void emitBgt(const std::string& label);

    void emitAdrp(int xd, const std::string& label);
    void emitAddLo12(int xd, int xn, const std::string& label);

    void emitLdxr(int ws, int xn);
    void emitStxr(int ws, int wt, int xn);
    void emitLdar(int ws, int xn);
    void emitStlr(int wt, int xn);

    void emitComment(const std::string& s);

    static const int X0=0,X1=1,X2=2,X3=3,X4=4,X5=5,X6=6,X7=7;
    static const int X8=8,X9=9,X10=10,X11=11,X12=12,X13=13,X14=14,X15=15;
    static const int X16=16,X17=17,X18=18,X19=19,X20=20,X21=21,X22=22,X23=23;
    static const int X24=24,X25=25,X26=26,X27=27,X28=28;
    static const int FP=29,LR=30,SP=31,XZR=31;

private:
    std::vector<McSection64> sections_;
    std::unordered_map<std::string, LabelLoc> labels_;
    std::vector<McReloc64> relocs_;
    McSection64* curSec_ = nullptr;
    int64_t curVA_ = 0;

    void addReloc(const std::string& target, uint8_t kind, int64_t addend = 0);
};

bool writeELF64(const std::string& outPath,
                const A64Emitter& emitter,
                std::string& errOut);

} // namespace wlang