// SPDX-License-Identifier: GPL-3.0-or-later

#include "backend/c_cfg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool instruction_uses_fallback(const PPCInst* inst) {
    switch (inst->op) {
    case PPC_OP_DCBST:
    case PPC_OP_DCBF:
    case PPC_OP_DCBI:
    case PPC_OP_ICBI:
    case PPC_OP_UNKNOWN:
        return true;
    case PPC_OP_MFSPR:
        switch (inst->spr) {
        case 1:
        case 8:
        case 9:
        case 26:
        case 27:
        case 268:
        case 269:
        case 282:
        case 912:
        case 913:
        case 914:
        case 915:
        case 916:
        case 917:
        case 918:
        case 919:
        case 920:
            return false;
        default:
            return true;
        }
    case PPC_OP_MTSPR:
        switch (inst->spr) {
        case 1:
        case 8:
        case 9:
        case 26:
        case 27:
        case 282:
        case 912:
        case 913:
        case 914:
        case 915:
        case 916:
        case 917:
        case 918:
        case 919:
        case 920:
            return false;
        default:
            return true;
        }
    default:
        return false;
    }
}

static bool instruction_ends_block(const PPCInst* inst) {
    switch (inst->op) {
    case PPC_OP_B:
    case PPC_OP_BC:
    case PPC_OP_BCLR:
    case PPC_OP_BCCTR:
    case PPC_OP_SC:
    case PPC_OP_RFI:
        return true;
    default:
        return instruction_uses_fallback(inst);
    }
}

static u32 instruction_cycles(const PPCInst* inst) {
    if (inst->embedded_data || instruction_uses_fallback(inst))
        return 0;

    switch (inst->op) {
    case PPC_OP_MULLI:
        return 3;
    case PPC_OP_SC:
    case PPC_OP_RFI:
    case PPC_OP_TW:
        return 2;
    case PPC_OP_LMW:
    case PPC_OP_STMW:
        return 11;
    case PPC_OP_MULLW:
    case PPC_OP_MULLWO:
    case PPC_OP_MULHW:
    case PPC_OP_MULHWU:
        return 5;
    case PPC_OP_DIVW:
    case PPC_OP_DIVWO:
    case PPC_OP_DIVWU:
    case PPC_OP_DIVWUO:
        return 40;
    case PPC_OP_DCBZ:
        return 5;
    case PPC_OP_DCBTST:
    case PPC_OP_DCBT:
        return 2;
    case PPC_OP_MFSR:
    case PPC_OP_MFSRIN:
        return 3;
    case PPC_OP_MTSPR:
        return 2;
    case PPC_OP_SYNC:
        return 3;
    case PPC_OP_MTFSB0:
    case PPC_OP_MTFSB1:
    case PPC_OP_MTFSF:
    case PPC_OP_MTFSFI:
        return 3;
    case PPC_OP_FDIVS:
        return 17;
    case PPC_OP_FDIV:
        return 31;
    case PPC_OP_PS_DIV:
        return 17;
    case PPC_OP_PS_RSQRTE:
        return 2;
    default:
        return 1;
    }
}

