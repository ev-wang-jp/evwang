#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <sstream>

namespace wlang {

struct McSection {
    std::string name;
    std::vector<uint8_t> bytes;
    uint32_t va = 0;
    uint32_t raw_off = 0;
};

struct McReloc {
    uint32_t sectionIdx;
    uint32_t offset;
    std::string target;
    int32_t  addend;
    uint8_t  kind;
};

enum McRelocKind {
    R_X86_64_PC32,
    R_X86_64_32,
    R_X86_64_IAT,
};

struct ImportFunc {
    std::string name;
    std::string dll;
    uint32_t iatSlotVa = 0;
};

class McEmitter {
public:
    struct LabelLoc { int secIdx; uint32_t offset; };

    McEmitter();

    void startSection(const std::string& name);
    McSection& currentSection();
    void setExtern(const std::string& name, const std::string& dll = "");
    void addImport(const std::string& name, const std::string& dll = "");
    bool isExtern(const std::string& name) const;
    std::string externDll(const std::string& name) const;

    uint32_t defineLabel(const std::string& name);
    uint32_t getLabelVA(const std::string& name) const;
    uint32_t currentPC() const;

    const std::vector<McSection>& sections() const { return sections_; }
    const std::unordered_map<std::string, LabelLoc>& labels() const { return labels_; }
    const std::unordered_map<std::string, uint32_t>& externs() const { return externs_; }
    const std::vector<McReloc>& relocs() const { return relocs_; }
    const std::vector<ImportFunc>& imports() const { return imports_; }

    void finalizeSections();
    void resolveRelocs();

    void put8(uint8_t b);
    void put16(uint16_t w);
    void put32(uint32_t d);
    void put64(uint64_t q);
    void putBytes(const std::vector<uint8_t>& bs);
    void padNops(int n);
    void emitString(const std::string& s);

    void emitPush(int reg);
    void emitPop(int reg);
    void emitRet();
    void emitNop();
    void emitCqo();
    void emitSyscall();

    void emitXorEaxEax();
    void emitXorRegReg(int r1, int r2);

    void emitMovRegImm64(int dstReg, uint64_t imm);
    void emitMovEaxImm(int32_t imm);
    void emitMovAlImm(uint8_t imm);
    void emitMovRegReg(int dstReg, int srcReg);
    void emitMovRegMem64(int dstReg, int baseReg, int32_t disp = 0);
    void emitMovRegMem32(int dstReg, int baseReg, int32_t disp = 0);
    void emitMovRegMem16(int dstReg, int baseReg, int32_t disp = 0);
    void emitMovRegMem8(int dstReg, int baseReg, int32_t disp = 0);
    void emitMovMemReg64(int baseReg, int32_t disp, int srcReg);
    void emitMovMemReg32(int baseReg, int32_t disp, int srcReg);
    void emitMovMemReg16(int baseReg, int32_t disp, int srcReg);
    void emitMovMemReg8(int baseReg, int32_t disp, int srcReg);
    void emitMovRegReg32(int dstReg, int srcReg);

    void emitLeaRipRel(int dstReg, const std::string& label);
    void emitLeaRegMem(int dstReg, int baseReg, int32_t disp = 0);

    void emitAddRegReg64(int dstReg, int srcReg);
    void emitSubRegReg64(int dstReg, int srcReg);
    void emitAddRegImm64(int reg, int32_t imm);
    void emitSubRegImm64(int reg, int32_t imm);
    void emitImulRegReg64(int dstReg, int srcReg);
    void emitImulRegImm64(int reg, int32_t imm);

    void emitAndRegReg64(int dstReg, int srcReg);
    void emitOrRegReg64(int dstReg, int srcReg);
    void emitXorRegReg64(int dstReg, int srcReg);
    void emitCmpRegReg64(int a, int b);
    void emitTestRegReg64(int a, int b);

    void emitNeg64(int reg);
    void emitNot64(int reg);
    void emitShl64(int reg);
    void emitShr64(int reg);
    void emitIdiv64(int reg);

