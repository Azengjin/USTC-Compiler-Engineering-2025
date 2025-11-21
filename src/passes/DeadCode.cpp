#include "DeadCode.hpp"
#include "Instruction.hpp"
#include "logging.hpp"
#include <memory>
#include <vector>


// 处理流程：两趟处理，mark 标记有用变量，sweep 删除无用指令
void DeadCode::run() {
    bool changed{};
    func_info->run();
    do {
        changed = false;
        for (auto &F : m_->get_functions()) {
            auto func = &F;
            changed |= clear_basic_blocks(func);
            mark(func);
            changed |= sweep(func);
        }
    } while (changed);
    LOG_INFO << "dead code pass erased " << ins_count << " instructions";
}

bool DeadCode::clear_basic_blocks(Function *func) {
    bool changed = 0;
    std::vector<BasicBlock *> to_erase;
    for (auto &bb1 : func->get_basic_blocks()) {
        auto bb = &bb1;
        if(bb->get_pre_basic_blocks().empty() && bb != func->get_entry_block()) {
            to_erase.push_back(bb);
            changed = 1;
        }
    }
    for (auto &bb : to_erase) {
        bb->erase_from_parent();
        delete bb;
    }
    return changed;
}

void DeadCode::mark(Function *func) {
    std::deque<Instruction *> wl;
    for (auto &bb1 : func->get_basic_blocks()) {
        auto bb = &bb1;
        for (auto &inst1 : bb->get_instructions()) {
            auto inst = &inst1;
            if (is_critical(inst)) {
                if (!marked[inst]) {
                    marked[inst] = true;
                    wl.push_back(inst);
                }
            }
        }
    }
    while (!wl.empty()) {
        auto cur = wl.front();
        wl.pop_front();
        for (unsigned i = 0; i < cur->get_num_operand(); i++) {
            auto op = cur->get_operand(i);
            if (auto op_inst = dynamic_cast<Instruction *>(op)) {
                if (!marked[op_inst]) {
                    marked[op_inst] = true;
                    wl.push_back(op_inst);
                }
            }
        }
    }
}

void DeadCode::mark(Instruction *ins) {
    if (!marked[ins]) {
        marked[ins] = true;
        work_list.push_back(ins);
    }
}

bool DeadCode::sweep(Function *func) {
    // TODO: 删除无用指令
    // 提示：
    // 1. 遍历函数的基本块，删除所有标记为true的指令
    // 2. 删除指令后，可能会导致其他指令的操作数变为无用，因此需要再次遍历函数的基本块
    // 3. 如果删除了指令，返回true，否则返回false
    // 4. 注意：删除指令时，需要先删除操作数的引用，然后再删除指令本身
    // 5. 删除指令时，需要注意指令的顺序，不能删除正在遍历的指令
    std::unordered_set<Instruction *> wait_del{};
    for (auto &bb1 : func->get_basic_blocks()) {
        auto bb = &bb1;
        for (auto &inst1 : bb->get_instructions()) {
            auto inst = &inst1;
            if (!marked[inst]) {
                wait_del.insert(inst);
            }
        }
    }
    for (auto inst : wait_del) {
        auto bb = inst->get_parent();
        inst->replace_all_use_with(nullptr);
        bb->erase_instr(inst);
        ins_count++;
    }
    return !wait_del.empty();
}

bool DeadCode::is_critical(Instruction *ins) {
    if (ins->is_br() || ins->is_ret() || ins->is_store()) {
        return true;
    }
    if (ins->is_call()) {
        auto func = static_cast<Function *>(ins->get_operand(0));
        return !func_info->is_pure_function(func);
    }
    return false;
}

void DeadCode::sweep_globally() {
    std::vector<Function *> unused_funcs;
    std::vector<GlobalVariable *> unused_globals;
    for (auto &f_r : m_->get_functions()) {
        if (f_r.get_use_list().size() == 0 and f_r.get_name() != "main")
            unused_funcs.push_back(&f_r);
    }
    for (auto &glob_var_r : m_->get_global_variable()) {
        if (glob_var_r.get_use_list().size() == 0)
            unused_globals.push_back(&glob_var_r);
    }
    // changed |= unused_funcs.size() or unused_globals.size();
    for (auto func : unused_funcs)
        m_->get_functions().erase(func);
    for (auto glob : unused_globals)
        m_->get_global_variable().erase(glob);
}