static bool instruction_is_pc_transparent(const PPCInst* inst) {
    switch (inst->op) {
    case PPC_OP_MULLI:
    case PPC_OP_SUBFIC:
    case PPC_OP_ADDI:
    case PPC_OP_ADDIC:
    case PPC_OP_ADDIC_DOT:
    case PPC_OP_ADDIS:
    case PPC_OP_CMPI:
    case PPC_OP_CMPLI:
    case PPC_OP_CMP:
    case PPC_OP_CMPL:
    case PPC_OP_ORI:
    case PPC_OP_ORIS:
    case PPC_OP_XORI:
    case PPC_OP_XORIS:
    case PPC_OP_ANDI:
    case PPC_OP_ANDIS:
    case PPC_OP_ADD:
    case PPC_OP_ADDC:
    case PPC_OP_ADDE:
    case PPC_OP_ADDME:
    case PPC_OP_ADDZE:
    case PPC_OP_SUBF:
    case PPC_OP_SUBFC:
    case PPC_OP_SUBFE:
    case PPC_OP_SUBFME:
    case PPC_OP_SUBFZE:
    case PPC_OP_NEG:
    case PPC_OP_AND:
    case PPC_OP_ANDC:
    case PPC_OP_OR:
    case PPC_OP_ORC:
    case PPC_OP_XOR:
    case PPC_OP_NAND:
    case PPC_OP_NOR:
    case PPC_OP_EQV:
    case PPC_OP_CNTLZW:
    case PPC_OP_EXTSB:
    case PPC_OP_EXTSH:
    case PPC_OP_SLW:
    case PPC_OP_SRW:
    case PPC_OP_SRAW:
    case PPC_OP_SRAWI:
    case PPC_OP_RLWINM:
    case PPC_OP_RLWNM:
    case PPC_OP_RLWIMI:
    case PPC_OP_MULLW:
    case PPC_OP_MULHW:
    case PPC_OP_MULHWU:
    case PPC_OP_DIVW:
    case PPC_OP_DIVWU:
    case PPC_OP_CRAND:
    case PPC_OP_CRANDC:
    case PPC_OP_CREQV:
    case PPC_OP_CRNAND:
    case PPC_OP_CRNOR:
    case PPC_OP_CROR:
    case PPC_OP_CRORC:
    case PPC_OP_CRXOR:
    case PPC_OP_MCRF:
    case PPC_OP_MFCR:
    case PPC_OP_MTCRF:
    case PPC_OP_B:
    case PPC_OP_BC:
        return true;
    default:
        return false;
    }
}

static bool instruction_is_outlinable(const PPCInst* inst) {
    if (instruction_is_pc_transparent(inst))
        return true;

    switch (inst->op) {
    case PPC_OP_LWZ:
    case PPC_OP_LWZU:
    case PPC_OP_LBZ:
    case PPC_OP_LBZU:
    case PPC_OP_LHZ:
    case PPC_OP_LHZU:
    case PPC_OP_LHA:
    case PPC_OP_LHAU:
    case PPC_OP_STW:
    case PPC_OP_STWU:
    case PPC_OP_STB:
    case PPC_OP_STBU:
    case PPC_OP_STH:
    case PPC_OP_STHU:
    case PPC_OP_LWZX:
    case PPC_OP_LWZUX:
    case PPC_OP_LBZX:
    case PPC_OP_LBZUX:
    case PPC_OP_LHZX:
    case PPC_OP_LHZUX:
    case PPC_OP_LHAX:
    case PPC_OP_LHAUX:
    case PPC_OP_LWBRX:
    case PPC_OP_LHBRX:
    case PPC_OP_STWX:
    case PPC_OP_STWUX:
    case PPC_OP_STBX:
    case PPC_OP_STBUX:
    case PPC_OP_STHX:
    case PPC_OP_STHUX:
    case PPC_OP_STWBRX:
    case PPC_OP_STHBRX:
        return true;
    default:
        return false;
    }
}

// Integer loads and stores: emitted inline (mem_read/mem_write), never leave the block and
// pass no PC anywhere that matters, so they need no ctx->pc store either.
static bool instruction_is_int_memory(const PPCInst* inst) {
    switch (inst->op) {
    case PPC_OP_LBZ: case PPC_OP_LBZU: case PPC_OP_LBZUX: case PPC_OP_LBZX:
    case PPC_OP_LHA: case PPC_OP_LHAU: case PPC_OP_LHAUX: case PPC_OP_LHAX:
    case PPC_OP_LHZ: case PPC_OP_LHZU: case PPC_OP_LHZUX: case PPC_OP_LHZX:
    case PPC_OP_LWZ: case PPC_OP_LWZU: case PPC_OP_LWZUX: case PPC_OP_LWZX:
    case PPC_OP_LHBRX: case PPC_OP_LWBRX: case PPC_OP_LMW:
    case PPC_OP_STB: case PPC_OP_STBU: case PPC_OP_STBUX: case PPC_OP_STBX:
    case PPC_OP_STH: case PPC_OP_STHU: case PPC_OP_STHUX: case PPC_OP_STHX:
    case PPC_OP_STW: case PPC_OP_STWU: case PPC_OP_STWUX: case PPC_OP_STWX:
    case PPC_OP_STHBRX: case PPC_OP_STWBRX: case PPC_OP_STMW:
        return true;
    default:
        return false;
    }
}

