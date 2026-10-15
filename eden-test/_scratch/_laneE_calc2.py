# -*- coding: utf-8 -*-
def lis(v):
    # ctx.rX.s64 = v  (signed 32-bit), take low 32
    return v & 0xFFFFFFFF
print("sub_82A746F8:")
r11=lis(-31959); print("  lis r11,-31959 -> 0x%08X ; r27=r11+26848 -> 0x%08X"%(r11,(r11+26848)&0xFFFFFFFF))
r28=lis(-31951); print("  lis r28,-31951 -> 0x%08X ; [r28+26036] at 0x%08X"%((r28),(r28+26036)&0xFFFFFFFF))
print()
print("sub_82A74820:")
r11=lis(-31951); r31=(r11+26000)&0xFFFFFFFF
print("  lis r11,-31951 -> 0x%08X ; r31=r11+26000 -> 0x%08X"%(r11,r31))
print("  KeSetEvent target r31+16 -> 0x%08X"%((r31+16)&0xFFFFFFFF))
print("  spinlock r31+4  -> 0x%08X"%((r31+4)&0xFFFFFFFF))
print("  list head r31+8 -> 0x%08X"%((r31+8)&0xFFFFFFFF))
print()
print("  briefing says job-queue struct base = 0x833165A0, drainer event = base+16 = 0x%08X"%((0x833165A0+16)&0xFFFFFFFF))
print("  => if r31==0x%08X then struct base 0x%08X (base+16 = 0x%08X)"%(r31,(r31-16)&0xFFFFFFFF,(r31+16)&0xFFFFFFFF))
print()
print("sub_82A74900 ExCreateThread#3: r7 = 0x%08X (sub_82A746F8 entry #1)"%((0x82A70000+18168)&0xFFFFFFFF))
r11b=lis(-32089); print("  lis r11,-32089 -> 0x%08X ; r7=r11+18168 -> 0x%08X"%(r11b,(r11b+18168)&0xFFFFFFFF))
print()
print("sub_82A7CEF0 ExCreateThread#2: r11=0x%08X ; r6=r11-11248 -> 0x%08X"%(lis(-32088),(lis(-32088)-11248)&0xFFFFFFFF))
print()
print("sub_82A6C940 / sub_82C204B8 / sub_82AED388 timeout args:")
print("  sub_82A6C940: r4=r30 where r30 capped 30000/10000  -> TIMED, not -1")
print("  sub_82C204B8: r4=32 -> TIMED (32 ms), not -1")
print("  sub_82AED388: r4=r31 ; if r27==0 then r31=-1 -> INFINITE")
print("  sub_82A65D38: r3/r4 passed straight in from predecessor")
