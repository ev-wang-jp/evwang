#include "regalloc.h"
#include <algorithm>
#include <set>

namespace wlang {

// ============================================================
// 活跃区间分析 + 线性扫描分配
// ============================================================

void RegisterAllocator::analyzeLiveness(Function& fn, std::vector<LiveRange>& ranges) {
    // 简化版活跃分析：
    // 每个 vreg 的活跃范围 = 从定义点到最后一次使用点
    std::map<int, int> defPos;   // vreg -> 定义位置
    std::map<int, int> lastUsePos; // vreg -> 最后使用位置

    int pos = 0;
    for (auto& bb : fn.blocks) {
        for (auto& inst : bb.insts) {
            if (inst.vreg >= 0) {
                defPos[inst.vreg] = pos;
            }
            for (auto& op : inst.operands) {
                if (op.kind == Value::VReg) {
                    lastUsePos[op.vreg] = pos;
                }
            }
            pos++;
        }
    }

    // 构建活跃区间
    for (auto& [vreg, start] : defPos) {
        LiveRange lr;
        lr.vreg = vreg;
        lr.start = start;
        lr.end = lastUsePos.count(vreg) ? lastUsePos[vreg] : start;
        ranges.push_back(lr);
    }

    // 按开始位置排序
    std::sort(ranges.begin(), ranges.end(),
              [](const LiveRange& a, const LiveRange& b) {
                  return a.start < b.start;
              });
}

void RegisterAllocator::linearScan(Function& fn, std::vector<LiveRange>& ranges) {
    std::vector<int> freeRegs = availableRegs_;
    std::vector<LiveRange*> active;

    for (auto& range : ranges) {
        // 释放已结束的活跃区间
        int pos = range.start;
        auto it = active.begin();
        while (it != active.end()) {
            if ((*it)->end < pos) {
                freeRegs.push_back((*it)->physReg);
                it = active.erase(it);
            } else {
                ++it;
            }
        }

        // 分配寄存器
        if (!freeRegs.empty()) {
            range.physReg = freeRegs.back();
            freeRegs.pop_back();
            active.push_back(&range);
        } else {
            // 溢出：选择一个活跃区间溢出
            range.physReg = -1;
            range.stackSlot = (int)(fn.blocks.size() * 8); // 简化的栈槽分配
        }
    }
}

void RegisterAllocator::allocate() {
    for (auto& fn : mod_.funcs) {
        if (fn.isExtern) continue;

        std::vector<LiveRange> ranges;
        analyzeLiveness(fn, ranges);
        linearScan(fn, ranges);

        // 将分配结果写回函数（调试用）
        // 在实际 codegen 中，这里会将 vreg 映射到 physreg
        for (auto& range : ranges) {
            if (range.physReg >= 0) {
                // 已分配物理寄存器
            } else {
                // 溢出到栈
            }
        }
    }
}

} // namespace wlang