bool c_function_cfg_contains(const CFunctionCFG* cfg, u32 function_address,
                             u32 address) {
    u32 end = function_address + cfg->count * 4u;
    return address >= function_address && address < end &&
           ((address - function_address) & 3u) == 0;
}

static const u8* s_target_flags;
static u32 s_target_address;
static u32 s_target_count;

void c_function_cfg_set_branch_targets(const u8* flags, u32 address, u32 count) {
    s_target_flags = flags;
    s_target_address = address;
    s_target_count = flags ? count : 0;
}

static bool is_outside_branch_target(u32 address) {
    u32 index = (address - s_target_address) / 4u;
    return address >= s_target_address && index < s_target_count && s_target_flags[index];
}

bool c_function_cfg_build(CFunctionCFG* cfg, const PPCInst* insts, u32 count,
                          u32 function_address) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->count = count;
    cfg->leaders = (u8*)calloc(count ? count : 1u, sizeof(*cfg->leaders));
    cfg->block_cycles =
        (u32*)calloc(count ? count : 1u, sizeof(*cfg->block_cycles));
    cfg->materialize_pc =
        (u8*)malloc((count ? count : 1u) * sizeof(*cfg->materialize_pc));
    cfg->return_targets =
        (u8*)calloc(count ? count : 1u, sizeof(*cfg->return_targets));
    cfg->loop_ends =
        (u32*)malloc((count ? count : 1u) * sizeof(*cfg->loop_ends));
    cfg->entries = (u8*)malloc((count ? count : 1u) * sizeof(*cfg->entries));
    if (!cfg->leaders || !cfg->block_cycles || !cfg->materialize_pc ||
        !cfg->return_targets || !cfg->loop_ends || !cfg->entries) {
        c_function_cfg_destroy(cfg);
        return false;
    }
    memset(cfg->materialize_pc, 1, count ? count : 1u);
    memset(cfg->entries, 1, count ? count : 1u);
    for (u32 i = 0; i < (count ? count : 1u); ++i)
        cfg->loop_ends[i] = UINT32_MAX;

    if (count)
        cfg->leaders[0] = 1;

    for (u32 i = 0; i < count; ++i) {
        const PPCInst* inst = &insts[i];
        if (inst->embedded_data)
            continue;
        if (is_outside_branch_target(function_address + i * 4u))
            cfg->leaders[i] = 1;
        if (instruction_ends_block(inst) && i + 1u < count)
            cfg->leaders[i + 1u] = 1;
        if (inst->lk && i + 1u < count)
            cfg->return_targets[i + 1u] = 1;
        if ((inst->op == PPC_OP_B || inst->op == PPC_OP_BC) &&
            c_function_cfg_contains(cfg, function_address,
                                    inst->branch_target)) {
            cfg->leaders[(inst->branch_target - function_address) / 4u] = 1;
        }
    }

    for (u32 i = 0; i < count; ++i) {
        if (!cfg->leaders[i])
            continue;
        for (u32 j = i; j < count; ++j) {
            cfg->block_cycles[i] += instruction_cycles(&insts[j]);
            if (instruction_ends_block(&insts[j]) || j + 1u == count ||
                cfg->leaders[j + 1u]) {
                break;
            }
        }
    }

    for (u32 last = 0; last < count; ++last) {
        if (!c_function_cfg_can_loop_directly(cfg, insts, function_address,
                                              last)) {
            continue;
        }
        u32 first =
            (insts[last].branch_target - function_address) / 4u;
        for (u32 i = first; i <= last; ++i) {
            if (instruction_is_pc_transparent(&insts[i]))
                cfg->materialize_pc[i] = 0;
        }

        bool straight_line = true;
        bool outlinable = true;
        for (u32 i = first; i < last; ++i)
            straight_line &= !instruction_ends_block(&insts[i]);
        for (u32 i = first; i <= last; ++i)
            outlinable &= instruction_is_outlinable(&insts[i]);
        if (straight_line && outlinable && first < last)
            cfg->loop_ends[first] = last;
    }

    // On by default (busy lots 35-48 -> 60 fps on the Mac); DOLRECOMP_C_SPARSE_ENTRIES=0 restores
    // an entry and a PC store at every instruction.
    const char* sparse = getenv("DOLRECOMP_C_SPARSE_ENTRIES");
    if (!sparse || sparse[0] != '0') {
        for (u32 i = 0; i < count; ++i) {
            if (instruction_is_pc_transparent(&insts[i]) || instruction_is_int_memory(&insts[i]))
                cfg->materialize_pc[i] = 0;
            // The emitter adds the instruction after anything whose code can return.
            cfg->entries[i] = i == 0 || cfg->leaders[i] || cfg->return_targets[i] ||
                              cfg->loop_ends[i] != UINT32_MAX;
        }
    }
    return true;
}

