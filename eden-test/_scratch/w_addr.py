lis = -31966
val = (lis << 16)
val = (val + (-10016)) & 0xFFFFFFFF
print('lis r11,-31966            -> 0x%08X' % (lis & 0xFFFF))
print('after addi r11,r11,-10016 -> 0x%08X' % val)
print('lwz r11,200(r11)          -> reads guest addr 0x%08X  (holds table base ptr)' % ((val + 200) & 0xFFFFFFFF))
print()
print('masks: 0x103 = 0b%s ; 0x1 = 0b%s' % (format(259, '010b'), format(1, '010b')))
print('tolower range: %d(%r)..%d(%r), delta %d -> %r..%r' % (65, chr(65), 90, chr(90), 32, chr(97), chr(122)))