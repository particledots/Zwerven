N=['C','Db','D','Eb','E','F','F#','G','Ab','A','Bb','B']
S=[("Major (Ionian)",[0,2,4,5,7,9,11]),("Dorian",[0,2,3,5,7,9,10]),("Phrygian",[0,1,3,5,7,8,10]),("Lydian",[0,2,4,6,7,9,11]),("Mixolydian",[0,2,4,5,7,9,10]),("Aeolian (Natural Minor)",[0,2,3,5,7,8,10]),("Locrian",[0,1,3,5,6,8,10]),("Harmonic Minor",[0,2,3,5,7,8,11]),("Melodic Minor",[0,2,3,5,7,9,11]),("Harmonic Major",[0,2,4,5,7,8,11]),("Hungarian Minor",[0,2,3,6,7,8,11]),("Phrygian Dominant",[0,1,4,5,7,8,10]),("Double Harmonic (Byzantine)",[0,1,4,5,7,8,11]),("Neapolitan Minor",[0,1,3,5,7,8,11]),("Neapolitan Major",[0,1,3,5,7,9,11]),("Enigmatic",[0,1,4,6,8,10,11]),("Major Pentatonic",[0,2,4,7,9]),("Minor Pentatonic",[0,3,5,7,10]),("Blues",[0,3,5,6,7,10]),("Hirajoshi",[0,2,3,7,8]),("In Sen",[0,1,5,7,10]),("Kumoi",[0,2,3,7,9]),("Iwato",[0,1,5,6,10]),("Whole Tone",[0,2,4,6,8,10]),("Octatonic (Whole-Half)",[0,2,3,5,6,8,9,11]),("Octatonic (Half-Whole)",[0,1,3,4,6,7,9,10]),("Prometheus",[0,2,4,6,9,10]),("Chromatic",list(range(12)))]
ION={0,2,4,5,7,9,11}; AEO={0,2,3,5,7,8,10}
FW_MAJOR=[255,16,96,24,128,64,8,192,16,96,24,128]
def nearest(sc,ideal,used,prefer_up):
    c=[n for n in sc if n not in used and n!=0]
    c.sort(key=lambda n:(abs(n-ideal), -n if prefer_up else n))
    return c[0]
def rank(sc):
    if len(sc)==12: return FW_MAJOR[:]
    w=[8]*12; s=set(sc); w[0]=255; used={0}
    # third
    if 4 in s and 3 in s: third=4
    elif 4 in s: third=4
    elif 3 in s: third=3
    else: third=nearest(sc,3.5,used|{7},True) if any(n in s for n in (2,5)) else None
    minorish = third==3
    if 7 in s: fifth=7
    else:
        cand=[n for n in (6,8) if n in s]
        if len(cand)==2: fifth=6 if minorish else 8
        elif cand: fifth=cand[0]
        else: fifth=nearest(sc,7,used,True)
    used|={fifth}; w[fifth]=192
    if third is None or third in used: third=nearest(sc,3.5,used,True)
    used|={third}; w[third]=128
    if 10 in s and 10 not in used and not (11 in s and third==4 and 10 not in s): sev=10 if (10 in s and (11 not in s or third==3 or fifth!=7)) else 11
    else: sev=None
    if 11 in s and 10 in s: sev = 11 if third==4 and fifth==7 and sc not in ([0,2,4,5,7,9,10],) else 10
    elif 11 in s: sev=11
    elif 10 in s: sev=10
    if fifth==6 and third==3 and 10 not in s and 9 in s: sev=9
    if sev is None or sev in used: sev=nearest(sc,10.5,used,True)
    used|={sev}; w[sev]=128
    rest=[n for n in sc if n not in used]
    if len(sc)==5:
        for n in rest: w[n]=64
        return w
    # colour note
    d_i=len(s^ION); d_a=len(s^AEO); ref=ION if d_i<=d_a else AEO
    col=[n for n in rest if n not in ref]
    colour=col[0] if col else (2 if 2 in rest else rest[0])
    w[colour]=96; rest.remove(colour)
    chord={0,third,fifth,sev}
    avoid=[n for n in rest if (n-1)%12 in chord]
    for n in rest: w[n]=48
    if avoid and len(rest)>1:
        w[avoid[0]]=24
    if len(sc)==8:
        # one more at 24 so octatonic thins out too
        r48=[n for n in rest if w[n]==48]
        if len(r48)>1: w[r48[-1]]=24
    return w
TH=[0,16,32,64,128,192,255]
for name,sc in S:
    w=rank(sc)
    lv=[]
    for t in TH:
        lv.append([n for n in range(12) if w[n]>=t])
    # drop order groups
    groups=[]; prev=set(range(12))
    for L in lv[1:]+[[]]:
        gone=[N[n] for n in sorted(prev-set(L))]
        if gone: groups.append(' '.join(gone))
        prev=set(L)
    counts='-'.join(str(len(L)) for L in lv)
    print(f"{name}|{' · '.join(groups[1:]) if True else ''}|{counts}")

print("=== CPP")
for name,sc in S:
    w=rank(sc)
    degs=', '.join(f'{{ {n}, {w[n]} }}' for n in range(12))
    print(f'        {{ "{name}", {{ {degs} }} }},')
