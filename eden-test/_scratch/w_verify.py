def u32(x): return x & 0xFFFFFFFF
def lis(imm): return u32(u32((imm if imm >= 0 else imm + 0x10000) << 16))

a = lis(-31969)
b = u32(a - 21408)
print('lis(-31969) raw            = 0x%08X' % a)
print('21408 in hex               = 0x%X' % 21408)
print('a - 21408                  = 0x%08X' % b)
print('cross-check (a>>16)*65536 - 21408 = 0x%08X' % ((a >> 16) * 0x10000 - 21408))
print()
print('sanity: lis(-31954)=0x%08X  minus 4092 = 0x%08X' % (lis(-31954), u32(lis(-31954) - 4092)))
print('sanity: lis(-31954)=0x%08X  minus 3840 = 0x%08X' % (lis(-31954), u32(lis(-31954) - 3840)))
print('sanity: lis(-31966)=0x%08X  minus 10016= 0x%08X  plus200= 0x%08X'
      % (lis(-31966), u32(lis(-31966) - 10016), u32(u32(lis(-31966) - 10016) + 200)))