#!/usr/bin/env python3
"""Turn one iOS selection into a checked host-side plan. No device or filesystem writes outside the new plan directory."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys

MIB = 1 << 20
BLOCK = 4096

def require(passed, description):
    if not passed:
        raise ValueError(description)

def digest(value):
    return hashlib.sha256(value).hexdigest()

def read_hfs(p):
    state = {}
    for row in p.read_text().splitlines():
        if "=" in row:
            k,v=row.split("=",1)
            if k in state:
                raise ValueError("Expected a single, fresh HFS report")
            state[k]=v
    require(state.get('signature')=='HX' and state.get('alt_signature')=='HX',
            'Data needs primary and alternate HFSX headers')
    require(int(state['blocksize'])==BLOCK and state['total']==state['alt_total'],
            'Data header geometry mismatch')
    require(int(state["attributes"],0) & 0x2000, "Data must be journaled")
    total,free=int(state['total']),int(state['free'])
    require(total>0 and 0<=free<=total,'Invalid HFS free count')
    return total,free

def plan(inputs, lwvm):
    a=inputs/'primary.bin'
    b=inputs/'secondary.bin'
    raw=a.read_bytes()
    require(len(raw)==4096 and raw==b.read_bytes(), 'Unexpected or mismatched LwVM headers')
    h=lwvm.Header(raw)
    require(h.crc_ok() and h.media_size==32000000000 and h.count==3 and h.chunk==32*MIB and h.backup_lba==8191,
            'Expected the three-volume 32 GB profile')
    require(h.parts[2].name=='Linux', 'Not the existing Cascadia layout')
    lwvm.check_ios(h,raw,'13G36')
    request = inputs/'org.cascadia.storage-request.json'
    require(request.stat().st_size<4096, 'Invalid request length')
    r=json.loads(request.read_text())
    require(r.get('schema')==1 and r['model']=='iPad2,5' and r['build']=='13G36','This selection needs an iPad2,5 on 13G36')
    current,target=r['currentMiB'],r['targetMiB']
    require(type(current) is int and type(target) is int and
            1024<=current<target<=28672 and (target-current)%256==0,
            'Only growth in steps of 256 MiB is supported')
    require(h.parts[2].end-h.parts[2].start==current*MIB,'The original size changed. Refresh the picker.')
    old,free=read_hfs(inputs/'hfs.txt')
    require(h.parts[1].end-h.parts[1].start==old*BLOCK,'Data filesystem and container disagree')
    need=(target-current)*(MIB//BLOCK)
    remaining=free-need
    require(remaining>=262144,'iOS would have less than 1 GiB free. Review storage and select again.')
    require(old-need>=524288,'iOS Data would be too small')
    after,buf,goal=lwvm.plan_create(h,target*MIB)
    require(goal==old-need and after.crc_ok(),'Target geometry differs from the requested size')
    lwvm.check_ios(after,buf,'13G36')
    require(h.parts[0].pack()==after.parts[0].pack() and h.media_guid==after.media_guid,'System or media identity changed')
    used=set()
    for i in range(3):
        require(h.parts[i].uuid==after.parts[i].uuid and h.parts[i].type==after.parts[i].type,
                'Volume identity changed')
        old_map,new_map=h.chunks_of(i),after.chunks_of(i)
        for k in old_map.keys()&new_map.keys():
            require(old_map[k]==new_map[k], 'Retained block mapping changed')
        for physical in new_map.values():
            require(physical>0 and physical not in used,'Proposed chunks overlap or cover reserved space')
            used.add(physical)
    changed=sum(1 for a,b in zip(h.map,after.map) if a!=b)
    require(changed*32==target-current,'Unexpected number of relocated chunks')
    return raw,buf,dict(schema=1, stage="proposed", build="13G36", currentMiB=current,
        targetMiB=target, beforeDataBlocks=old, targetDataBlocks=goal,
        estimatedFreeBlocks=remaining, changedChunks=changed, oldSHA256=digest(raw),
        newSHA256=digest(buf), selectionSHA256=digest(request.read_bytes()))

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('input',type=Path,help='Directory with both header copies, iOS selection and current HFS info')
    ap.add_argument('--cascadia',type=Path,required=True,help='Trusted Project Cascadia checkout')
    ap.add_argument('--output',type=Path,help='Create a new private directory for review')
    args=ap.parse_args()
    os.umask(0o077)
    require(os.environ.get('CASCADIA_KC'), 'Set CASCADIA_KC to the verified local 13G36 image')
    sys.path.insert(0,str((args.cascadia/'devices/a5/tools/nand-volume').resolve(strict=True)))
    import lwvm
    old,new,state=plan(args.input,lwvm)
    if args.output:
        args.output.mkdir(mode=0o700)
        for name,data in [('from.bin',old),('proposed.bin',new),('report.json',json.dumps(state,indent=2).encode()+b'\n')]:
            with open(args.output/name,'xb') as f:f.write(data)
    print(f"Validated {state['currentMiB']} → {state['targetMiB']} MiB. "
          f"Estimated free in iOS {state['estimatedFreeBlocks']/262144:.2f} GiB.")
    print('The result is a plan. No write authorization or completed resize is implied.')
if __name__=='__main__':
    try: main()
    except (OSError,ValueError,KeyError,TypeError) as e:
        print("Plan refused.",e,file=sys.stderr);sys.exit(2)
