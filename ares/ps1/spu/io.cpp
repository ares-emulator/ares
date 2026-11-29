auto SPU::canReadDMA() -> bool {
  return transfer.mode == 3 && transfer.request && !fifo.empty();
}

auto SPU::canWriteDMA() -> bool {
  return transfer.mode == 2 && transfer.request && !fifo.full();
}

auto SPU::testIRQ(u32 address) -> void {
  if(irq.enable && irq.address == u16(address >> 3)) {
    if(irq.flag) return;
    irq.flag = 1;
    interrupt.raise(Interrupt::SPU);
  }
}

auto SPU::readRAM(u32 address) -> u16 {
  testIRQ(address);
  return ram.readHalf(address);
}

auto SPU::writeRAM(u32 address, u16 data) -> void {
  testIRQ(address);
  return ram.writeHalf(address, data);
}

auto SPU::readDMA() -> u32 {
  while(fifo.empty() && transfer.mode == 3 && !scheduler.synchronizing()) dma.step(16);
  if(fifo.empty()) fifoReadBlock();
  n32    data = fifo.read(0) <<  0;
  data |= fifo.read(0) << 16;
  if(fifo.empty()) transfer.request = 0;
  return data;
}

auto SPU::writeDMA(u32 data) -> void {
  while(fifo.full() && transfer.mode == 2 && !scheduler.synchronizing()) dma.step(16);
  if(fifo.full()) fifoWriteBlock();
  fifo.write(data >>  0);
  fifo.write(data >> 16);
  if(fifo.full()) transfer.request = 0;
}

auto SPU::readByte(u32 address) -> u32 {
  n32 data;
  debug(unhandled, "SPU::readByte(", hex(address, 8L), ") -> ", hex(data, 2L));
  return data;
}

