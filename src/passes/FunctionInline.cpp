#include "../../include/passes/FunctionInline.hpp"
#include "../../include/lightir/Function.hpp"

#include "BasicBlock.hpp"
#include "Instruction.hpp"
#include "Value.hpp"
#include "logging.hpp"
#include <cassert>
#include <utility>
#include <vector>

void FunctionInline::run() { inline_all_functions(); }

void FunctionInline::inline_all_functions() {
    
    std::set<Function *> recursive_func;
    for (auto &func : m_->get_functions()) {
        for (auto &bb : func.get_basic_blocks()) {
            for (auto &inst : bb.get_instructions()) {
                if (inst.is_call()) {
                    auto call = &inst;
                    auto func1 = static_cast<Function *>(call->get_operand(0));
                    if (func1 == &func) {
                        recursive_func.insert(func1);
                        break;
                    }
                }
            }
        }
    }
    for (auto &func : m_->get_functions()) {
        if (outside_func.find(func.get_name()) != outside_func.end()) {
            continue;
        }
    a1:
        // skip inlining inside very large functions to avoid complex CFG/PHI interactions
        if (func.get_basic_blocks().size() > 40) {
            continue;
        }
        for (auto &bb : func.get_basic_blocks()) {
            for (auto &inst : bb.get_instructions()) {
                if (inst.is_call()) {
                    auto call = &inst;
                    auto func1 = static_cast<Function *>(call->get_operand(0));
                    if (func1 == &func) {
                        continue;
                    }
                    if (recursive_func.find(func1) != recursive_func.end())
                        continue;
                    if (outside_func.find(func1->get_name()) !=
                        outside_func.end())
                        continue;
                    // skip very large functions
                    if(func1->get_basic_blocks().size() >=6){
                        continue;
                    }
                    // skip functions containing PHI to avoid invalid CFG merges
                    bool callee_has_phi = false;
                    for (auto &cbb : func1->get_basic_blocks()) {
                        for (auto &cinst : cbb.get_instructions()) {
                            if (cinst.is_phi()) { callee_has_phi = true; break; }
                        }
                        if (callee_has_phi) break;
                    }
                    if (callee_has_phi) {
                        continue;
                    }
                    inline_function(call, func1);
                    goto a1;
                }
            }
        }
    }
}

