import struct, os
paths = ['build/fix3/tri_vsh.dksh', 'build/fix3/tri_fsh.dksh', 'source/fh1_bentley_paint.vs.dksh']
for p in paths:
    if not os.path.exists(p):
        print(p + ': MISSING')
        continue
    d = open(p, 'rb').read()
    magic, header_sz, control_sz, code_sz, programs_off, num_programs = struct.unpack_from('<6I', d, 0)
    name = os.path.basename(p)
    print(name + ':')
    print('   file=%d B  magic=%#x (%s)  header_sz=%d' % (len(d), magic, 'DKSH' if magic == 0x48534B44 else '??', header_sz))
    print('   control_sz=%d (0x%x)  code_sz=%d (0x%x)  programs_off=%#x  num_programs=%d'
          % (control_sz, control_sz, code_sz, code_sz, programs_off, num_programs))
    print('   => control = file[0 : 0x%x]   code = file[0x%x : 0x%x]'
          % (control_sz, control_sz, control_sz + code_sz))
    print('   control+code=%#x vs filesize=%#x  -> %s'
          % (control_sz + code_sz, len(d), 'fits' if control_sz + code_sz <= len(d) else 'OVERFLOW'))
