#include "core/nes.h"
#include <algorithm>
#include <cstring>

void Nes::reset() {
    std::memset(ram, 0, sizeof ram);
    ppu.reset();
    cpu.reset();
    strobe = false; padShift = 0; dmaStall = 0;
}

void Nes::cloneFrom(const Nes& src, bool lite) {
    std::memcpy(ram, src.ram, sizeof ram);
    cart = src.cart;                                  // (vectors and MMC1 registers; the PPU keeps pointing at our own `cart`)
    cpu.copyStateFrom(src.cpu);
    ppu.copyStateFrom(src.ppu);
    ppu.lite = lite; ppu.unlimitedSprites = false; ppu.smoothV = false;
    pad1 = src.pad1; strobe = src.strobe; padShift = src.padShift; dmaStall = src.dmaStall;
    lagFree = src.lagFree; lagCycles = 0;
}

void Nes::runFrame() {
    ppu.frameReady = false;
    lagCycles = 0;
    while (!ppu.frameReady) {
        if (lagFree && cpu.inNmi() && ppu.nearVblank() && lagCycles < kLagBudget) {
            int c = cpu.step();                  // the handler is still working when vblank is due: it gets the time, the PPU waits
            if (dmaStall) { c += dmaStall; dmaStall = 0; }
            lagCycles += c;
            continue;
        }
        if (spinSkip && ppu.lite && !cpu.nmiWaiting() && !dmaStall && !ppu.nmiOut && cpu.pc >= 0x8000 && trySpinSkip()) continue;
        if (idleSkip && ppu.lite && !cpu.inNmi() && !cpu.nmiWaiting() && !dmaStall && cpu.pc >= 0x8000) {
            const int jmps = (ppu.dotsToVblank() - kIdleMarginDots) / 9;       // (a JMP abs is 3 cycles = 9 dots)
            if (jmps > 0 && cpuRead(cpu.pc) == 0x4C && cpuRead((uint16_t)(cpu.pc + 1)) == (cpu.pc & 0xFF) && cpuRead((uint16_t)(cpu.pc + 2)) == (cpu.pc >> 8)) {
                cpu.addCycles(3ull * jmps); ppu.step(9 * jmps);
                continue;
            }
        }
        int cycles = cpu.step();
        if (dmaStall) { cycles += dmaStall; dmaStall = 0; }
        ppu.step(cycles * 3);
        if (ppu.nmiOut) { ppu.nmiOut = false; cpu.requestNmi(); }
    }
}

bool Nes::trySpinSkip() {
    const uint16_t pc = cpu.pc;
    if (cpuRead(pc) != 0xAD || cpuRead((uint16_t)(pc + 1)) != 0x02 || cpuRead((uint16_t)(pc + 2)) != 0x20 || cpuRead((uint16_t)(pc + 3)) != 0x29 || cpuRead((uint16_t)(pc + 4)) != 0x40) return false;
    const uint8_t branch = cpuRead((uint16_t)(pc + 5));
    if ((branch != 0xF0 && branch != 0xD0) || cpuRead((uint16_t)(pc + 6)) != 0xF9) return false;     // LDA $2002 / AND #$40 / BEQ|BNE back to the LDA
    const bool untilSet = branch == 0xF0;                          // BEQ: loops while the sprite-0 flag is clear
    const bool flag = (ppu.status & 0x40) != 0;
    const int iterCycles = 4 + 2 + 3 + ((((pc + 7) ^ pc) & 0xFF00) ? 1 : 0);     // (a taken branch to another page costs one more)
    const int iterDots = iterCycles * 3;
    int avail;                                                     // dots that can pass without the flag changing (and without a line start or the vblank edge)
    if (untilSet) {                                                // the hit comes on a visible line: stay inside this line and short of the hit's dot
        if (flag || ppu.scanline >= 240 || ppu.cycle < 2) return false;       // (dot 1 of a line works out where its hit will be: wait for that)
        avail = 336 - ppu.cycle;
        if (ppu.spriteHitDot() >= 0) avail = std::min(avail, ppu.spriteHitDot() - ppu.cycle);
    } else {                                                       // BNE: the flag is cleared by the pre-render line: wait inside vblank, short of it
        if (!flag || ppu.scanline < 242 || ppu.scanline > 260) return false;
        avail = (261 - ppu.scanline) * 341 - ppu.cycle;
    }
    const int iters = (avail - kSpinMarginIters * iterDots) / iterDots;
    if (iters < 2) return false;
    ppu.readReg(0x2002);                                           // (the first pass's read: clears the vblank flag and the write toggle; the rest change nothing)
    cpu.skipLoop(untilSet ? 0x00 : 0x40, (uint64_t)iters * iterCycles);
    ppu.step(iters * iterDots);
    return true;
}

uint8_t Nes::cpuRead(uint16_t addr) {
    if (addr < 0x2000) return ram[addr & 0x7FF];
    if (addr < 0x4000) return ppu.readReg(addr);
    if (addr == 0x4016) {
        if (strobe) padShift = pad1;
        uint8_t bit = padShift & 1;
        padShift = (padShift >> 1) | 0x80;      // after 8 reads the real hardware returns 1s
        return bit | 0x40;
    }
    if (addr < 0x6000) return 0;                 // APU / unmapped: silent for now
    return cart.cpuRead(addr);
}

void Nes::cpuWrite(uint16_t addr, uint8_t v) {
    if (addr < 0x2000) { ram[addr & 0x7FF] = v; return; }
    if (addr < 0x4000) { ppu.writeReg(addr, v); return; }
    if (addr == 0x4014) {                        // OAM DMA
        uint16_t base = (uint16_t)v << 8;
        for (int i = 0; i < 256; i++) ppu.writeOam(cpuRead(base + i));
        dmaStall = 513 + (int)(cpu.totalCycles & 1);
        return;
    }
    if (addr == 0x4016) {
        bool newStrobe = v & 1;
        if (strobe && !newStrobe) padShift = pad1;
        strobe = newStrobe;
        if (strobe) padShift = pad1;
        return;
    }
    if (addr < 0x6000) return;                   // APU registers: ignored until sound milestone
    cart.cpuWrite(addr, v);
}