void c_function_cfg_destroy(CFunctionCFG* cfg) {
    free(cfg->leaders);
    free(cfg->block_cycles);
    free(cfg->materialize_pc);
    free(cfg->entries);
    free(cfg->return_targets);
    free(cfg->loop_ends);
    memset(cfg, 0, sizeof(*cfg));
}

bool c_function_cfg_can_loop_directly(const CFunctionCFG* cfg,
                                      const PPCInst* insts,
                                      u32 function_address,
                                      u32 branch_index) {
    const PPCInst* branch = &insts[branch_index];
    if ((branch->op != PPC_OP_B && branch->op != PPC_OP_BC) ||
        branch->lk ||
        !c_function_cfg_contains(cfg, function_address, branch->branch_target) ||
        branch->branch_target > branch->address) {
        return false;
    }

    u32 first = (branch->branch_target - function_address) / 4u;
    for (u32 i = first; i <= branch_index; ++i) {
        if (insts[i].op == PPC_OP_MFTB ||
            (insts[i].op == PPC_OP_MFSPR &&
             (insts[i].spr == 268 || insts[i].spr == 269))) {
            return false;
        }
    }
    return true;
}

// ALU ops and integer loads/stores can't change MSR (no exceptions taken inline, no calls
// that return), so an FP-available check before them still holds after them.
bool c_inst_preserves_msr(const PPCInst* inst) {
    return instruction_is_pc_transparent(inst) || instruction_is_int_memory(inst);
}

u8 c_cr_writes(const PPCInst* inst) {
    switch (inst->op) {
    case PPC_OP_CMPI: case PPC_OP_CMPLI: case PPC_OP_CMP: case PPC_OP_CMPL:
    case PPC_OP_FCMPU: case PPC_OP_FCMPO:
    case PPC_OP_PS_CMPU0: case PPC_OP_PS_CMPO0: case PPC_OP_PS_CMPU1: case PPC_OP_PS_CMPO1:
    case PPC_OP_MCRF:
        return (u8)(1u << inst->crfD);
    case PPC_OP_ADDIC_DOT: case PPC_OP_ANDI: case PPC_OP_ANDIS:
        return 1u;
    case PPC_OP_MTCRF: {
        u8 fields = 0;
        for (u32 f = 0; f < 8; ++f)
            fields |= (inst->crm >> (7u - f) & 1u) << f;
        return fields;
    }
    default:
        if (inst->rc && ((inst->op >= PPC_OP_ADD && inst->op <= PPC_OP_RLWIMI) ||
                         (inst->op >= PPC_OP_MULLW && inst->op <= PPC_OP_DIVWUO)))
            return 1u;
        return 0;
    }
}

