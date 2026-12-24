#pragma once
#include "ir.h"
#include <vector>
#include <map>

namespace wlang {

// ============================================================
// 线性扫描寄存器分配器
//
// 工业级寄存器分配算法：
//   1. 活跃区间分析：计算每个 vreg 的活跃范围
//   2. 按开始时间排序
//   3. 线性扫描，分配物理寄存器
//   4. 溢出到栈（当无寄存器可用时）
// ============================================================

struct LiveRange {
    int vreg;
    int start;      // 开始指令索引
    int end;        // 结束指令索引
    Type type;
    int physReg = -1;   // 分配的物理寄存器（-1 = 溢出）
    int stackSlot = -1; // 溢出时的栈偏移
};

class RegisterAllocator {
public:
    explicit RegisterAllocator(IRModule& mod) : mod_(mod) {}

    void allocate();

private:
    IRModule& mod_;

    // x86_64 可用寄存器（Win64 ABI）
    // 调用者保存：RAX(0), RCX(1), RDX(2), R8(8), R9(9), R10(10), R11(11)
    // 被调用者保存：RBX(3), RBP(5), R12(12), R13(13), R14(14), R15(15)
    std::vector<int> availableRegs_ = {0, 1, 2, 8, 9, 10, 11, 3, 5, 12, 13, 14, 15};

    void analyzeLiveness(Function& fn, std::vector<LiveRange>& ranges);
    void linearScan(Function& fn, std::vector<LiveRange>& ranges);
};

} // namespace wlang