auto ARM7TDMI::ADD(n32 source, n32 modify, bool carry) -> n32 {
  n32 result = source + modify + carry;
  if(cpsr().t || opcode.bit(20)) {
    n32 overflow = ~(source ^ modify) & (source ^ result);
    cpsr().v = 1 << 31 & (overflow);
    cpsr().c = 1 << 31 & (overflow ^ source ^ modify ^ result);
    cpsr().z = result == 0;
    cpsr().n = result.bit(31);
  }
  return result;
}

auto ARM7TDMI::ASR(n32 source, n8 shift) -> n32 {
  carry = cpsr().c;
  if(shift == 0) return source;
  carry = shift > 32 ? source & 1 << 31 : source & 1 << shift - 1;
  source = shift > 31 ? (i32)source >> 31 : (i32)source >> shift;
  return source;
}

auto ARM7TDMI::BIT(n32 result) -> n32 {
  if(cpsr().t || opcode.bit(20)) {
    cpsr().c = carry;
    cpsr().z = result == 0;
    cpsr().n = result.bit(31);
  }
  return result;
}

auto ARM7TDMI::LSL(n32 source, n8 shift) -> n32 {
  carry = cpsr().c;
  if(shift == 0) return source;
  carry = shift > 32 ? 0 : source & 1 << 32 - shift;
  source = shift > 31 ? 0 : source << shift;
  return source;
}

auto ARM7TDMI::LSR(n32 source, n8 shift) -> n32 {
  carry = cpsr().c;
  if(shift == 0) return source;
  carry = shift > 32 ? 0 : source & 1 << shift - 1;
  source = shift > 31 ? 0 : source >> shift;
  return source;
}

auto ARM7TDMI::MUL(n32 product, n32 multiplicand, n32 multiplier) -> n32 {
  idle();
  if(multiplier >>  8 && multiplier >>  8 != 0xffffff) idle();
  if(multiplier >> 16 && multiplier >> 16 !=   0xffff) idle();
  if(multiplier >> 24 && multiplier >> 24 !=     0xff) idle();
  n32 accumulator = product;
  product += multiplicand * multiplier;
  if(cpsr().t || opcode.bit(20)) {
    cpsr().c = multiplyCarry(multiplicand, multiplier, accumulator, 1, 0);
    cpsr().z = product == 0;
    cpsr().n = product.bit(31);
  }
  return product;
}

//the carry flag after a multiply is documented as unpredictable, but it is the
//last bit shifted out of the carry vector of the Booth multiplier's carry-save
//adder array. this models that array, based on the research by zaydlang:
//https://bmchtech.github.io/post/multiply
auto ARM7TDMI::multiplyCarry(n32 multiplicand, n32 multiplier, n64 accumulator, bool isSigned, bool isLong) -> bool {
  static constexpr u64 mask33 = 0x1'ffff'ffffull;
  static constexpr u64 mask34 = 0x3'ffff'ffffull;
  u64 md = isSigned ? u64(i64(i32(u32(multiplicand)))) & mask34 : u64(multiplicand);
  u64 mr = isSigned ? u64(i64(i32(u32(multiplier)))) & mask34 : u64(multiplier);
  u64 acc = accumulator;

  //bit 0 of the multiplier is consumed by the initial carry vector
  u64 sum = acc >> 1;
  u64 carry = (mr & 1 ? ~md : 0) >> 1;
  u64 high = acc >> 34;  //upper accumulator bits, fed in two at a time
  u64 vector = (mr & 1 ? ~md : 0) & 1;
  u32 shift = 1;
  u32 iterations = 0;

  do {
    u64 low = 0;
    for(u32 i : range(4)) {
      u64 addend = 0;
      u64 negate = 0;
      switch(mr >> 2 * i & 7) {
      case 1: case 2: addend = md; break;
      case 3: addend = md << 1; break;
      case 4: addend = ~(md << 1); negate = 1; break;
      case 5: case 6: addend = ~md; negate = 1; break;
      }
      addend &= mask34;
      sum &= mask33;
      carry &= mask33;
      u64 a = addend & mask33;
      u64 csaSum = sum ^ carry ^ a;
      u64 csaCarry = (sum & carry | sum & a | carry & a) << 1 | negate;
      low |= (csaCarry & 3) << 2 * i;
      csaSum >>= 2;
      csaCarry >>= 2;
      csaSum |= ((high & 1) + !(carry >> 32 & 1) + !(addend >> 33 & 1)) << 31;
      csaCarry |= u64(!(high >> 1 & 1)) << 32;
      high >>= 2;
      sum = csaSum;
      carry = csaCarry;
    }
    vector |= low << shift;
    shift += 8;
    iterations++;
    mr &= mask33;
    mr = (mr >> 8) | (mr >> 32 ? 0xffull << 25 : 0);
  } while(mr != 0 && !(isSigned && mr == mask33));
  vector |= carry << shift;

  return isLong && iterations == 4 ? vector >> 63 & 1 : vector >> 31 & 1;
}

auto ARM7TDMI::ROR(n32 source, n8 shift) -> n32 {
  carry = cpsr().c;
  if(shift == 0) return source;
  if(shift &= 31) source = source << 32 - shift | source >> shift;
  carry = source & 1 << 31;
  return source;
}

auto ARM7TDMI::RRX(n32 source) -> n32 {
  carry = source.bit(0);
  return cpsr().c << 31 | source >> 1;
}

auto ARM7TDMI::SUB(n32 source, n32 modify, bool carry) -> n32 {
  return ADD(source, ~modify, carry);
}

auto ARM7TDMI::TST(n4 mode) -> bool {
  switch(mode) {
  case  0: return cpsr().z == 1;                          //EQ (equal)
  case  1: return cpsr().z == 0;                          //NE (not equal)
  case  2: return cpsr().c == 1;                          //CS (carry set)
  case  3: return cpsr().c == 0;                          //CC (carry clear)
  case  4: return cpsr().n == 1;                          //MI (negative)
  case  5: return cpsr().n == 0;                          //PL (positive)
  case  6: return cpsr().v == 1;                          //VS (overflow)
  case  7: return cpsr().v == 0;                          //VC (no overflow)
  case  8: return cpsr().c == 1 && cpsr().z == 0;         //HI (unsigned higher)
  case  9: return cpsr().c == 0 || cpsr().z == 1;         //LS (unsigned lower or same)
  case 10: return cpsr().n == cpsr().v;                   //GE (signed greater than or equal)
  case 11: return cpsr().n != cpsr().v;                   //LT (signed less than)
  case 12: return cpsr().z == 0 && cpsr().n == cpsr().v;  //GT (signed greater than)
  case 13: return cpsr().z == 1 || cpsr().n != cpsr().v;  //LE (signed less than or equal)
  case 14: return true;                                   //AL (always)
  case 15: return false;                                  //NV (never)
  }
  unreachable;
}