u8 c_cr_touches(const PPCInst* inst) {
    switch (inst->op) {
    case PPC_OP_CRAND: case PPC_OP_CRANDC: case PPC_OP_CREQV: case PPC_OP_CRNAND:
    case PPC_OP_CRNOR: case PPC_OP_CROR: case PPC_OP_CRORC: case PPC_OP_CRXOR:
        return (u8)(1u << (inst->rD >> 2));
    case PPC_OP_STWCX:
        return 1u;
    case PPC_OP_MCRXR: case PPC_OP_MCRFS:
        return (u8)(1u << inst->crfD);
    case PPC_OP_UNKNOWN: case PPC_OP_SC: case PPC_OP_RFI:
        return 0xFFu;
    default:
        return (u8)(c_cr_writes(inst) | (inst->rc ? 3u : 0));
    }
}

u8 c_cr_reads(const PPCInst* inst) {
    if (inst->embedded_data)
        return 0;
    switch (inst->op) {
    case PPC_OP_BC: case PPC_OP_BCLR: case PPC_OP_BCCTR:
        return (inst->bo & 0x10u) ? 0 : (u8)(1u << (inst->bi >> 2));
    case PPC_OP_CRAND: case PPC_OP_CRANDC: case PPC_OP_CREQV: case PPC_OP_CRNAND:
    case PPC_OP_CRNOR: case PPC_OP_CROR: case PPC_OP_CRORC: case PPC_OP_CRXOR:
        if (inst->rA == inst->rB && (inst->op == PPC_OP_CRXOR || inst->op == PPC_OP_CREQV))
            return 0;
        return (u8)((1u << (inst->rA >> 2)) | (1u << (inst->rB >> 2)));
    case PPC_OP_MCRF:
        return (u8)(1u << inst->crfS);
    case PPC_OP_MFCR: case PPC_OP_UNKNOWN:
        return 0xFFu;
    default:
        return 0;
    }
}

static bool branch_always(const PPCInst* inst) {
    return (inst->op != PPC_OP_BC && inst->op != PPC_OP_BCLR && inst->op != PPC_OP_BCCTR) ||
           (inst->bo & 0x14u) == 0x14u;
}

static bool uses_gpr(const PPCInst* inst, u8 reg) {
    if (inst->embedded_data)
        return true;
    switch (inst->op) {
    case PPC_OP_STMW:
        return inst->rS <= reg || inst->rA == reg;
    case PPC_OP_STFD:
        return inst->rA == reg;
    case PPC_OP_STW: case PPC_OP_OR: case PPC_OP_ADDI: case PPC_OP_ADDIS: case PPC_OP_LWZ:
        return inst->rA == reg || inst->rS == reg || inst->rB == reg || inst->rD == reg;
    default:
        return true;
    }
}

static bool is_branch(const PPCInst* inst) {
    return inst->op == PPC_OP_B || inst->op == PPC_OP_BC || inst->op == PPC_OP_BCLR ||
           inst->op == PPC_OP_BCCTR || inst->op == PPC_OP_RFI || inst->op == PPC_OP_SC;
}

static bool in_prologue(const PPCInst* const* insts, u32 i) {
    for (u32 k = 0; k < 60u && i-- > 0;) {
        const PPCInst* inst = insts[i];
        if (!inst || inst->embedded_data)
            return false;
        if (inst->op == PPC_OP_STWU && inst->rA == 1)
            return true;
        if (c_cr_touches(inst) || inst->op == PPC_OP_B || inst->op == PPC_OP_BC ||
            inst->op == PPC_OP_BCLR || inst->op == PPC_OP_BCCTR)
            return false;
        ++k;
    }
    return false;
}

