# Minimal SWF/AVM1 lister: walks the tags and prints each action block as text.
# Only reads bytes; nothing from the game is executed.
import struct, sys

ACTION_NAMES = {
    0x04: 'NextFrame', 0x05: 'PrevFrame', 0x06: 'Play', 0x07: 'Stop', 0x08: 'ToggleQuality', 0x09: 'StopSounds',
    0x0a: 'Add', 0x0b: 'Subtract', 0x0c: 'Multiply', 0x0d: 'Divide', 0x0e: 'Equals', 0x0f: 'Less',
    0x10: 'And', 0x11: 'Or', 0x12: 'Not', 0x13: 'StringEquals', 0x14: 'StringLength', 0x15: 'StringExtract',
    0x17: 'Pop', 0x18: 'ToInteger', 0x1c: 'GetVariable', 0x1d: 'SetVariable', 0x20: 'SetTarget2',
    0x21: 'StringAdd', 0x22: 'GetProperty', 0x23: 'SetProperty', 0x24: 'CloneSprite', 0x25: 'RemoveSprite',
    0x26: 'Trace', 0x27: 'StartDrag', 0x28: 'EndDrag', 0x29: 'StringLess', 0x30: 'RandomNumber',
    0x31: 'MBStringLength', 0x32: 'CharToAscii', 0x33: 'AsciiToChar', 0x34: 'GetTime', 0x35: 'MBStringExtract',
    0x36: 'MBCharToAscii', 0x37: 'MBAsciiToChar', 0x3a: 'Delete', 0x3b: 'Delete2', 0x3c: 'DefineLocal',
    0x3d: 'CallFunction', 0x3e: 'Return', 0x3f: 'Modulo', 0x40: 'NewObject', 0x41: 'DefineLocal2',
    0x42: 'InitArray', 0x43: 'InitObject', 0x44: 'TypeOf', 0x45: 'TargetPath', 0x46: 'Enumerate',
    0x47: 'Add2', 0x48: 'Less2', 0x49: 'Equals2', 0x4a: 'ToNumber', 0x4b: 'ToString', 0x4c: 'PushDuplicate',
    0x4d: 'StackSwap', 0x4e: 'GetMember', 0x4f: 'SetMember', 0x50: 'Increment', 0x51: 'Decrement',
    0x52: 'CallMethod', 0x53: 'NewMethod', 0x54: 'InstanceOf', 0x55: 'Enumerate2', 0x60: 'BitAnd',
    0x61: 'BitOr', 0x62: 'BitXor', 0x63: 'BitLShift', 0x64: 'BitRShift', 0x65: 'BitURShift',
    0x66: 'StrictEquals', 0x67: 'Greater', 0x68: 'StringGreater', 0x69: 'Extends',
    0x81: 'GotoFrame', 0x83: 'GetURL', 0x87: 'StoreRegister', 0x88: 'DeclareDictionary', 0x8a: 'WaitForFrame',
    0x8b: 'SetTarget', 0x8c: 'GotoLabel', 0x8d: 'WaitForFrame2', 0x8e: 'DefineFunction2', 0x8f: 'Try',
    0x94: 'With', 0x96: 'Push', 0x99: 'Jump', 0x9a: 'GetURL2', 0x9b: 'DefineFunction', 0x9d: 'If',
    0x9e: 'Call', 0x9f: 'GotoFrame2',
}

def u16(b, i): return struct.unpack_from('<H', b, i)[0]
def u32(b, i): return struct.unpack_from('<I', b, i)[0]

def cstr(b, i):
    j = b.index(b'\0', i)
    return b[i:j].decode('latin-1'), j + 1

def resolve(k):
    return repr(POOL[k]) if k < len(POOL) else 'const[%d]' % k

def push_values(data):
    out, i = [], 0
    while i < len(data):
        t = data[i]; i += 1
        if t == 0:   s, i = cstr(data, i); out.append(repr(s))
        elif t == 1: out.append(repr(struct.unpack_from('<f', data, i)[0])); i += 4
        elif t == 2: out.append('null'); 
        elif t == 3: out.append('undefined')
        elif t == 4: out.append('reg%d' % data[i]); i += 1
        elif t == 5: out.append('bool%d' % data[i]); i += 1
        elif t == 6: out.append(repr(struct.unpack_from('<d', data, i)[0])); i += 8
        elif t == 7: out.append(str(struct.unpack_from('<i', data, i)[0])); i += 4
        elif t == 8: out.append(resolve(data[i])); i += 1
        elif t == 9: out.append(resolve(u16(data, i))); i += 2
        else: out.append('?type%d' % t); break
    return out