void FunctionInline::inline_function(Instruction *call, Function *origin) {
    std::map<Value *, Value *> v_map;
    std::vector<BasicBlock *> bb_list;
    std::vector<Instruction *> ret_list; // 记录函数所有出口
    for (auto &arg : origin->get_args()) {
        v_map.insert(std::make_pair(static_cast<Value *>(&arg),
                                    call->get_operand(arg.get_arg_no() + 1)));
    }
    auto call_bb = call->get_parent();
    auto call_func = call_bb->get_parent();
    std::vector<BasicBlock *> ret_void_bbs;
    for (auto &bb : origin->get_basic_blocks()) {
        auto bb_new =
            BasicBlock::create(call_func->get_parent(), "", call_func);
        v_map.insert(std::make_pair(static_cast<Value *>(&bb),
                                    static_cast<Value *>(bb_new)));
        bb_list.push_back(bb_new);
        for (auto &inst : bb.get_instructions()) {
            if (inst.is_ret() && origin->get_return_type()->is_void_type()) {
                ret_void_bbs.push_back(bb_new);
                continue;
            }
            if (inst.is_phi()) {
                ;
            }
            
            Instruction *inst_new ;
            if (inst.is_call()) {
                auto call = static_cast<CallInst *>(&inst);
                auto func = static_cast<Function *>(call->get_operand(0));
                // 
                inst_new = new CallInst(func, {call->get_operands().begin() + 1, call->get_operands().end()}, bb_new);
            }
            else inst_new = inst.clone(bb_new);
            // 
            if (inst.is_phi())
                bb_new->add_instr_begin(inst_new);
            v_map.insert(std::make_pair(static_cast<Value *>(&inst),
                                        static_cast<Value *>(inst_new)));
            if (inst.is_ret()) {
                ret_list.push_back(inst_new);
            }
        }
    }
    for (auto bb : bb_list) {
        for (auto &inst : bb->get_instructions()) {
            if (inst.is_phi()) {
                // remap phi pairs: both value operand and predecessor block
                for (unsigned i = 0; i < inst.get_num_operand(); i += 2) {
                    auto val_op = inst.get_operand(i);
                    auto bb_op = inst.get_operand(i + 1);
                    if (v_map.find(val_op) != v_map.end()) {
                        inst.set_operand(i, v_map[val_op]);
                    }
                    if (v_map.find(bb_op) != v_map.end()) {
                        inst.set_operand(i + 1, v_map[bb_op]);
                    }
                }
            } else {
                for (unsigned i = 0; i < inst.get_num_operand(); i++) {
                    auto op = inst.get_operand(i);
                    if (v_map.find(op) != v_map.end()) {
                        inst.set_operand(i, v_map[op]);
                    }
                }
            }
        }
    }
    Value *ret_val = nullptr; // 返回值
    bool is_terminated = false;
    auto bb_new = BasicBlock::create(call_func->get_parent(), "", call_func);
    if (!origin->get_return_type()->is_void_type()) {
        if (ret_list.size() == 1) {
            auto ret = ret_list.front();
            ret_val = ret->get_operand(0);
            auto ret_bb = ret->get_parent();
            ret_bb->remove_instr(ret);
            BranchInst::create_br(bb_new, ret_bb);
        } else {
            auto bb_phi = BasicBlock::create(call_func->get_parent(), "", call_func);
            std::vector<Value *> phi_vals;
            std::vector<BasicBlock *> phi_bbs;
            for (auto ret : ret_list) {
                auto rbb = ret->get_parent();
                phi_vals.push_back(ret->get_operand(0));
                phi_bbs.push_back(rbb);
                rbb->remove_instr(ret);
                BranchInst::create_br(bb_phi, rbb);
            }
            auto phi = PhiInst::create_phi(origin->get_return_type(), bb_phi, phi_vals, phi_bbs);
            bb_phi->add_instr_begin(phi);
            ret_val = phi;
            BranchInst::create_br(bb_new, bb_phi);
            bb_list.push_back(bb_phi);
        }
    } else {
        assert(ret_void_bbs.size() > 0);
        for (auto bb : ret_void_bbs) {
            BranchInst::create_br(bb_new, bb);
        }
    }
    std::vector<Instruction *> tail_list;
    bool after_call = false;
    for (auto &inst : call_bb->get_instructions()) {
        if (&inst == call) {
            after_call = true;
            continue;
        }
        if (after_call) {
            tail_list.push_back(&inst);
        }
    }

    for (auto inst : tail_list) {
        call_bb->remove_instr(inst);
    }

    if (!origin->get_return_type()->is_void_type()) {
        call->replace_all_use_with(ret_val);
    }
    call_bb->remove_instr(call);
    origin->remove_use(call, 0);

    BranchInst::create_br(bb_list.front(), call_bb);

    for (auto inst : tail_list) {
        bb_new->add_instruction(inst);
        inst->set_parent(bb_new);
    }

    if (bb_new->is_terminated()) {
        auto term = bb_new->get_terminator();
        if (term->is_br()) {
            auto brn = static_cast<BranchInst*>(term);
            if (brn->is_cond_br()) {
                auto succ_t = static_cast<BasicBlock*>(brn->get_operand(1));
                auto succ_f = static_cast<BasicBlock*>(brn->get_operand(2));
                for (auto &inst1 : succ_t->get_instructions()) {
                    auto instp = &inst1;
                    if (instp->is_phi()) {
                        for (unsigned i = 1; i < instp->get_num_operand(); i += 2) {
                            if (instp->get_operand(i) == call_bb) {
                                instp->set_operand(i, bb_new);
                            }
                        }
                    }
                }
                for (auto &inst1 : succ_f->get_instructions()) {
                    auto instp = &inst1;
                    if (instp->is_phi()) {
                        for (unsigned i = 1; i < instp->get_num_operand(); i += 2) {
                            if (instp->get_operand(i) == call_bb) {
                                instp->set_operand(i, bb_new);
                            }
                        }
                    }
                }
            } else {
                auto succ = static_cast<BasicBlock*>(brn->get_operand(0));
                for (auto &inst1 : succ->get_instructions()) {
                    auto instp = &inst1;
                    if (instp->is_phi()) {
                        for (unsigned i = 1; i < instp->get_num_operand(); i += 2) {
                            if (instp->get_operand(i) == call_bb) {
                                instp->set_operand(i, bb_new);
                            }
                        }
                    }
                }
            }
        }
    }

    origin->reset_bbs();
    call_func->reset_bbs();
    
    return;
}
