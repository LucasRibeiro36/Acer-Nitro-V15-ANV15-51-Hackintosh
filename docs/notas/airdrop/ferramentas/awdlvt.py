import struct, sys, subprocess
kc=sys.argv[1]; d=open(kc,'rb').read()
if d[:4] in (b"\xca\xfe\xba\xbe",):
    t=sys.argv[2]; subprocess.run(["lipo",kc,"-thin","x86_64","-output",t],check=True); d=open(t,'rb').read()
def cmds(off):
    m,c,s,ft,n,sz,fl,r=struct.unpack_from("<IiiIIIII",d,off); p=off+32
    for _ in range(n):
        cmd,size=struct.unpack_from("<II",d,p); yield cmd,p,size; p+=size
segs=[]; entries=[]
for cmd,p,size in cmds(0):
    if cmd==0x19:
        name=d[p+8:p+24].rstrip(b'\0').decode(); vm,vs,fo,fs=struct.unpack_from("<QQQQ",d,p+24); segs.append((name,vm,vs,fo,fs))
    if cmd==0x80000035:
        vm,fo,so,_=struct.unpack_from("<QQII",d,p+8); entries.append((d[p+so:d.index(b'\0',p+so)].decode(),fo))
base=min(s[1] for s in segs if s[4]>0 or s[0]=='__TEXT')
def v2o(v):
    for n,vm,vs,fo,fs in segs:
        if vm<=v<vm+fs: return fo+v-vm
syms={}
for name,off in entries:
    for cmd,p,size in cmds(off):
        if cmd==2:
            so,ns,st,ss=struct.unpack_from("<IIII",d,p+8)
            for i in range(ns):
                sx,nt,nsct,nd,val=struct.unpack_from("<IBBHQ",d,so+16*i)
                if (nt&0x0e)==0x0e and sx<ss:
                    nm=d[st+sx:d.index(b'\0',st+sx)].decode('latin1'); syms.setdefault(nm,(val,name))
W=["__ZTV19IO80211AWDLProtocol","__ZN19IO80211AWDLProtocolD1Ev","__ZN25IOSkywalkNetworkInterface21getSupportedWakeFlagsEPj",
"__ZN23IO80211SkywalkInterface15setInterfaceCCAE18apple80211_channeli","__ZN23IO80211SkywalkInterface9statsDumpEv",
"__ZN23IO80211SkywalkInterface24updateInterfaceDataStatsEP36apple80211_data_path_interface_stats",
"__ZN23IO80211VirtualInterface34_RESERVEDIO80211VirtualInterface15Ev","___cxa_pure_virtual"]
for w in W: print(f"{w:95s} {hex(syms[w][0]) if w in syms else 'MISSING'} {syms.get(w,('',''))[1]}")
vt=syms["__ZTV19IO80211AWDLProtocol"][0]; o=v2o(vt)
def slot(i):
    raw=struct.unpack_from("<Q",d,o+8*(2+i))[0]
    return 0 if raw==0 else base+(raw&0x3FFFFFFF), raw
inv={}
for k,(v,_) in syms.items(): inv.setdefault(v,k)
chk=[(0,W[1]),(299,W[2]),(380,W[3]),(420,W[4]),(453,W[5]),(499,W[6]),(500,W[7]),(562,W[7]),(563,None)]
print("KC base",hex(base))
for i,w in chk:
    t,raw=slot(i); exp=syms[w][0] if w else 0
    print(f"slot {i:3d}: {hex(t):>20s} {inv.get(t,'?')[:70]:70s} -> {'OK' if t==exp else 'DIFF (expected '+(w or 'NULL')+')'}")
# where are the expected symbols actually?
for w in W[1:7]:
    v=syms[w][0]; idx=[i for i in range(0,600) if slot(i)[0]==v]; print("  ",w[:60],"at slots",idx[:5])