POOL = []

def actions(data, label):
    lines, i = [], 0
    while i < len(data):
        code = data[i]; i += 1
        ln = 0
        if code >= 0x80:
            ln = u16(data, i); i += 2
        body = data[i:i + ln]; i += ln
        name = ACTION_NAMES.get(code, 'op%02x' % code)
        if code == 0x88:   # ConstantPool: resolve the const8/const16 pushes that follow
            POOL[:] = []
            n = u16(body, 0); j = 2
            for _ in range(n):
                t, j = cstr(body, j); POOL.append(t)
            lines.append('  %s ConstantPool %d strings' % (label, n))
        elif code == 0x96: lines.append('  %s Push %s' % (label, ', '.join(push_values(body))))
        elif code == 0x8b: lines.append('  %s SetTarget %r' % (label, cstr(body, 0)[0]))
        elif code == 0x8c: lines.append('  %s GotoLabel %r' % (label, cstr(body, 0)[0]))
        elif code == 0x9d: lines.append('  %s If -> +%d' % (label, struct.unpack_from('<h', body, 0)[0]))
        elif code == 0x99: lines.append('  %s Jump -> +%d' % (label, struct.unpack_from('<h', body, 0)[0]))
        elif code == 0x9b:   # DefineFunction: name, nargs, args, code size
            nm, j = cstr(body, 0); n = u16(body, j); j += 2
            args = []
            for _ in range(n):
                a, j = cstr(body, j); args.append(a)
            lines.append('  %s DefineFunction %s(%s)' % (label, nm or '<anon>', ', '.join(args)))
            csz = u16(body, j); j += 2
            lines.extend(actions(body[j:j + csz], label + '  '))
        elif code == 0x8e:  # DefineFunction2: name, nargs, nregs, flags, (reg, name)*, code size, code
            nm, j = cstr(body, 0)
            n = u16(body, j); j += 2
            nregs = body[j]; j += 1
            flags = u16(body, j); j += 2
            args = []
            for _ in range(n):
                reg = body[j]; j += 1
                a, j = cstr(body, j)
                args.append('%s@r%d' % (a, reg))
            csz = u16(body, j); j += 2
            lines.append('  %s DefineFunction2 %s(%s) regs=%d flags=%#x' % (label, nm or '<anon>', ', '.join(args), nregs, flags))
            lines.extend(actions(body[j:j + csz], label + '  '))
        else:
            lines.append('  %s %s%s' % (label, name, '' if not body else ' [%d bytes]' % len(body)))
        if code == 0x00: break
    return lines

def read_tags(b, start, end, out, depth=0):
    i = start
    while i < end:
        hdr = u16(b, i); i += 2
        code, ln = hdr >> 6, hdr & 0x3f
        if ln == 0x3f: ln = u32(b, i); i += 4
        body = b[i:i + ln]; i += ln
        if code in (12,):    # DoAction
            out.append('-- DoAction (depth %d)' % depth)
            out.extend(actions(body, ''))
        elif code == 59:     # DoInitAction
            out.append('-- DoInitAction sprite %d' % u16(body, 0))
            out.extend(actions(body[2:], ''))
        elif code == 39:     # DefineSprite: nested tags
            sid, frames = u16(body, 0), u16(body, 2)
            out.append('-- DefineSprite %d (depth %d)' % (sid, depth))
            read_tags(body, 4, len(body), out, depth + 1)
        elif code == 0 : break

def parse(path):
    b = open(path, 'rb').read()
    assert b[:3] == b'FWS', 'not an uncompressed SWF'
    # header: signature(8) + RECT (bit-packed, length from first 5 bits)
    nbits = b[8] >> 3
    rect_bytes = (5 + nbits * 4 + 7) // 8
    i = 8 + rect_bytes + 4   # rate + frame count
    out = []
    read_tags(b, i, len(b), out)
    return out

if __name__ == '__main__':
    for line in parse(sys.argv[1]):
        print(line)
