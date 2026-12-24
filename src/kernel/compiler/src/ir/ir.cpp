#include "ir.h"
#include <sstream>
#include <iostream>

namespace wlang {

// ============================================================
// IRBuilder 实现
// ============================================================

int IRBuilder::makeVReg(Type t) {
    if (!curFn_) return -1;
    return curFn_->nextVreg++;
}

Value IRBuilder::vregValue(int vreg, Type t) {
    Value v;
    v.kind = Value::VReg;
    v.vreg = vreg;
    v.type = t;
    return v;
}

Value IRBuilder::constIntValue(unsigned long long val, Type t) {
    Value v;
    v.kind = Value::Const;
    v.ival = val;
    v.type = t;
    return v;
}

BasicBlock* IRBuilder::currentBlock() {
    if (!curFn_ || curBlockIdx_ < 0) return nullptr;
    return &curFn_->blocks[curBlockIdx_];
}

int IRBuilder::createBlock(const std::string& name) {
    if (!curFn_) return -1;
    BasicBlock bb;
    bb.name = name;
    curFn_->blocks.push_back(std::move(bb));
    return (int)curFn_->blocks.size() - 1;
}

Function* IRBuilder::startFunction(const std::string& name, Type retType,
                                    std::vector<Type> paramTypes,
                                    std::vector<std::string> paramNames) {
    Function fn;
    fn.name = name;
    fn.retType = retType;
    fn.paramTypes = paramTypes;
    fn.paramNames = paramNames;
    mod_.funcs.push_back(std::move(fn));
    curFn_ = &mod_.funcs.back();
    curBlockIdx_ = -1;
    // 创建入口块
    createBlock("entry");
    curBlockIdx_ = 0;
    return curFn_;
}

void IRBuilder::endFunction() {
    curFn_ = nullptr;
    curBlockIdx_ = -1;
}

int IRBuilder::buildOp(Op op, Type t, std::vector<Value> ops) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = op;
    inst.type = t;
    inst.vreg = makeVReg(t);
    inst.operands = std::move(ops);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

int IRBuilder::buildConstInt(unsigned long long val, Type t) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::ConstInt;
    inst.type = t;
    inst.vreg = makeVReg(t);
    Value v;
    v.kind = Value::Const;
    v.ival = val;
    v.type = t;
    inst.operands.push_back(v);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

int IRBuilder::buildConstFloat(double val, Type t) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::ConstFloat;
    inst.type = t;
    inst.vreg = makeVReg(t);
    Value v;
    v.kind = Value::Const;
    v.fval = val;
    v.type = t;
    inst.operands.push_back(v);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

int IRBuilder::buildConstStr(const std::string& s) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::ConstStr;
    inst.type = Type{TypeKind::Str};
    inst.vreg = makeVReg(inst.type);
    Value v;
    v.kind = Value::Const;
    v.str = s;
    v.type = inst.type;
    inst.operands.push_back(v);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

int IRBuilder::buildAlloca(Type t) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::Alloca;
    inst.type = Type{TypeKind::Ptr};
    inst.vreg = makeVReg(inst.type);
    // 操作数：元素类型大小
    Value size;
    size.kind = Value::Const;
    size.ival = t.size();
    size.type = Type{TypeKind::U64};
    inst.operands.push_back(size);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

int IRBuilder::buildLoad(int addrVreg, Type t) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::Load;
    inst.type = t;
    inst.vreg = makeVReg(t);
    Value addr;
    addr.kind = Value::VReg;
    addr.vreg = addrVreg;
    addr.type = Type{TypeKind::Ptr};
    inst.operands.push_back(addr);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

void IRBuilder::buildStore(int valVreg, int addrVreg) {
    BasicBlock* bb = currentBlock();
    if (!bb) return;
    Instruction inst;
    inst.op = Op::Store;
    inst.type = Type{TypeKind::Void};
    inst.vreg = -1;
    Value val;
    val.kind = Value::VReg;
    val.vreg = valVreg;
    Value addr;
    addr.kind = Value::VReg;
    addr.vreg = addrVreg;
    addr.type = Type{TypeKind::Ptr};
    inst.operands.push_back(val);
    inst.operands.push_back(addr);
    bb->insts.push_back(std::move(inst));
}

int IRBuilder::buildGEP(int baseVreg, int indexVreg, Type elemType) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::GEP;
    inst.type = Type{TypeKind::Ptr};
    inst.vreg = makeVReg(inst.type);
    Value base;
    base.kind = Value::VReg;
    base.vreg = baseVreg;
    base.type = Type{TypeKind::Ptr};
    Value idx;
    idx.kind = Value::VReg;
    idx.vreg = indexVreg;
    idx.type = Type{TypeKind::U64};
    inst.operands.push_back(base);
    inst.operands.push_back(idx);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

int IRBuilder::buildCall(const std::string& callee, Type retType,
                         std::vector<Value> args, bool isExtern) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::Call;
    inst.type = retType;
    inst.callee = callee;
    inst.isExtern = isExtern;
    if (retType.kind != TypeKind::Void) {
        inst.vreg = makeVReg(retType);
    } else {
        inst.vreg = -1;
    }
    inst.operands = std::move(args);
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

void IRBuilder::buildBr(int targetBlockIdx) {
    BasicBlock* bb = currentBlock();
    if (!bb) return;
    Instruction inst;
    inst.op = Op::Br;
    inst.type = Type{TypeKind::Void};
    inst.vreg = -1;
    inst.targetBlockIdx = targetBlockIdx;
    bb->insts.push_back(std::move(inst));
}

void IRBuilder::buildBrCond(int condVreg, int thenIdx, int elseIdx) {
    BasicBlock* bb = currentBlock();
    if (!bb) return;
    Instruction inst;
    inst.op = Op::BrCond;
    inst.type = Type{TypeKind::Void};
    inst.vreg = -1;
    Value cond;
    cond.kind = Value::VReg;
    cond.vreg = condVreg;
    cond.type = Type{TypeKind::U32};
    inst.operands.push_back(cond);
    inst.thenBlockIdx = thenIdx;
    inst.elseBlockIdx = elseIdx;
    bb->insts.push_back(std::move(inst));
}

void IRBuilder::buildRet(int vreg) {
    BasicBlock* bb = currentBlock();
    if (!bb) return;
    Instruction inst;
    inst.op = Op::Ret;
    inst.type = Type{TypeKind::Void};
    inst.vreg = -1;
    inst.retVreg = vreg;
    if (vreg >= 0) {
        Value val;
        val.kind = Value::VReg;
        val.vreg = vreg;
        inst.operands.push_back(val);
    }
    bb->insts.push_back(std::move(inst));
}

int IRBuilder::buildPhi(Type t, std::vector<std::pair<int, Value>> incoming) {
    BasicBlock* bb = currentBlock();
    if (!bb) return -1;
    Instruction inst;
    inst.op = Op::Phi;
    inst.type = t;
    inst.vreg = makeVReg(t);
    for (auto& [blockIdx, val] : incoming) {
        Instruction::PhiIncoming pi;
        pi.blockIdx = blockIdx;
        pi.value = val;
        inst.phiIncoming.push_back(pi);
    }
    bb->insts.push_back(std::move(inst));
    return inst.vreg;
}

// ============================================================
// Lowerer 实现：AST → SSA IR
// ============================================================

bool Lowerer::lower(Module& ast, std::string& err) {
    for (auto& fn : ast.funcs) {
        if (fn.isExtern) {
            // extern 函数只声明，不生成 body
            Function irFn;
            irFn.name = fn.name;
            irFn.isExtern = true;
            irFn.retType = fn.retType;
            for (auto& p : fn.params) irFn.paramTypes.push_back(p.type);
            mod_.funcs.push_back(std::move(irFn));
            continue;
        }
        lowerFunction(fn);
    }
    err.clear();
    return true;
}

void Lowerer::lowerFunction(FnDecl& fn) {
    std::vector<Type> paramTypes;
    std::vector<std::string> paramNames;
    for (auto& p : fn.params) {
        paramTypes.push_back(p.type);
        paramNames.push_back(p.name);
    }

    Function* irFn = builder_.startFunction(fn.name, fn.retType, paramTypes, paramNames);

    // 为每个参数分配栈空间并存储
    // 参数 vreg 从 10000 开始，避免与 alloca 产生的 vreg 冲突
    for (size_t i = 0; i < paramNames.size(); i++) {
        int addr = builder_.buildAlloca(paramTypes[i]);
        varAddr_[paramNames[i]] = addr;
        int paramVreg = 10000 + (int)i;
        builder_.buildStore(paramVreg, addr);
    }

    // lowering 函数体
    if (fn.body) {
        lowerStmt(fn.body.get());
    }

    // 如果函数没有显式 return 且非 void，生成隐式 return
    if (fn.retType.kind == TypeKind::Void) {
        // 检查最后一条指令是否已经是 Ret
        // 如果不是，生成隐式 return
        auto& blocks = irFn->blocks;
        if (!blocks.empty() && !blocks.back().insts.empty()) {
            auto& last = blocks.back().insts.back();
            if (last.op != Op::Ret) {
                builder_.buildRet(-1);
            }
        } else {
            builder_.buildRet(-1);
        }
    }

    builder_.endFunction();
    varAddr_.clear();
}

void Lowerer::lowerStmt(Stmt* s) {
    if (!s) return;
    switch (s->kind) {
        case StmtKind::LetStmt: {
            int addr = builder_.buildAlloca(s->letType);
            varAddr_[s->letName] = addr;
            if (s->init) {
                Value initVal = lowerExpr(s->init.get());
                builder_.buildStore(initVal.vreg, addr);
            }
            break;
        }
        case StmtKind::ReturnStmt: {
            if (s->retExpr) {
                Value retVal = lowerExpr(s->retExpr.get());
                builder_.buildRet(retVal.vreg);
            } else {
                builder_.buildRet(-1);
            }
            break;
        }
        case StmtKind::ExprStmt: {
            lowerExpr(s->expr.get());
            break;
        }
        case StmtKind::Block: {
            for (auto& st : s->body) {
                lowerStmt(st.get());
            }
            break;
        }
        case StmtKind::PrintStmt: {
            for (auto& item : s->printItems) {
                Value v = lowerExpr(item.get());
                builder_.buildCall("print", Type{TypeKind::Void}, {v}, true);
            }
            break;
        }
        case StmtKind::IfStmt: {
            lowerIf(s);
            break;
        }
        case StmtKind::WhileStmt: {
            lowerWhile(s);
            break;
        }
        case StmtKind::ForStmt: {
            lowerFor(s);
            break;
        }
        case StmtKind::BreakStmt: {
            if (!loopStack_.empty()) {
                builder_.buildBr(loopStack_.back().exitBlockIdx);
            }
            break;
        }
        case StmtKind::ContinueStmt: {
            if (!loopStack_.empty()) {
                builder_.buildBr(loopStack_.back().condBlockIdx);
            }
            break;
        }
        default:
            break;
    }
}

void Lowerer::lowerIf(Stmt* s) {
    Value cond = lowerExpr(s->cond.get());

    int thenBlock = builder_.createBlock("if.then");
    int elseBlock = s->elseBranch ? builder_.createBlock("if.else") : -1;
    int mergeBlock = builder_.createBlock("if.merge");

    // 条件跳转
    if (elseBlock >= 0) {
        builder_.buildBrCond(cond.vreg, thenBlock, elseBlock);
    } else {
        builder_.buildBrCond(cond.vreg, thenBlock, mergeBlock);
    }

    // then 块
    builder_.setCurrentBlock(thenBlock);
    if (s->thenBranch) {
        for (auto& st : s->thenBranch->body) {
            lowerStmt(st.get());
        }
    }
    // 如果 then 块末尾没有终止符，跳转到 merge
    auto* thenBB = builder_.currentBlock();
    if (thenBB && !thenBB->insts.empty()) {
        auto& last = thenBB->insts.back();
        if (last.op != Op::Br && last.op != Op::BrCond && last.op != Op::Ret) {
            builder_.buildBr(mergeBlock);
        }
    } else if (thenBB) {
        builder_.buildBr(mergeBlock);
    }

    // else 块
    if (elseBlock >= 0) {
        builder_.setCurrentBlock(elseBlock);
        if (s->elseBranch) {
            for (auto& st : s->elseBranch->body) {
                lowerStmt(st.get());
            }
        }
        auto* elseBB = builder_.currentBlock();
        if (elseBB && !elseBB->insts.empty()) {
            auto& last = elseBB->insts.back();
            if (last.op != Op::Br && last.op != Op::BrCond && last.op != Op::Ret) {
                builder_.buildBr(mergeBlock);
            }
        } else if (elseBB) {
            builder_.buildBr(mergeBlock);
        }
    }

    // 继续在 merge 块中生成代码
    builder_.setCurrentBlock(mergeBlock);
}

void Lowerer::lowerWhile(Stmt* s) {
    int condBlock = builder_.createBlock("while.cond");
    int bodyBlock = builder_.createBlock("while.body");
    int exitBlock = builder_.createBlock("while.exit");

    // 跳到条件块
    builder_.buildBr(condBlock);

    // 条件块
    builder_.setCurrentBlock(condBlock);
    Value cond = lowerExpr(s->loopCond.get());
    builder_.buildBrCond(cond.vreg, bodyBlock, exitBlock);

    // 体块
    builder_.setCurrentBlock(bodyBlock);
    LoopContext ctx{condBlock, exitBlock};
    loopStack_.push_back(ctx);
    if (s->loopBody) {
        for (auto& st : s->loopBody->body) {
            lowerStmt(st.get());
        }
    }
    loopStack_.pop_back();
    // 体块末尾跳回条件
    auto* bodyBB = builder_.currentBlock();
    if (bodyBB && !bodyBB->insts.empty()) {
        auto& last = bodyBB->insts.back();
        if (last.op != Op::Br && last.op != Op::BrCond && last.op != Op::Ret) {
            builder_.buildBr(condBlock);
        }
    } else if (bodyBB) {
        builder_.buildBr(condBlock);
    }

    // 继续在 exit 块生成代码
    builder_.setCurrentBlock(exitBlock);
}

void Lowerer::lowerFor(Stmt* s) {
    // for 语句 lowering：
    //   init; cond; update; body;
    // 转为：
    //   init; br cond;
    //   cond: brcond body, exit;
    //   body: ...; update; br cond;
    //   exit:

    // 1. 初始化
    if (s->forInit) {
        lowerStmt(s->forInit.get());
    }

    int condBlock = builder_.createBlock("for.cond");
    int bodyBlock = builder_.createBlock("for.body");
    int exitBlock = builder_.createBlock("for.exit");

    builder_.buildBr(condBlock);

    // 2. 条件块
    builder_.setCurrentBlock(condBlock);
    Value cond = lowerExpr(s->loopCond.get());
    builder_.buildBrCond(cond.vreg, bodyBlock, exitBlock);

    // 3. 体块
    builder_.setCurrentBlock(bodyBlock);
    LoopContext ctx{condBlock, exitBlock};
    loopStack_.push_back(ctx);
    if (s->loopBody) {
        for (auto& st : s->loopBody->body) {
            lowerStmt(st.get());
        }
    }
    loopStack_.pop_back();

    // 4. 更新表达式
    if (s->forUpdate) {
        lowerExpr(s->forUpdate.get());
    }

    // 5. 跳回条件
    auto* bodyBB = builder_.currentBlock();
    if (bodyBB && !bodyBB->insts.empty()) {
        auto& last = bodyBB->insts.back();
        if (last.op != Op::Br && last.op != Op::BrCond && last.op != Op::Ret) {
            builder_.buildBr(condBlock);
        }
    } else if (bodyBB) {
        builder_.buildBr(condBlock);
    }

    builder_.setCurrentBlock(exitBlock);
}

Value Lowerer::lowerExpr(Expr* e) {
    Value result;
    if (!e) return result;

    switch (e->kind) {
        case ExprKind::IntLit: {
            int v = builder_.buildConstInt(e->ival, e->type);
            result.kind = Value::VReg;
            result.vreg = v;
            result.type = e->type;
            break;
        }
        case ExprKind::StrLit: {
            int v = builder_.buildConstStr(e->str);
            result.kind = Value::VReg;
            result.vreg = v;
            result.type = Type{TypeKind::Str};
            break;
        }
        case ExprKind::Var: {
            result = loadVar(e->name);
            break;
        }
        case ExprKind::Bin: {
            Value lhs = lowerExpr(e->lhs.get());
            Value rhs = lowerExpr(e->rhs.get());
            Op op = Op::Add;
            switch (e->op) {
                case Tok::Plus:  op = Op::Add; break;
                case Tok::Minus: op = Op::Sub; break;
                case Tok::Star2:  op = Op::Mul; break;
                case Tok::Slash:  op = Op::Div; break;
                case Tok::Percent: op = Op::Mod; break;
                case Tok::Shl:    op = Op::Shl; break;
                case Tok::Shr:    op = Op::Shr; break;
                case Tok::EqEq:  op = Op::Eq; break;
                case Tok::NotEq: op = Op::Ne; break;
                case Tok::Lt:    op = Op::Lt; break;
                case Tok::Gt:    op = Op::Gt; break;
                case Tok::Le:    op = Op::Le; break;
                case Tok::Ge:    op = Op::Ge; break;
                case Tok::Amp:   op = Op::BitAnd; break;
                case Tok::BitOr: op = Op::BitOr; break;
                case Tok::BitXor: op = Op::BitXor; break;
                default: break;
            }
            int v = builder_.buildOp(op, e->type, {lhs, rhs});
            result.kind = Value::VReg;
            result.vreg = v;
            result.type = e->type;
            break;
        }
        case ExprKind::Call: {
            std::vector<Value> args;
            for (auto& a : e->args) {
                args.push_back(lowerExpr(a.get()));
            }
            int v = builder_.buildCall(e->callee, e->type, args, e->isExtern);
            result.kind = Value::VReg;
            result.vreg = v;
            result.type = e->type;
            break;
        }
        case ExprKind::Assign: {
            Value rhs = lowerExpr(e->rhs.get());
            if (e->target && e->target->kind == ExprKind::Var) {
                storeVar(e->target->name, rhs);
            }
            result = rhs;
            break;
        }
        default:
            break;
    }
    return result;
}

int Lowerer::getVarAddr(const std::string& name) {
    auto it = varAddr_.find(name);
    if (it != varAddr_.end()) return it->second;
    return -1;
}

void Lowerer::storeVar(const std::string& name, Value val) {
    int addr = getVarAddr(name);
    if (addr >= 0) {
        builder_.buildStore(val.vreg, addr);
    }
}

Value Lowerer::loadVar(const std::string& name) {
    Value result;
    int addr = getVarAddr(name);
    if (addr >= 0) {
        // 需要从变量类型推断加载类型
        result.kind = Value::VReg;
        result.vreg = builder_.buildLoad(addr, Type{TypeKind::U32});
        result.type = Type{TypeKind::U32};
    }
    return result;
}

// ============================================================
// IR 打印（调试用）
// ============================================================

std::string dumpIR(const IRModule& mod) {
    std::ostringstream os;
    for (auto& fn : mod.funcs) {
        os << "define " << fn.retType.name() << " @" << fn.name << "(";
        for (size_t i = 0; i < fn.paramTypes.size(); i++) {
            if (i) os << ", ";
            os << fn.paramTypes[i].name() << " %" << fn.paramNames[i];
        }
        os << ") {\n";
        for (size_t bi = 0; bi < fn.blocks.size(); bi++) {
            auto& bb = fn.blocks[bi];
            os << "  " << bb.name << ":\n";
            for (auto& inst : bb.insts) {
                os << "    ";
                if (inst.vreg >= 0) {
                    os << "%" << inst.vreg << " = ";
                }
                switch (inst.op) {
                    case Op::Add: os << "add"; break;
                    case Op::Sub: os << "sub"; break;
                    case Op::Mul: os << "mul"; break;
                    case Op::Div: os << "div"; break;
                    case Op::Mod: os << "mod"; break;
                    case Op::Shl: os << "shl"; break;
                    case Op::Shr: os << "shr"; break;
                    case Op::Eq: os << "eq"; break;
                    case Op::Ne: os << "ne"; break;
                    case Op::Lt: os << "lt"; break;
                    case Op::Gt: os << "gt"; break;
                    case Op::Le: os << "le"; break;
                    case Op::Ge: os << "ge"; break;
                    case Op::BitAnd: os << "and"; break;
                    case Op::BitOr: os << "or"; break;
                    case Op::BitXor: os << "xor"; break;
                    case Op::Neg: os << "neg"; break;
                    case Op::Cast: os << "cast"; break;
                    case Op::Alloca: os << "alloca"; break;
                    case Op::Load: os << "load"; break;
                    case Op::Store: os << "store"; break;
                    case Op::GEP: os << "gep"; break;
                    case Op::Br: os << "br %" << "bb" << inst.targetBlockIdx; break;
                    case Op::BrCond: os << "brcond"; break;
                    case Op::Ret: os << "ret"; break;
                    case Op::Call: os << "call @" << inst.callee; break;
                    case Op::Phi: os << "phi"; break;
                    case Op::ConstInt: os << "constint"; break;
                    case Op::ConstFloat: os << "constfloat"; break;
                    case Op::ConstStr: os << "conststr"; break;
                }
                for (auto& op : inst.operands) {
                    os << " ";
                    if (op.kind == Value::VReg) os << "%" << op.vreg;
                    else if (op.kind == Value::Const) os << op.ival;
                }
                os << "\n";
            }
        }
        os << "}\n\n";
    }
    return os.str();
}

} // namespace wlang