auto SPU::readHalf(u32 address) -> u32 {
  n16 data = 0;

  u8 v = address >> 4 & 31;

  //volume left
  if((address & 0x1fff'fe0f) == 0x1f80'1c00 && v < 24) {
    data.bit( 0,14) = voice[v].volume[0].level;
    data.bit(15)    = voice[v].volume[0].sweep;
    return data;
  }

  //volume right
  if((address & 0x1fff'fe0f) == 0x1f80'1c02 && v < 24) {
    data.bit( 0,14) = voice[v].volume[1].level;
    data.bit(15)    = voice[v].volume[1].sweep;
    return data;
  }

  //ADPCM sample rate
  if((address & 0x1fff'fe0f) == 0x1f80'1c04 && v < 24) {
    data.bit(0,15) = voice[v].adpcm.sampleRate;
    return data;
  }

  //ADPCM start address
  if((address & 0x1fff'fe0f) == 0x1f80'1c06 && v < 24) {
    data.bit(0,15) = voice[v].adpcm.startAddress >> 3;
    return data;
  }

  //ADSR
  if((address & 0x1fff'fe0f) == 0x1f80'1c08 && v < 24) {
    data.bit( 0, 3) = voice[v].sustain.level;
    data.bit( 4, 7) = voice[v].decay.rate;
    data.bit( 8,14) = voice[v].attack.rate;
    data.bit(15)    = voice[v].attack.exponential;
    return data;
  }

  //ADSR
  if((address & 0x1fff'fe0f) == 0x1f80'1c0a && v < 24) {
    data.bit( 0, 4) = voice[v].release.rate;
    data.bit( 5)    = voice[v].release.exponential;
    data.bit( 6,12) = voice[v].sustain.rate;
    data.bit(13)    = voice[v].sustain.unknown;
    data.bit(14)    = voice[v].sustain.decrease;
    data.bit(15)    = voice[v].sustain.exponential;
    return data;
  }

  //current ADSR volume
  if((address & 0x1fff'fe0f) == 0x1f80'1c0c && v < 24) {
    data.bit(0,15) = voice[v].adsr.volume;
    return data;
  }

  //ADPCM repeat address
  if((address & 0x1fff'fe0f) == 0x1f80'1c0e && v < 24) {
    data.bit(0,15) = voice[v].adpcm.repeatAddress >> 3;
    return data;
  }

  //main volume left
  if(address == 0x1f80'1d80) {
    data.bit( 0,14) = volume[0].level;
    data.bit(15)    = volume[0].sweep;
    return data;
  }

  //main volume right
  if(address == 0x1f80'1d82) {
    data.bit( 0,14) = volume[1].level;
    data.bit(15)    = volume[1].sweep;
    return data;
  }

  //vLOUT
  if(address == 0x1f80'1d84) {
    data.bit(0,15) = reverb.vLOUT;
    return data;
  }

  //vROUT
  if(address == 0x1f80'1d86) {
    data.bit(0,15) = reverb.vROUT;
    return data;
  }

  //KON
  if(address == 0x1f80'1d88) {
    for(u32 v : range(16)) data.bit(v) = voice[v].kon;
    return data;
  }
  if(address == 0x1f80'1d8a) {
    for(u32 v : range( 8)) data.bit(v) = voice[v + 16].kon;
    return data;
  }

  //KOFF
  if(address == 0x1f80'1d8c) {
    for(u32 v : range(16)) data.bit(v) = voice[v].koff;
    return data;
  }
  if(address == 0x1f80'1d8e) {
    for(u32 v : range( 8)) data.bit(v) = voice[v + 16].koff;
    return data;
  }

  //PMON
  if(address == 0x1f80'1d90) {
    for(u32 v : range(16)) data.bit(v) = voice[v].pmon;
    return data;
  }
  if(address == 0x1f80'1d92) {
    for(u32 v : range( 8)) data.bit(v) = voice[v + 16].pmon;
    return data;
  }

  //NON
  if(address == 0x1f80'1d94) {
    for(u32 v : range(16)) data.bit(v) = voice[v].non;
    return data;
  }
  if(address == 0x1f80'1d96) {
    data.bit(8,15) = noise.enableUnused;
    for(u32 v : range( 8)) data.bit(v) = voice[v + 16].non;
    return data;
  }

  //EON
  if(address == 0x1f80'1d98) {
    for(u32 v : range(16)) data.bit(v) = voice[v].eon;
    return data;
  }
  if(address == 0x1f80'1d9a) {
    for(u32 v : range( 8)) data.bit(v) = voice[v + 16].eon;
    return data;
  }

  //ENDX
  if(address == 0x1f80'1d9c) {
    for(u32 v : range(16)) data.bit(v) = voice[v].endx;
    return data;
  }
  if(address == 0x1f80'1d9e) {
    for(u32 v : range( 8)) data.bit(v) = voice[v + 16].endx;
    return data;
  }

  //mBASE
  if(address == 0x1f80'1da2) {
    data.bit(0,15) = reverb.mBASE;
    return data;
  }

  //RAM IRQ address
  if(address == 0x1f80'1da4) {
    data.bit(0,15) = irq.address;
    return data;
  }

  //RAM transfer address
  if(address == 0x1f80'1da6) {
    data.bit(0,15) = transfer.address;
    return data;
  }

  //RAM transfer data
  if(address == 0x1f80'1da8) {
    debug(unimplemented, "SPU::readHalf(): read from write-only register SPUDATA");
    return data;
  }

  //SPUCNT
  if(address == 0x1f80'1daa) {
    data.bit( 0)    = cdaudio.enable;
    data.bit( 1)    = external.enable;
    data.bit( 2)    = cdaudio.reverb;
    data.bit( 3)    = external.reverb;
    data.bit( 4, 5) = transfer.mode;
    data.bit( 6)    = irq.enable;
    data.bit( 7)    = reverb.enable;
    data.bit( 8, 9) = noise.step;
    data.bit(10,13) = noise.shift;
    data.bit(14)    = master.unmute;
    data.bit(15)    = master.enable;
    return data;
  }

  //SPURAMCNT
  if(address == 0x1f80'1dac) {
    data.bit(0)    = transfer.unknown_0;
    data.bit(1,3)  = transfer.type;
    data.bit(4,15) = transfer.unknown_4_15;
    return data;
  }

  //SPUSTAT
  if(address == 0x1f80'1dae) {
    data.bit( 0)    = cdaudio.enable;
    data.bit( 1)    = external.enable;
    data.bit( 2)    = cdaudio.reverb;
    data.bit( 3)    = external.reverb;
    data.bit( 4, 5) = transfer.mode;
    data.bit( 6)    = irq.flag;
    data.bit( 7)    = canReadDMA() || canWriteDMA();
    data.bit( 8)    = canWriteDMA();
    data.bit( 9)    = canReadDMA();
    data.bit(10)    = (transfer.mode == 2 && !fifo.empty())
                   || (transfer.mode == 3 && !fifo.full());
    data.bit(11)    = capture.address.bit(9);  //in second-half of capture buffer
    return data;
  }

  //CD audio volume left
  if(address == 0x1f80'1db0) {
    data.bit(0,15) = cdaudio.volume[0];
    return data;
  }

  //CD audio volume right
  if(address == 0x1f80'1db2) {
    data.bit(0,15) = cdaudio.volume[1];
    return data;
  }

  //external volume left
  if(address == 0x1f80'1db4) {
    data.bit(0,15) = external.volume[0];
    return data;
  }

  //external volume right
  if(address == 0x1f80'1db6) {
    data.bit(0,15) = external.volume[1];
    return data;
  }

  //current volume left
  if(address == 0x1f80'1db8) {
    data.bit(0,15) = current.volume[0];
    return data;
  }

  //current volume right
  if(address == 0x1f80'1dba) {
    data.bit(0,15) = current.volume[1];
    return data;
  }

  if(address >= 0x1f80'1dbc && address <= 0x1f80'1dbf) return unknown1dbc[address - 0x1f80'1dbc >> 1];

  //dAPF1
  if(address == 0x1f80'1dc0) {
    data.bit(0,15) = reverb.FB_SRC_A;
    return data;
  }

  //dAPF2
  if(address == 0x1f80'1dc2) {
    data.bit(0,15) = reverb.FB_SRC_B;
    return data;
  }

  //vIIR
  if(address == 0x1f80'1dc4) {
    data.bit(0,15) = reverb.IIR_ALPHA;
    return data;
  }

  //vCOMB1
  if(address == 0x1f80'1dc6) {
    data.bit(0,15) = reverb.ACC_COEF_A;
    return data;
  }

  //vCOMB2
  if(address == 0x1f80'1dc8) {
    data.bit(0,15) = reverb.ACC_COEF_B;
    return data;
  }

  //vCOMB3
  if(address == 0x1f80'1dca) {
    data.bit(0,15) = reverb.ACC_COEF_C;
    return data;
  }

  //vCOMB4
  if(address == 0x1f80'1dcc) {
    data.bit(0,15) = reverb.ACC_COEF_D;
    return data;
  }

  //vWALL
  if(address == 0x1f80'1dce) {
    data.bit(0,15) = reverb.IIR_COEF;
    return data;
  }

  //vAPF1
  if(address == 0x1f80'1dd0) {
    data.bit(0,15) = reverb.FB_ALPHA;
    return data;
  }

  //vAPF2
  if(address == 0x1f80'1dd2) {
    data.bit(0,15) = reverb.FB_X;
    return data;
  }

  //mLSAME
  if(address == 0x1f80'1dd4) {
    data.bit(0,15) = reverb.IIR_DEST_A0;
    return data;
  }

  //mRSAME
  if(address == 0x1f80'1dd6) {
    data.bit(0,15) = reverb.IIR_DEST_A1;
    return data;
  }

  //mLCOMB1
  if(address == 0x1f80'1dd8) {
    data.bit(0,15) = reverb.ACC_SRC_A0;
    return data;
  }

  //mRCOMB1
  if(address == 0x1f80'1dda) {
    data.bit(0,15) = reverb.ACC_SRC_A1;
    return data;
  }

  //mLCOMB2
  if(address == 0x1f80'1ddc) {
    data.bit(0,15) = reverb.ACC_SRC_B0;
    return data;
  }

  //mRCOMB2
  if(address == 0x1f80'1dde) {
    data.bit(0,15) = reverb.ACC_SRC_B1;
    return data;
  }

  //dLSAME
  if(address == 0x1f80'1de0) {
    data.bit(0,15) = reverb.IIR_SRC_A0;
    return data;
  }

  //dRSAME
  if(address == 0x1f80'1de2) {
    data.bit(0,15) = reverb.IIR_SRC_A1;
    return data;
  }

  //mLDIFF
  if(address == 0x1f80'1de4) {
    data.bit(0,15) = reverb.IIR_DEST_B0;
    return data;
  }

  //mRDIFF
  if(address == 0x1f80'1de6) {
    data.bit(0,15) = reverb.IIR_DEST_B1;
    return data;
  }

  //mLCOMB3
  if(address == 0x1f80'1de8) {
    data.bit(0,15) = reverb.ACC_SRC_C0;
    return data;
  }

  //mRCOMB3
  if(address == 0x1f80'1dea) {
    data.bit(0,15) = reverb.ACC_SRC_C1;
    return data;
  }

  //mLCOMB4
  if(address == 0x1f80'1dec) {
    data.bit(0,15) = reverb.ACC_SRC_D0;
    return data;
  }

  //mRCOMB4
  if(address == 0x1f80'1dee) {
    data.bit(0,15) = reverb.ACC_SRC_D1;
    return data;
  }

  //dLDIFF
  if(address == 0x1f80'1df0) {
    data.bit(0,15) = reverb.IIR_SRC_B1;  //misordered
    return data;
  }

  //dRDIFF
  if(address == 0x1f80'1df2) {
    data.bit(0,15) = reverb.IIR_SRC_B0;  //misordered
    return data;
  }

  //mLAPF1
  if(address == 0x1f80'1df4) {
    data.bit(0,15) = reverb.MIX_DEST_A0;
    return data;
  }

  //mRAPF1
  if(address == 0x1f80'1df6) {
    data.bit(0,15) = reverb.MIX_DEST_A1;
    return data;
  }

  //mLAPF2
  if(address == 0x1f80'1df8) {
    data.bit(0,15) = reverb.MIX_DEST_B0;
    return data;
  }

  //mRAPF2
  if(address == 0x1f80'1dfa) {
    data.bit(0,15) = reverb.MIX_DEST_B1;
    return data;
  }

  //vLIN
  if(address == 0x1f80'1dfc) {
    data.bit(0,15) = reverb.IN_COEF_L;
    return data;
  }

  //vRIN
  if(address == 0x1f80'1dfe) {
    data.bit(0,15) = reverb.IN_COEF_R;
    return data;
  }

  v = address >> 2 & 31;

  //current volume left
  if((address & 0x1fff'ff83) == 0x1f80'1e00 && v < 24) {
    data.bit(0,15) = voice[v].current.volume[0];
    return data;
  }

  //current volume right
  if((address & 0x1fff'ff83) == 0x1f80'1e02 && v < 24) {
    data.bit(0,15) = voice[v].current.volume[1];
    return data;
  }

  if(address >= 0x1f80'1e60 && address <= 0x1f80'1e7f) return unknown1e60[address - 0x1f80'1e60 >> 1];

  if(address >= 0x1f80'1e80 && address <= 0x1f80'1fff) return 0xffff;

  debug(unhandled, "SPU::readHalf(", hex(address, 8L), ") -> ", hex(data, 4L));
  return data;
}

auto SPU::readWord(u32 address) -> u32 {
  n32 data;
  debug(unhandled, "SPU::readWord(", hex(address, 8L), ") -> ", hex(data, 8L));
  return data;
}

auto SPU::writeByte(u32 address, u32 value) -> void {
  debug(unhandled, "SPU::writeByte(", hex(address, 8L), ", ", hex(value, 2L), ")");
}

auto SPU::writeCycle(const Memory::Interface::Cycle& cycle) -> void {
  if(cycle.size != Half) return Memory::Interface::writeCycle(cycle);

  if(cycle.byteEnable == 0b10) return;
  writeHalf(cycle.address, cycle.data);
}

auto SPU::writeHalf(u32 address, u32 value) -> void {
  n16 data = value;

  u8 v = address >> 4 & 31;

  //volume left
  if((address & 0x1fff'fe0f) == 0x1f80'1c00 && v < 24) {
    //normal
    voice[v].volume[0].level       = data.bit( 0,14);
    //sweep
    voice[v].volume[0].rate        = data.bit( 0, 6);
    voice[v].volume[0].negative    = data.bit(12);
    voice[v].volume[0].decreasing  = data.bit(13);
    voice[v].volume[0].exponential = data.bit(14);
    //mode
    voice[v].volume[0].sweep       = data.bit(15);
    voice[v].volume[0].reset();
    return;
  }

  //volume right
  if((address & 0x1fff'fe0f) == 0x1f80'1c02 && v < 24) {
    //normal
    voice[v].volume[1].level       = data.bit( 0,14);
    //sweep
    voice[v].volume[1].rate        = data.bit( 0, 6);
    voice[v].volume[1].negative    = data.bit(12);
    voice[v].volume[1].decreasing  = data.bit(13);
    voice[v].volume[1].exponential = data.bit(14);
    //mode
    voice[v].volume[1].sweep       = data.bit(15);
    voice[v].volume[1].reset();
    return;
  }

  //ADPCM sample rate
  if((address & 0x1fff'fe0f) == 0x1f80'1c04 && v < 24) {
    voice[v].adpcm.sampleRate = data.bit(0,15);
    return;
  }

  //ADPCM start address
  if((address & 0x1fff'fe0f) == 0x1f80'1c06 && v < 24) {
    voice[v].adpcm.startAddress = data.bit(0,15) << 3;
    return;
  }

  //ADSR
  if((address & 0x1fff'fe0f) == 0x1f80'1c08 && v < 24) {
    voice[v].sustain.level      = data.bit( 0, 3);
    voice[v].decay.rate         = data.bit( 4, 7);
    voice[v].attack.rate        = data.bit( 8,14);
    voice[v].attack.exponential = data.bit(15);
    voice[v].updateEnvelope();
    return;
  }

  //ADSR
  if((address & 0x1fff'fe0f) == 0x1f80'1c0a && v < 24) {
    voice[v].release.rate        = data.bit( 0, 4);
    voice[v].release.exponential = data.bit( 5);
    voice[v].sustain.rate        = data.bit( 6,12);
    voice[v].sustain.unknown     = data.bit(13);
    voice[v].sustain.decrease    = data.bit(14);
    voice[v].sustain.exponential = data.bit(15);
    voice[v].updateEnvelope();
    return;
  }

  //current ADSR volume
  if((address & 0x1fff'fe0f) == 0x1f80'1c0c && v < 24) {
    voice[v].adsr.volume = data.bit(0,15);
    return;
  }

  //ADPCM repeat address
  if((address & 0x1fff'fe0f) == 0x1f80'1c0e && v < 24) {
    voice[v].adpcm.repeatAddress = data.bit(0,15) << 3;
    if(voice[v].keyOnDelay <= 1) voice[v].adpcm.ignoreLoopAddress = 1;
    return;
  }

  //main volume left
  if(address == 0x1f80'1d80) {
    //normal
    volume[0].level       = data.bit( 0,14);
    //sweep
    volume[0].rate        = data.bit( 0, 6);
    volume[0].negative    = data.bit(12);
    volume[0].decreasing  = data.bit(13);
    volume[0].exponential = data.bit(14);
    //mode
    volume[0].sweep       = data.bit(15);
    volume[0].reset();
    return;
  }

  //main volume right
  if(address == 0x1f80'1d82) {
    //normal
    volume[1].level       = data.bit( 0,14);
    //sweep
    volume[1].rate        = data.bit( 0, 6);
    volume[1].negative    = data.bit(12);
    volume[1].decreasing  = data.bit(13);
    volume[1].exponential = data.bit(14);
    //mode
    volume[1].sweep       = data.bit(15);
    volume[1].reset();
    return;
  }

  //vLOUT
  if(address == 0x1f80'1d84) {
    reverb.vLOUT = data.bit(0,15);
    return;
  }

  //vROUT
  if(address == 0x1f80'1d86) {
    reverb.vROUT = data.bit(0,15);
    return;
  }

  //KON
  if(address == 0x1f80'1d88) {
    for(u32 v : range(16)) if(data.bit(v)) voice[v].kon = 1;
    return;
  }
  if(address == 0x1f80'1d8a) {
    for(u32 v : range( 8)) if(data.bit(v)) voice[v + 16].kon = 1;
    return;
  }

  //KOFF
  if(address == 0x1f80'1d8c) {
    for(u32 v : range(16)) if(data.bit(v)) voice[v].koff = 1;
    return;
  }
  if(address == 0x1f80'1d8e) {
    for(u32 v : range( 8)) if(data.bit(v)) voice[v + 16].koff = 1;
    return;
  }

  //PMON
  if(address == 0x1f80'1d90) {
    for(u32 v : range(16)) voice[v].pmon = data.bit(v);
    return;
  }
  if(address == 0x1f80'1d92) {
    for(u32 v : range( 8)) voice[v + 16].pmon = data.bit(v);
    return;
  }

  //NON
  if(address == 0x1f80'1d94) {
    for(u32 v : range(16)) voice[v].non = data.bit(v);
    return;
  }
  if(address == 0x1f80'1d96) {
    noise.enableUnused = data.bit(8,15);
    for(u32 v : range( 8)) voice[v + 16].non = data.bit(v);
    return;
  }

  //EON
  if(address == 0x1f80'1d98) {
    for(u32 v : range(16)) voice[v].eon = data.bit(v);
    return;
  }
  if(address == 0x1f80'1d9a) {
    for(u32 v : range( 8)) voice[v + 16].eon = data.bit(v);
    return;
  }

  //ENDX
  if(address == 0x1f80'1d9c) {
    for(u32 v : range(16)) voice[v].endx = data.bit(v);
    return;
  }
  if(address == 0x1f80'1d9e) {
    for(u32 v : range( 8)) voice[v + 16].endx = data.bit(v);
    return;
  }

  //mBASE
  if(address == 0x1f80'1da2) {
    reverb.mBASE = data.bit(0,15);
    reverb.baseAddress = reverb.mBASE << 2;
    reverb.currentAddress = reverb.mBASE << 2;
    return;
  }

  //RAM IRQ address
  if(address == 0x1f80'1da4) {
    irq.address = data.bit(0,15);
    return;
  }

  //RAM transfer address
  if(address == 0x1f80'1da6) {
    transfer.address = data.bit(0,15);
    transfer.current = transfer.address << 3;
    return;
  }

  //RAM transfer data
  if(address == 0x1f80'1da8) {
    if(!fifo.full()) {
      fifo.write(data);
      return;
    }

    debug(unusual, "SPU::writeHalf(): FIFO full, data lost");
    return;
  }

  //SPUCNT
  if(address == 0x1f80'1daa) {
    cdaudio.enable  = data.bit( 0);
    external.enable = data.bit( 1);
    cdaudio.reverb  = data.bit( 2);
    external.reverb = data.bit( 3);
    if(transfer.mode == 2 && data.bit(4,5) != 2) {
      while(fifo.size() >= 8) fifoWriteBlock();
      if(!fifo.empty() && transfer.type == 2) fifoWriteManual();
    }
    if(transfer.mode != data.bit(4,5)) {
      transfer.request = data.bit(4,5) == 2 && fifo.empty();
    }
    transfer.mode   = data.bit( 4, 5);
    irq.enable      = data.bit( 6);
    reverb.enable   = data.bit( 7);
    noise.step      = data.bit( 8, 9);
    noise.shift     = data.bit(10,13);
    master.unmute   = data.bit(14);
    master.enable   = data.bit(15);

    if(transfer.mode == 0) {
      fifo.flush();
    }

    if(transfer.mode == 1) {
      fifoWriteManual();
    }

    if(irq.enable == 0) {
      irq.flag = 0;
      interrupt.lower(Interrupt::SPU);
    }

    return;
  }

  //SPURAMCNT
  if(address == 0x1f80'1dac) {
    transfer.unknown_0    = data.bit(0);
    transfer.type         = data.bit(1, 3);
    transfer.unknown_4_15 = data.bit(4,15);
    return;
  }

  //SPUSTAT
  if(address == 0x1f80'1dae) {
    debug(unimplemented, "SPU::writeHalf(): write to read-only register SPUSTAT");
  }

  //CD audio volume left
  if(address == 0x1f80'1db0) {
    cdaudio.volume[0] = data.bit(0,15);
    return;
  }

  //CD audio volume right
  if(address == 0x1f80'1db2) {
    cdaudio.volume[1] = data.bit(0,15);
    return;
  }

  //external volume left
  if(address == 0x1f80'1db4) {
    external.volume[0] = data.bit(0,15);
    return;
  }

  //external volume right
  if(address == 0x1f80'1db6) {
    external.volume[1] = data.bit(0,15);
    return;
  }

  //current volume left
  if(address == 0x1f80'1db8) {
    current.volume[0] = data.bit(0,15);
    return;
  }

  //current volume right
  if(address == 0x1f80'1dba) {
    current.volume[1] = data.bit(0,15);
    return;
  }

  if(address >= 0x1f80'1dbc && address <= 0x1f80'1dbf) {
    unknown1dbc[address - 0x1f80'1dbc >> 1] = data;
    return;
  }

  //dAPF1
  if(address == 0x1f80'1dc0) {
    reverb.FB_SRC_A = data.bit(0,15);
    return;
  }

  //dAPF2
  if(address == 0x1f80'1dc2) {
    reverb.FB_SRC_B = data.bit(0,15);
    return;
  }

  //vIIR
  if(address == 0x1f80'1dc4) {
    reverb.IIR_ALPHA = data.bit(0,15);
    return;
  }

  //vCOMB1
  if(address == 0x1f80'1dc6) {
    reverb.ACC_COEF_A = data.bit(0,15);
    return;
  }

  //vCOMB2
  if(address == 0x1f80'1dc8) {
    reverb.ACC_COEF_B = data.bit(0,15);
    return;
  }

  //vCOMB3
  if(address == 0x1f80'1dca) {
    reverb.ACC_COEF_C = data.bit(0,15);
    return;
  }

  //vCOMB4
  if(address == 0x1f80'1dcc) {
    reverb.ACC_COEF_D = data.bit(0,15);
    return;
  }

  //vWALL
  if(address == 0x1f80'1dce) {
    reverb.IIR_COEF = data.bit(0,15);
    return;
  }

  //vAPF1
  if(address == 0x1f80'1dd0) {
    reverb.FB_ALPHA = data.bit(0,15);
    return;
  }

  //vAPF2
  if(address == 0x1f80'1dd2) {
    reverb.FB_X = data.bit(0,15);
    return;
  }

  //mLSAME
  if(address == 0x1f80'1dd4) {
    reverb.IIR_DEST_A0 = data.bit(0,15);
    return;
  }

  //mRSAME
  if(address == 0x1f80'1dd6) {
    reverb.IIR_DEST_A1 = data.bit(0,15);
    return;
  }

  //mLCOMB1
  if(address == 0x1f80'1dd8) {
    reverb.ACC_SRC_A0 = data.bit(0,15);
    return;
  }

  //mRCOMB1
  if(address == 0x1f80'1dda) {
    reverb.ACC_SRC_A1 = data.bit(0,15);
    return;
  }

  //mLCOMB2
  if(address == 0x1f80'1ddc) {
    reverb.ACC_SRC_B0 = data.bit(0,15);
    return;
  }

  //mRCOMB2
  if(address == 0x1f80'1dde) {
    reverb.ACC_SRC_B1 = data.bit(0,15);
    return;
  }

  //dLSAME
  if(address == 0x1f80'1de0) {
    reverb.IIR_SRC_A0 = data.bit(0,15);
    return;
  }

  //dRSAME
  if(address == 0x1f80'1de2) {
    reverb.IIR_SRC_A1 = data.bit(0,15);
    return;
  }

  //mLDIFF
  if(address == 0x1f80'1de4) {
    reverb.IIR_DEST_B0 = data.bit(0,15);
    return;
  }

  //mRDIFF
  if(address == 0x1f80'1de6) {
    reverb.IIR_DEST_B1 = data.bit(0,15);
    return;
  }

  //mLCOMB3
  if(address == 0x1f80'1de8) {
    reverb.ACC_SRC_C0 = data.bit(0,15);
    return;
  }

  //mRCOMB3
  if(address == 0x1f80'1dea) {
    reverb.ACC_SRC_C1 = data.bit(0,15);
    return;
  }

  //mLCOMB4
  if(address == 0x1f80'1dec) {
    reverb.ACC_SRC_D0 = data.bit(0,15);
    return;
  }

  //mRCOMB4
  if(address == 0x1f80'1dee) {
    reverb.ACC_SRC_D1 = data.bit(0,15);
    return;
  }

  //dLDIFF
  if(address == 0x1f80'1df0) {
    reverb.IIR_SRC_B1 = data.bit(0,15);  //misordered
    return;
  }

  //dRDIFF
  if(address == 0x1f80'1df2) {
    reverb.IIR_SRC_B0 = data.bit(0,15);  //misordered
    return;
  }

  //mLAPF1
  if(address == 0x1f80'1df4) {
    reverb.MIX_DEST_A0 = data.bit(0,15);
    return;
  }

  //mRAPF1
  if(address == 0x1f80'1df6) {
    reverb.MIX_DEST_A1 = data.bit(0,15);
    return;
  }

  //mLAPF2
  if(address == 0x1f80'1df8) {
    reverb.MIX_DEST_B0 = data.bit(0,15);
    return;
  }

  //mRAPF2
  if(address == 0x1f80'1dfa) {
    reverb.MIX_DEST_B1 = data.bit(0,15);
    return;
  }

  //vLIN
  if(address == 0x1f80'1dfc) {
    reverb.IN_COEF_L = data.bit(0,15);
    return;
  }

  //vRIN
  if(address == 0x1f80'1dfe) {
    reverb.IN_COEF_R = data.bit(0,15);
    return;
  }

  v = address >> 2 & 31;

  //current volume left
  if((address & 0x1fff'ff83) == 0x1f80'1e00 && v < 24) {
    voice[v].current.volume[0] = data.bit(0,15);
    return;
  }

  //current volume right
  if((address & 0x1fff'ff83) == 0x1f80'1e02 && v < 24) {
    voice[v].current.volume[1] = data.bit(0,15);
    return;
  }

  if(address >= 0x1f80'1e60 && address <= 0x1f80'1e7f) {
    unknown1e60[address - 0x1f80'1e60 >> 1] = data;
    return;
  }

  if(address >= 0x1f80'1e80 && address <= 0x1f80'1fff) return;

  debug(unhandled, "SPU::writeHalf(", hex(address, 8L), ", ", hex(data, 4L), ")");
}

auto SPU::writeWord(u32 address, u32 data) -> void {
  debug(unhandled, "SPU::writeWord(", hex(address, 8L), ", ", hex(data, 8L), ")");
}
