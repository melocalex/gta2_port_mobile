// Unaligned-access fixup for MIPS (original code). The decompiled game reads and writes packed file formats through
// casts like *reinterpret_cast<u32*>(bytePointer); x86 does not care, MIPS raises SIGBUS (qemu-user and some kernels).
// This is the same job the Linux kernel's unaligned.c does: decode the faulting load/store, perform it bytewise,
// step over it (including a faulting delay slot, by evaluating the branch). It is a safety net and a profiler: every
// site is counted, and the report at exit lists the hottest ones to be fixed in source (see LOG.md).
//
// Handled: lw lh lhu sw sh (integer). Not handled (reported as a crash): FPU loads/stores, lwl/lwr pairs are never faulting.
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ucontext.h>

namespace
{
struct Site
{
    uint32_t pc;
    uint32_t addrAlign; // alignment of the failing address (1 or 2)
    uint64_t count;
};
Site gSites[512];
int gSiteCount = 0;
uint64_t gTotal = 0;
uint64_t gLost = 0;

inline uint32_t Rd8(uint32_t a)
{
    return *reinterpret_cast<volatile const uint8_t*>(a);
}
inline void Wr8(uint32_t a, uint32_t v)
{
    *reinterpret_cast<volatile uint8_t*>(a) = static_cast<uint8_t>(v);
}

void Count(uint32_t pc, uint32_t addr)
{
    ++gTotal;
    for (int i = 0; i < gSiteCount; ++i)
    {
        if (gSites[i].pc == pc)
        {
            gSites[i].count++;
            return;
        }
    }
    if (gSiteCount < 512)
    {
        gSites[gSiteCount++] = {pc, (addr & 1) ? 1u : 2u, 1};
    }
    else
    {
        ++gLost;
    }
}

// Emulate one integer load/store. Returns false when the instruction is not one we handle.
bool Emulate(uint32_t insn, greg_t* r)
{
    const uint32_t op = insn >> 26, rs = (insn >> 21) & 31, rt = (insn >> 16) & 31;
    const int32_t imm = static_cast<int16_t>(insn & 0xFFFF);
    const uint32_t ea = static_cast<uint32_t>(r[rs]) + static_cast<uint32_t>(imm);
    switch (op)
    {
        case 0x23: // lw
            if (rt)
            {
                r[rt] = static_cast<greg_t>(Rd8(ea) | (Rd8(ea + 1) << 8) | (Rd8(ea + 2) << 16) | (Rd8(ea + 3) << 24));
            }
            return true;
        case 0x21: // lh
            if (rt)
            {
                r[rt] = static_cast<greg_t>(static_cast<int16_t>(Rd8(ea) | (Rd8(ea + 1) << 8)));
            }
            return true;
        case 0x25: // lhu
            if (rt)
            {
                r[rt] = static_cast<greg_t>(Rd8(ea) | (Rd8(ea + 1) << 8));
            }
            return true;
        case 0x2B: // sw
        {
            const uint32_t v = static_cast<uint32_t>(r[rt]);
            Wr8(ea, v);
            Wr8(ea + 1, v >> 8);
            Wr8(ea + 2, v >> 16);
            Wr8(ea + 3, v >> 24);
            return true;
        }
        case 0x29: // sh
        {
            const uint32_t v = static_cast<uint32_t>(r[rt]);
            Wr8(ea, v);
            Wr8(ea + 1, v >> 8);
            return true;
        }
    }
    return false;
}

// Is the instruction at pc a branch or jump (so the faulting instruction is in its delay slot)? If so, compute where
// execution continues after the delay slot. fpcsr is the FPU control/status register (for bc1t/bc1f).
bool IsBranch(uint32_t insn)
{
    const uint32_t op = insn >> 26;
    if (op == 0x00)
    {
        const uint32_t fn = insn & 63;
        return fn == 0x08 || fn == 0x09; // jr, jalr
    }
    if (op == 0x01)
    {
        return true; // REGIMM branches
    }
    if (op == 0x11 && ((insn >> 21) & 31) == 8)
    {
        return true; // bc1f / bc1t
    }
    return op == 0x02 || op == 0x03 || (op >= 0x04 && op <= 0x07) || (op >= 0x14 && op <= 0x17);
}

uint32_t BranchTarget(uint32_t pc, uint32_t insn, greg_t* r, uint32_t fpcsr)
{
    const uint32_t op = insn >> 26, rs = (insn >> 21) & 31, rt = (insn >> 16) & 31;
    const int32_t off = static_cast<int16_t>(insn & 0xFFFF) * 4;
    const uint32_t taken = pc + 4 + static_cast<uint32_t>(off), skip = pc + 8;
    const int32_t a = static_cast<int32_t>(r[rs]), b = static_cast<int32_t>(r[rt]);
    switch (op)
    {
        case 0x00:
        {
            const uint32_t target = static_cast<uint32_t>(r[rs]); // read before the link register is written
            if ((insn & 63) == 0x09 && ((insn >> 11) & 31))
            {
                r[(insn >> 11) & 31] = static_cast<greg_t>(pc + 8);
            }
            return target;
        }
        case 0x02:
            return ((pc + 4) & 0xF0000000u) | ((insn & 0x03FFFFFFu) << 2);
        case 0x03:
            r[31] = static_cast<greg_t>(pc + 8);
            return ((pc + 4) & 0xF0000000u) | ((insn & 0x03FFFFFFu) << 2);
        case 0x04:
        case 0x14:
            return a == b ? taken : skip;
        case 0x05:
        case 0x15:
            return a != b ? taken : skip;
        case 0x06:
        case 0x16:
            return a <= 0 ? taken : skip;
        case 0x07:
        case 0x17:
            return a > 0 ? taken : skip;
        case 0x01:
            switch (rt)
            {
                case 0x00:
                case 0x02:
                    return a < 0 ? taken : skip;
                case 0x01:
                case 0x03:
                    return a >= 0 ? taken : skip;
                case 0x10:
                    r[31] = static_cast<greg_t>(pc + 8);
                    return a < 0 ? taken : skip;
                case 0x11:
                    r[31] = static_cast<greg_t>(pc + 8);
                    return a >= 0 ? taken : skip;
            }
            return skip;
        case 0x11:
        {
            const bool cc = (fpcsr >> 23) & 1; // condition code 0
            const bool wantTrue = (rt & 1) != 0;
            return cc == wantTrue ? taken : skip;
        }
    }
    return skip;
}
} // namespace

