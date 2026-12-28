# simula-patcher.py <Patcher binário> <bluetoothd x86_64>: lê do binário compilado as tabelas do BTLEAdvFixup e aplica-as
# ao bluetoothd página por página (4 KB), com a regra do Lilu findAndReplaceWithMask:
# casa onde (dado & mascaraBusca) == (busca & mascaraBusca); escreve dado = (dado & ~mascaraTroca) | (troca & mascaraTroca).
import sys
pb=open(sys.argv[1],'rb').read(); bt=bytearray(open(sys.argv[2],'rb').read())
H=lambda s: bytes(int(x,16) for x in s.split())
FF=lambda n: b'\xff'*n
T={
 'ForceExtendedAdvertising':(H("84 c0 0f 84 38 01 00 00 e8 10 4c f9 ff 48 8b 08 48 89 c7 ff 91 c0 07 00 00 41 89 c6"),None,
                             H("84 c0 90 90 90 90 90 90 e8 10 4c f9 ff 48 8b 08 48 89 c7 b8 01 00 00 00 90 41 89 c6"),None),
 'ForceExtendedScanning':(H("84 c0 0f 84 38 01 00 00 e8 ba 4e f9 ff 48 8b 08 48 89 c7 ff 91 48 08 00 00 41 89 c6"),None,
                          H("84 c0 90 90 90 90 90 90 e8 ba 4e f9 ff 48 8b 08 48 89 c7 b8 01 00 00 00 90 41 89 c6"),None),
 'SetRandomAddressPerSet':(H("83 b8 f8 02 00 00 03 77 23 31 ff e8 59 ab d2 ff"),H("ff ff ff ff ff ff ff ff ff ff ff ff 00 00 00 00"),
                           H("83 b8 f8 02 00 00 03 77 23 90 90 90 90 90 90 90"),H("00 00 00 00 00 00 00 00 00 ff ff ff ff ff ff ff")),
 'ForceExtendedConnection':(H("0f b6 bd 5e ff ff ff e8 00 cf d3 ff"),H("ff ff ff ff ff ff ff ff 00 00 00 00"),
                            H("bf 01 00 00 00 90 90 e8 00 cf d3 ff"),H("ff ff ff ff ff ff ff 00 00 00 00 00")),
 'DupFilter':(H("f6 85 00 fe ff ff 01 75 0d f6 85 28 fe ff ff 01 74 04 31 c0 eb 0b 8b 85 f8 fd ff ff 34 01 41 88 07 41 88 47 03"),None,
              H("8b 85 f8 fd ff ff 34 01 41 88 07 41 c6 47 03 00 eb 13 31 c0 eb 0b 8b 85 f8 fd ff ff 34 01 41 88 07 41 88 47 03"),None),
}
ok=0
for name,(f,fm,r,rm) in T.items():
    n=len(f); fm=fm or FF(n); rm=rm or FF(n)
    inbin=all(pb.find(x)>=0 for x in (f,r)) and (fm==FF(n) or pb.find(fm)>=0) and (rm==FF(n) or pb.find(rm)>=0)
    hits=[]
    for pg in range(0,len(bt),4096):
        page=bt[pg:pg+4096]
        for i in range(0,len(page)-n+1):
            if all((page[i+k]&fm[k])==(f[k]&fm[k]) for k in range(n)):
                hits.append(pg+i); break
    after=None
    if len(hits)==1:
        o=hits[0]; before=bytes(bt[o:o+n])
        for k in range(n): bt[o+k]=(bt[o+k]&~rm[k]&0xff)|(r[k]&rm[k])
        after=bytes(bt[o:o+n]); ok+=1
        print(f"{name:26s} tabelas no binário: {'sim' if inbin else 'NÃO'}  casou 1× em 0x{o:x} (pág+{o%4096})\n   antes  {before.hex(' ')}\n   depois {after.hex(' ')}")
    else:
        print(f"{name:26s} tabelas no binário: {'sim' if inbin else 'NÃO'}  casou {len(hits)}×")
print(f"\n{ok} de {len(T)} aplicados")
