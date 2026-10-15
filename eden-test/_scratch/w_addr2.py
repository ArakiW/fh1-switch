def s64(x): return x - 0x100000000 if x >= 0x80000000 else x

def lis(imm):
    v = s64(imm << 16) & 0xFFFFFFFF
    return v

print('--- sub_8240A7E8 guard ---')
r10 = lis(-31954); r11 = lis(-31954)
print('lis r10,-31954            = 0x%08X' % r10)
print('lwz r11,-4092(r10)        -> guard word GUEST 0x%08X' % ((r10 - 4092) & 0xFFFFFFFF))
print('addi r31,r11,-3840        -> r3 arg (table dest) 0x%08X' % ((r11 - 3840) & 0xFFFFFFFF))
r3 = (lis(-31969) - 21408) & 0xFFFFFFFF
print('lis r11,-31969; addi r3,-21408 -> 0x%08X' % r3)
print()
print('--- ctype-table base pointer global (used by 82A81080 / 82A810A0) ---')
g = (lis(-31966) - 10016 + 200) & 0xFFFFFFFF
print('global GUEST 0x%08X' % g)
print()
print('brief says guard is 0x8330F004 ; computed 0x832DF004 ; match=%s' % (((r10-4092)&0xFFFFFFFF) == 0x8330F004))
print('hex digit diff: 0x8330F004 - 0x832DF004 = %d (0x%X)' % (0x8330F004 - 0x832DF004, 0x8330F004 - 0x832DF004))