    void emitSetcc(int opc, uint8_t imm);
    void emitSetE();
    void emitSetNE();
    void emitSetL();
    void emitSetG();
    void emitSetLE();
    void emitSetGE();
    void emitSetB();
    void emitSetA();
    void emitSetAE();
    void emitSetBE();
    void emitSetS();
    void emitSetNS();
    void emitMovzxEaxAl();
    void emitMovzxEaxAx();
    void emitMovzxEaxMem(int baseReg, int32_t disp = 0);

    void emitJmp(const std::string& label);
    void emitJmpIndirect(const std::string& externName);
    void emitJz(const std::string& label);
    void emitJnz(const std::string& label);
    void emitJe(const std::string& label);
    void emitJne(const std::string& label);
    void emitJl(const std::string& label);
    void emitJge(const std::string& label);
    void emitJle(const std::string& label);
    void emitJg(const std::string& label);
    void emitJb(const std::string& label);
    void emitJa(const std::string& label);
    void emitJae(const std::string& label);
    void emitJbe(const std::string& label);

    void emitCall(const std::string& label);
    void emitCallIndirect(const std::string& externName);
    void emitCallReg(int reg);

    // Floating point (SSE/SSE2)
    void emitMovssXmmMem(int xmmReg, int baseReg, int32_t disp = 0);
    void emitMovsdXmmMem(int xmmReg, int baseReg, int32_t disp = 0);
    void emitMovMemXmm32(int baseReg, int32_t disp, int xmmReg);
    void emitMovMemXmm64(int baseReg, int32_t disp, int xmmReg);
    void emitAddss(int xmmDst, int xmmSrc);
    void emitAddsd(int xmmDst, int xmmSrc);
    void emitSubss(int xmmDst, int xmmSrc);
    void emitSubsd(int xmmDst, int xmmSrc);
    void emitMulss(int xmmDst, int xmmSrc);
    void emitMulsd(int xmmDst, int xmmSrc);
    void emitDivss(int xmmDst, int xmmSrc);
    void emitDivsd(int xmmDst, int xmmSrc);
    void emitUcomiss(int xmmA, int xmmB);
    void emitUcomisd(int xmmA, int xmmB);
    void emitCvtsi2ss(int xmmDst, int intReg);
    void emitCvtsi2sd(int xmmDst, int intReg);
    void emitCvttss2si(int intReg, int xmmSrc);
    void emitCvttsd2si(int intReg, int xmmSrc);
    void emitMovssXmmReg(int xmmDst, int xmmSrc);
    void emitMovsdXmmReg(int xmmDst, int xmmSrc);
    void emitMovXmmXmm(int xmmDst, int xmmSrc);
    void emitMovImmToXmm(int xmmReg, uint64_t bits);
    void emitMovqGprToXmm(int xmmDst, int gprSrc);
    void emitMovqXmmToGpr(int gprDst, int xmmSrc);

    void emitComment(const std::string& s);
    const std::string& asmListing() const { return asmListing_; }
    void setAsmDebug(bool v) { asmDebug_ = v; }

    static int regNum(const std::string& name);
    static uint8_t modrm(int mod, int reg, int rm);
    static uint8_t sib(int scale, int index, int base);
    static bool isExtReg(int r);

private:
    std::vector<McSection> sections_;
    std::unordered_map<std::string, LabelLoc> labels_;
    std::unordered_map<std::string, uint32_t> externs_;
    std::unordered_map<std::string, std::string> externDlls_;
    std::vector<McReloc> relocs_;
    std::vector<ImportFunc> imports_;
    McSection* curSec_ = nullptr;

    bool asmDebug_ = false;
    std::string asmListing_;

    void addReloc(const std::string& target, McRelocKind kind, int32_t addend = 0);
};

bool writePE(const std::string& outPath,
             const McEmitter& emitter,
             const std::string& errMsg,
             std::string& errOut);

} // namespace wlang