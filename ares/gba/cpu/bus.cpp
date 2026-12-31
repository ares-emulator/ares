auto CPU::sleep() -> void {
  if(!dmac.step()) {
    ARM7TDMI::irq = irq.synchronizer;
    prefetchStep(1);
  }
}

auto CPU::fetchROM(u32 mode, n32 address) -> n32 {
  if(mode & Word) {
    n32 word = 0;
    word |= (n16)fetchROM(Half, address & ~2) <<  0;
    word |= (n16)fetchROM(Half, address |  2) << 16;
    return word;
  }

  n16 half;
  if((address & 0x1fffe) && address == prefetch.addr && (!prefetch.empty() || prefetch.ahead)) {
    half = prefetchRead();
  } else {
    prefetchSync(address);
    half = readROM<false>(Half, address);
  }
  return half << 0 | half << 16;
}

template <bool IsDMA, bool UseDebugger>
inline auto CPU::getBus(u32 mode, n32 address) -> n32 {
  if constexpr(!UseDebugger) context.romAccess = false;
  u32 word = mdr;

  if(memory.biosSwap && address < 0x0400'0000) address ^= 0x0200'0000;

  switch(address >> 24) {

  case 0x00: case 0x01:
    if constexpr(!UseDebugger) prefetchStep(1);
    word = bios.read(mode, address);
    break;

  case 0x02:
    if(memory.ewram) word = readEWRAM<UseDebugger>(mode, address);
    else word = readIWRAM<UseDebugger>(mode, address);
    break;

  case 0x03: word = readIWRAM<UseDebugger>(mode, address); break;

  case 0x04:
    if constexpr(!UseDebugger) prefetchStep(1);
         if((address & 0xffff'fc00) == 0x0400'0000) word = bus.io[address & 0x3ff]->readIO(mode, address);
    else if((address & 0xff00'fffc) == 0x0400'0800) word = ((IO*)this)->readIO(mode, 0x0400'0800 | (address & 3));
    break;

  case 0x05: word = readPRAM<UseDebugger>(mode, address); break;
  case 0x06: word = readVRAM<UseDebugger>(mode, address); break;
  case 0x07: word = readOAM<UseDebugger>(mode, address); break;

  case 0x08: case 0x09: case 0x0a: case 0x0b: case 0x0c: case 0x0d:
    if constexpr(UseDebugger) return readROM<true>(mode, address);
    context.burstActive = checkBurst<IsDMA>(mode);
    context.romAccess = true;
    if(mode & Prefetch && !(mode & Word && address & 3)) {
      n32 clock = context.clock;
      word = fetchROM(mode, address);
      if(clock == context.clock) prefetchStep(1);  //ensure fetches always take at least 1 cycle
    } else {
      if constexpr(IsDMA) dmac.romBurst = true;
      prefetchReset();
      word = readROM<false>(mode, address);
    }
    break;

  case 0x0e: case 0x0f:
    if constexpr(!UseDebugger) prefetchReset();
    if constexpr(!UseDebugger) step(waitCartridge(address, false));
    word = cartridge.readBackup(address);
    word |= word << 8;
    word |= word << 16;
    break;

  default:
    if constexpr(!UseDebugger) prefetchStep(1);
    break;

  }

  if(auto result = platform->cheat(address)) return *result;
  if constexpr(!UseDebugger) mdr = word;
  if(mode & Word) address &= ~3;
  if(mode & Half) address &= ~1;
  return word >> (8 * (address & 3));
}

auto CPU::get(u32 mode, n32 address) -> n32 {
  dmac.runPending();
  ARM7TDMI::irq = irq.synchronizer;
  u32 word = getBus<false, false>(mode, address);
  if(!context.romAccess) cartridge.mrom.burst = false;
  return word;
}

auto CPU::getDMA(u32 mode, n32 address) -> n32 {
  return getBus<true, false>(mode, address);
}

auto CPU::getDebugger(u32 mode, n32 address) -> n32 {
  return getBus<false, true>(mode, address);
}

template <bool IsDMA>
auto CPU::setBus(u32 mode, n32 address, n32 word) -> void {
  context.romAccess = false;

  if(memory.biosSwap && address < 0x0400'0000) address ^= 0x0200'0000;

  mdr = word;

  switch(address >> 24) {

  case 0x00: case 0x01:
    prefetchStep(1);
    bios.write(mode, address, word);
    break;

  case 0x02:
    if(memory.ewram) writeEWRAM(mode, address, word);
    else writeIWRAM(mode, address, word);
    break;

  case 0x03: writeIWRAM(mode, address, word); break;

  case 0x04:
    prefetchStep(1);
         if((address & 0xffff'fc00) == 0x0400'0000) bus.io[address & 0x3ff]->writeIO(mode, address, word);
    else if((address & 0xff00'fffc) == 0x0400'0800) ((IO*)this)->writeIO(mode, 0x0400'0800 | (address & 3), word);
    break;

  case 0x05: writePRAM(mode, address, word); break;
  case 0x06: writeVRAM(mode, address, word); break;
  case 0x07: writeOAM(mode, address, word); break;

  case 0x08: case 0x09: case 0x0a: case 0x0b: case 0x0c: case 0x0d:
    context.burstActive = checkBurst<IsDMA>(mode);
    context.romAccess = true;
    if constexpr(IsDMA) dmac.romBurst = true;
    prefetchReset();
    writeROM(mode, address, word);
    break;

  case 0x0e: case 0x0f:
    prefetchReset();
    step(waitCartridge(address, false));
    if(mode & Word) word >>= 8 * (address & 3);
    if(mode & Half) word >>= 8 * (address & 1);
    cartridge.writeBackup(address, word);
    break;

  default:
    prefetchStep(1);
    break;

  }
}

auto CPU::set(u32 mode, n32 address, n32 word) -> void {
  dmac.runPending();
  ARM7TDMI::irq = irq.synchronizer;
  setBus<false>(mode, address, word);
  if(!context.romAccess) cartridge.mrom.burst = false;
}

auto CPU::setDMA(u32 mode, n32 address, n32 word) -> void {
  setBus<true>(mode, address, word);
}

auto CPU::lock() -> void {
  dmac.runPending();
  context.busLocked = true;
}

auto CPU::unlock() -> void {
  context.busLocked = false;
}

auto CPU::waitCartridge(n32 address, bool sequential) -> u32 {
  static u32 timings[] = {5, 4, 3, 9};
  u32 n = timings[wait.nwait[address >> 25 & 3]];
  u32 s = wait.swait[address >> 25 & 3];

  switch(address & 0x0e00'0000) {
  case 0x0800'0000: s = s ? 2 : 3; break;
  case 0x0a00'0000: s = s ? 2 : 5; break;
  case 0x0c00'0000: s = s ? 2 : 9; break;
  case 0x0e00'0000: s = n; break;
  }

  u32 clocks = sequential ? s : n;
  return clocks;
}

template <bool IsDMA>
auto CPU::checkBurst(u32 mode) -> bool {
  //check whether burst transfer is in progress
  if(cartridge.mrom.burst == false) return false;
  if constexpr(IsDMA) return dmac.romBurst;
  return !ARM7TDMI::nonsequential;
}