static u8 mfcr_reads(const PPCInst* inst, const PPCInst* next) {
    switch (next->op) {
    case PPC_OP_STW:
    case PPC_OP_STMW:
    case PPC_OP_MTSPR:
        if (next->op == PPC_OP_STMW ? next->rS > inst->rD : next->rS != inst->rD)
            return 0xFFu;
        return 0x1Cu;
    case PPC_OP_RLWINM: {
        if (next->rS != inst->rD || next->rA != inst->rD || next->mb > next->me)
            return 0xFFu;
        u8 fields = 0;
        for (u32 bit = next->mb; bit <= next->me; ++bit)
            fields |= (u8)(1u << (((bit + next->sh) & 31u) >> 2));
        return fields;
    }
    default:
        return 0xFFu;
    }
}

bool c_cr_liveness(const PPCInst* const* insts, u32 address, u32 count, u8* live_out) {
    u16* live_in = (u16*)calloc(count + 1u, sizeof(*live_in));
    u8* kind = (u8*)calloc(count + 1u, 1);
    u32* owner = (u32*)calloc(count + 1u, sizeof(*owner));
    u8* need = (u8*)calloc(count + 1u, 1);
    u8* ends = (u8*)calloc(count + 1u, 1);
    if (!live_in || !kind || !owner || !need || !ends) {
        free(live_in);
        free(kind);
        free(owner);
        free(need);
        free(ends);
        return false;
    }
#define CR_TARGET(i) ((insts[i]->branch_target - address) / 4u)
#define CR_INSIDE(i) (insts[i]->branch_target >= address && CR_TARGET(i) < count)
    for (u32 i = 0; i < count; ++i) {
        if (insts[i] && !insts[i]->embedded_data &&
            (insts[i]->op == PPC_OP_B || insts[i]->op == PPC_OP_BC) && CR_INSIDE(i))
            kind[CR_TARGET(i)] |= insts[i]->lk ? 1u : 2u;
    }
    for (u32 i = 0; i < count; ++i) {
        const PPCInst* before = i ? insts[i - 1u] : NULL;
        bool after_end = !before || before->embedded_data ||
                         (!before->lk && branch_always(before) &&
                          (before->op == PPC_OP_B || before->op == PPC_OP_BCLR ||
                           before->op == PPC_OP_BCCTR || before->op == PPC_OP_RFI));
        ends[i] = after_end;
        owner[i] = (kind[i] & 1u) || (after_end && !kind[i]) ? i : owner[i - 1u];
    }
    live_in[count] = 0xFFFFu;
    const u8 at_call = 0x1Eu;
    const u8 at_return = 0x1Cu;
    for (bool changed = true; changed;) {
        changed = false;
        for (u32 i = count; i-- > 0;) {
            const PPCInst* inst = insts[i];
            u16 out = live_in[i + 1u];
            if (!inst || inst->embedded_data) {
                u16 all = inst ? out : 0xFFFFu;
                changed |= live_in[i] != all;
                live_in[i] = all;
                live_out[i] = (u8)(all | all >> 8);
                continue;
            }
            u16 target = inst->op == PPC_OP_B || inst->op == PPC_OP_BC ?
                            (CR_INSIDE(i) ? live_in[CR_TARGET(i)] : at_call) : 0;
            bool always = branch_always(inst);
            switch (inst->op) {
            case PPC_OP_B:
            case PPC_OP_BC:
                if (inst->lk)
                    target = (u16)((target & 0xFFu) | (out & 0x1C00u));
                out = (u16)(target | (always && (!inst->lk || CR_INSIDE(i)) ? 0 : out));
                break;
            case PPC_OP_BCLR:
            case PPC_OP_BCCTR:
                if (inst->lk)
                    out |= at_call;
                else
                    out = (u16)(at_return | need[owner[i]] | (inst->op == PPC_OP_BCCTR ? at_call : 0) | (always ? 0 : out));
                break;
            case PPC_OP_RFI:
                out = at_return;
                break;
            default:
                break;
            }
            bool direct = (inst->op == PPC_OP_B || inst->op == PPC_OP_BC) && CR_INSIDE(i);
            if (direct) {
                u8* callee = &need[owner[CR_TARGET(i)]];
                u8 wanted = (u8)(*callee | (inst->lk ? (u8)live_in[i + 1u] : need[owner[i]]));
                changed |= wanted != *callee;
                *callee = wanted;
            }
            if (i + 1u < count && !ends[i + 1u] && owner[i + 1u] != owner[i] && need[owner[i]] & ~need[owner[i + 1u]]) {
                need[owner[i + 1u]] |= need[owner[i]];
                changed = true;
            }
            u16 reads = c_cr_reads(inst);
            if (inst->op == PPC_OP_MFCR && i + 1u < count && insts[i + 1u]) {
                u32 n = i + 1u;
                while (n < i + 40u && n + 1u < count && insts[n + 1u] && !uses_gpr(insts[n], inst->rD) &&
                       !is_branch(insts[n]))
                    ++n;
                reads = uses_gpr(insts[n], inst->rD) && !is_branch(insts[n]) ?
                            mfcr_reads(inst, insts[n]) : 0xFFu;
                if (insts[n]->op != PPC_OP_MTSPR && reads == 0x1Cu && !in_prologue(insts, i))
                    reads = 0xFFu;
                if (reads == 0xFFu)
                    reads = 0xFF00u;
            }
            u16 kept = (u16)(0xFFFFu ^ c_cr_writes(inst) * 0x0101u);
            u16 in = (u16)(reads | (out & kept));
            changed |= in != live_in[i] || (u8)(out | out >> 8) != live_out[i];
            live_in[i] = in;
            live_out[i] = (u8)(out | out >> 8);
        }
    }
#undef CR_TARGET
#undef CR_INSIDE
    if (getenv("DOLRECOMP_CR_STATS")) {
        u32 defs = 0, dead = 0;
        for (u32 i = 0; i < count; ++i) {
            u8 w = insts[i] && !insts[i]->embedded_data ? c_cr_writes(insts[i]) : 0;
            defs += w != 0;
            dead += w != 0 && (w & live_out[i]) == 0;
        }
        fprintf(stderr, "cr: compares=%u never read=%u\n", defs, dead);
        for (u32 i = 0; i < count; ++i) {
            const PPCInst* inst = insts[i];
            if (!inst || inst->embedded_data)
                continue;
            if (owner[i] == i && !kind[i] && (live_in[i] & 0xFFu & ~at_call))
                fprintf(stderr, "cr: %08X is entered with %02x read\n", address + i * 4u, live_in[i] & 0xFFu & ~at_call);
            if (inst->lk && !((inst->op == PPC_OP_B || inst->op == PPC_OP_BC) &&
                              inst->branch_target >= address &&
                              (inst->branch_target - address) / 4u < count) &&
                (live_in[i + 1u] & 0xFFu & ~at_return))
                fprintf(stderr, "cr: %08X reads %02x after a call\n", address + i * 4u, live_in[i + 1u] & 0xFFu & ~at_return);
        }
    }
    free(live_in);
    free(kind);
    free(owner);
    free(need);
    free(ends);
    return true;
}

static const u8* s_cr_live;
static u32 s_cr_address;
static u32 s_cr_count;

void c_function_cfg_set_cr_live(const u8* live_out, u32 address, u32 count) {
    s_cr_live = live_out;
    s_cr_address = address;
    s_cr_count = live_out ? count : 0;
}

u8 c_cr_live_after(u32 address) {
    u32 index = (address - s_cr_address) / 4u;
    return address >= s_cr_address && index < s_cr_count ? s_cr_live[index] : 0xFFu;
}