// Returns true if the fault was an unaligned integer access that has been emulated (the context is advanced).
bool Port_FixupUnaligned(const siginfo_t* info, ucontext_t* uc)
{
    if (info->si_code != BUS_ADRALN)
    {
        return false;
    }
    greg_t* r = uc->uc_mcontext.gregs;
    const uint32_t pc = static_cast<uint32_t>(uc->uc_mcontext.pc);
    const uint32_t insn = *reinterpret_cast<const uint32_t*>(pc);
    if (IsBranch(insn))
    {
        const uint32_t slot = *reinterpret_cast<const uint32_t*>(pc + 4);
        // evaluate the branch first (it reads registers before the delay slot runs), then the slot
        const uint32_t next = BranchTarget(pc, insn, r, uc->uc_mcontext.fpc_csr);
        if (!Emulate(slot, r))
        {
            return false;
        }
        Count(pc + 4, reinterpret_cast<uintptr_t>(info->si_addr));
        uc->uc_mcontext.pc = static_cast<greg_t>(next);
        return true;
    }
    if (!Emulate(insn, r))
    {
        return false;
    }
    Count(pc, reinterpret_cast<uintptr_t>(info->si_addr));
    uc->uc_mcontext.pc = static_cast<greg_t>(pc + 4);
    return true;
}

void Port_UnalignedReport(FILE* f)
{
    if (!gTotal)
    {
        fprintf(f, "[unaligned] none\n");
        return;
    }
    fprintf(f, "[unaligned] %llu fixups at %d sites (%llu not tracked); hottest first:\n", static_cast<unsigned long long>(gTotal), gSiteCount,
            static_cast<unsigned long long>(gLost));
    bool used[512] = {};
    for (int n = 0; n < 24 && n < gSiteCount; ++n)
    {
        int best = -1;
        for (int i = 0; i < gSiteCount; ++i)
        {
            if (!used[i] && (best < 0 || gSites[i].count > gSites[best].count))
            {
                best = i;
            }
        }
        used[best] = true;
        fprintf(f, "  pc=%08x  %llu\n", gSites[best].pc, static_cast<unsigned long long>(gSites[best].count));
    }
}
