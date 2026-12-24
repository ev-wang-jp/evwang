#include "ir_opt.h"
#include <unordered_map>
#include <unordered_set>

namespace wlang {

// ============================================================
// 死指令消除：删除无副作用且结果未被使用的指令
// ============================================================

static bool hasSideEffect(Op op) {
    switch (op) {
        case Op::Store:
        case Op::Call:
        case Op::Br:
        case Op::BrCond:
        case Op::Ret:
            return true;
        default:
            return false;
    }
}

void eliminateDeadInstructions(IRModule& mod) {
    for (auto& fn : mod.funcs) {
        if (fn.isExtern) continue;

        // 收集所有被引用的 vreg
        std::unordered_set<int> usedVregs;
        for (auto& bb : fn.blocks) {
            for (auto& inst : bb.insts) {
                for (auto& op : inst.operands) {
                    if (op.kind == Value::VReg) usedVregs.insert(op.vreg);
                }
                for (auto& pi : inst.phiIncoming) {
                    if (pi.value.kind == Value::VReg) usedVregs.insert(pi.value.vreg);
                }
            }
        }

        // 从后往前删除死指令
        for (auto& bb : fn.blocks) {
            auto& insts = bb.insts;
            for (int i = (int)insts.size() - 1; i >= 0; i--) {
                auto& inst = insts[i];
                if (inst.vreg >= 0 && !usedVregs.count(inst.vreg) && !hasSideEffect(inst.op)) {
                    // 删除这条指令
                    insts.erase(insts.begin() + i);
                }
            }
        }
    }
}

// ============================================================
// 常量折叠：在 IR 层面折叠常量运算
// ============================================================

void foldConstantsSSA(IRModule& mod) {
    for (auto& fn : mod.funcs) {
        if (fn.isExtern) continue;

        for (auto& bb : fn.blocks) {
            for (auto& inst : bb.insts) {
                // 只处理二元运算
                if (inst.operands.size() != 2) continue;
                if (inst.operands[0].kind != Value::Const) continue;
                if (inst.operands[1].kind != Value::Const) continue;

                long long a = (long long)inst.operands[0].ival;
                long long b = (long long)inst.operands[1].ival;
                long long r = 0;
                bool folded = true;

                switch (inst.op) {
                    case Op::Add: r = a + b; break;
                    case Op::Sub: r = a - b; break;
                    case Op::Mul: r = a * b; break;
                    case Op::Div: if (b != 0) r = a / b; else folded = false; break;
                    case Op::Mod: if (b != 0) r = a % b; else folded = false; break;
                    case Op::Shl: r = a << b; break;
                    case Op::Shr: r = a >> b; break;
                    case Op::Eq:  r = (a == b) ? 1 : 0; break;
                    case Op::Ne:  r = (a != b) ? 1 : 0; break;
                    case Op::Lt:  r = (a < b) ? 1 : 0; break;
                    case Op::Gt:  r = (a > b) ? 1 : 0; break;
                    case Op::Le:  r = (a <= b) ? 1 : 0; break;
                    case Op::Ge:  r = (a >= b) ? 1 : 0; break;
                    case Op::BitAnd: r = a & b; break;
                    case Op::BitOr:  r = a | b; break;
                    case Op::BitXor: r = a ^ b; break;
                    default: folded = false; break;
                }

                if (folded) {
                    // 替换为常量
                    inst.op = Op::ConstInt;
                    inst.operands.clear();
                    Value v;
                    v.kind = Value::Const;
                    v.ival = (unsigned long long)r;
                    v.type = inst.type;
                    inst.operands.push_back(v);
                }
            }
        }
    }
}

// ============================================================
// 局部值编号：基本块内 CSE
// ============================================================

static std::string valueSig(const Instruction& inst) {
    if (inst.operands.size() != 2) return "";
    if (inst.operands[0].kind != Value::VReg || inst.operands[1].kind != Value::VReg) return "";
    return std::to_string((int)inst.op) + ":" +
           std::to_string(inst.operands[0].vreg) + ":" +
           std::to_string(inst.operands[1].vreg);
}

void localValueNumbering(IRModule& mod) {
    for (auto& fn : mod.funcs) {
        if (fn.isExtern) continue;

        for (auto& bb : fn.blocks) {
            std::unordered_map<std::string, int> exprToVreg;

            for (auto& inst : bb.insts) {
                if (inst.vreg < 0) continue;
                std::string sig = valueSig(inst);
                if (sig.empty()) continue;

                auto it = exprToVreg.find(sig);
                if (it != exprToVreg.end()) {
                    // 已计算过：替换为已有的 vreg
                    inst.op = Op::ConstInt;
                    inst.operands.clear();
                    Value v;
                    v.kind = Value::VReg;
                    v.vreg = it->second;
                    v.type = inst.type;
                    inst.operands.push_back(v);
                } else {
                    exprToVreg[sig] = inst.vreg;
                }
            }
        }
    }
}

// ============================================================
// 运行所有 IR 优化 pass
// ============================================================

void runIRPasses(IRModule& mod) {
    foldConstantsSSA(mod);
    localValueNumbering(mod);
    eliminateDeadInstructions(mod);
}

} // namespace wlang