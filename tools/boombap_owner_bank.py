"""Owned Boom Bap bank: preparation + patches made and rendered by the native HPDG808 lab."""
import argparse
import json
import math
from pathlib import Path
import re
import subprocess
import shutil
import xml.etree.ElementTree as ET
import numpy as np
import soundfile as sf

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT/'build/boombap-2026-12-02'
DEFAULT_SOURCE = Path(r'C:\Users\ham\Documents\Image-Line\FL Studio\Projects\Новая папка\dust lo-fi')
DEFAULT_EXE = ROOT.parent/'_build/808/Release/HPDG_Bass808Snapshot.exe'
def manifest():
    return json.loads((WORK/'manifest.json').read_text(encoding='utf-8'))


def prepare(source):
    WORK.mkdir(parents=True,exist_ok=True)
    cleaned=WORK/'cleaned';cleaned.mkdir(exist_ok=True)
    import hashlib
    rows=json.loads((ROOT/'tools/boombap_owner_recipes.json').read_text(encoding='utf-8'))
    for row in rows:
        original=source/row['original']
        if hashlib.sha256(original.read_bytes()).hexdigest()!=row['original_sha256']:
            raise ValueError(f'Source hash differs: {original}')
        sample_id=int(re.search(r'_(\d+)\.wav$',row['original'])[1])
        dst=cleaned/f'owner_{sample_id}.wav'
        x,sr=sf.read(original,always_2d=True)
        x=x.mean(axis=1)[:int(.38*sr)]
        x-=np.mean(x)
        fade=int(.0015*sr);x[:fade]*=np.sin(np.linspace(0,np.pi/2,fade))**2
        x[-fade:]*=np.cos(np.linspace(0,np.pi/2,fade))**2
        sf.write(dst,x,sr,subtype='PCM_24')
        row['source']=str(dst.resolve())
    assert len(rows)==48 and {int(re.search(r'_(\d+)\.wav$',r['original'])[1]) for r in rows}==set(range(51,76))
    assert len({r['name'] for r in rows})==48
    (WORK/'manifest.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print('Prepared 25 clean references and 48 native patch recipes; every source is used.')


def make(exe):
    subprocess.run([str(exe),'--owner-make',str(WORK/'manifest.json'),str(WORK/'patches')],check=True,cwd=ROOT)


def renders(exe,tag='level',ab=False):
    rows=manifest();spec=[]
    for r in rows:
        patch=WORK/'patches'/f'{r["id"]}.hpbass'
        if ab:
            note=r['rootMidi']
            neutral='gainDb=0 advFxDrvModel=0 advFxShape=0 advMb=0 advChoMix=0 advCutA=20000 advKeyA=0 masterSub=0 masterLimit=0 advAmpA=1 advAmpS=1 advAmpR=35'
            spec.extend([f'{r["id"]}_synth|@{patch}|{note}:0:1.3|{neutral} synthLevelDb=0 sampleLevelDb=-60',
                         f'{r["id"]}_sample|@{patch}|{note}:0:1.3|{neutral} synthLevelDb=-60 sampleLevelDb=0',
                         f'{r["id"]}_layer|@{patch}|{note}:0:1.3|{neutral}'])
        else:spec.append(f'{r["id"]}|@{patch}|36:0:2')
    path=WORK/f'{tag}_spec.txt';path.write_text('\n'.join(spec)+'\n',encoding='utf-8')
    subprocess.run([str(exe),'--adv-render',str(path),str(WORK/tag),'120'],check=True,cwd=ROOT)


def level():
    changes=[]
    for r in manifest():
        x,sr=sf.read(WORK/'level'/f'{r["id"]}.wav',always_2d=True)
        active=x[int(.10*sr):int(.65*sr)];rms=20*np.log10(np.sqrt(np.mean(active*active))+1e-20)
        peak=20*np.log10(np.max(np.abs(x))+1e-20)
        path=WORK/'patches'/f'{r["id"]}.hpbass';xml=ET.parse(path);settings_node=xml.getroot().find('BassSettings')
        old=float(settings_node.get('gainDb','0'));gain=old+min(-16-rms,-2-peak)
        settings_node.set('gainDb',f'{gain:.6f}');xml.write(path,encoding='utf-8',xml_declaration=True)
        changes.append(dict(id=r['id'],name=r['name'],before_rms=rms,before_peak=peak,gain_db=gain))
    (WORK/'level_adjustments.json').write_text(json.dumps(changes,indent=2)+'\n')
    print('Levelled 48 patches to -16 dBFS active C2 RMS, with peak room under -2 dBFS.')


def align():
    # Fit the oscillator's existing Phase parameter to NATIVE isolated-layer renders.
    # This is spectral phase measurement, not a second synthesis implementation.
    from scipy.optimize import minimize_scalar
    result=[]
    h=np.arange(1,21)
    grid=np.arange(4096)/4096
    for row in manifest():
        a,rate=sf.read(WORK/'ab'/f'{row["id"]}_synth.wav',always_2d=True)
        b,other_rate=sf.read(WORK/'ab'/f'{row["id"]}_sample.wav',always_2d=True)
        assert rate==other_rate
        a=a[int(.3*rate):int(.6*rate)].mean(axis=1)
        b=b[int(.3*rate):int(.6*rate)].mean(axis=1)
        t=np.arange(len(a))/rate;win=np.hanning(len(a))
        basis=np.exp(-2j*np.pi*h[:,None]*row['rootHz']*t)
        cross=np.conj(basis@(a*win))*(basis@(b*win))
        objective=lambda phase:-float(np.real(np.sum(cross*np.exp(-2j*np.pi*h*phase))))
        best=grid[np.argmin([objective(p) for p in grid])]
        delta=minimize_scalar(objective,bounds=(best-1/4096,best+1/4096),method='bounded').x
        patch=WORK/'patches'/f'{row["id"]}.hpbass';xml=ET.parse(patch);node=xml.getroot().find('BassSettings')
        old=float(node.get('advOscAPhase','0'))
        phase=round(((old+delta)%1)*1000)/1000%1
        node.set('advOscAPhase',f'{phase:.3f}');xml.write(patch,encoding='utf-8',xml_declaration=True)
        result.append(dict(id=row['id'],phase=phase,before_correlation=float(np.dot(a,b)/(np.linalg.norm(a)*np.linalg.norm(b)))))
    (WORK/'phase_alignment.json').write_text(json.dumps(result,indent=2)+'\n')
    print('Aligned all 48 oscillator phases to their native sample layers; rerender ab to verify.')


def install():
    rows=manifest();by_old={r['old_name']:r for r in rows};by_new={r['name']:r for r in rows}
    assets=ROOT/'Source/Bass808/Factory/BoomBap';assets.mkdir(parents=True,exist_ok=True)
    for r in rows:
        shutil.copy2(WORK/'patches'/f'{r["id"]}.hpbass',assets/f'{r["id"]}.hpbass')
    old=[];replaced=0
    for filename in ['BassFactoryPresets.inc','BassFactoryPresetsLater.inc']:
        path=ROOT/'Source/Bass808'/filename;lines=[]
        for line in path.read_text().splitlines():
            match=re.match(r'\{ "Boom Bap", "([^"]+)",',line.strip())
            if match:
                row=by_old.get(match[1]) or by_new.get(match[1])
                if row is None:raise ValueError(match[1])
                if not re.search(r',\s*\d+\s*\},',line):old.append(line)
                line=f'{{ "Boom Bap", "{row["name"]}", "advEngine=1", {int(row["id"][2:])} }},'
                replaced+=1
            lines.append(line)
        path.write_text('\n'.join(lines)+'\n',encoding='utf-8')
    assert replaced==48
    # Keep retired settings only for recognition of old saved factory copies, outside the sound browser.
    peer=ROOT.parent/'HPDG/Source/Bass808/BassFactoryPresets.inc'
    if peer.exists():
        old.extend(line for line in peer.read_text().splitlines() if line.strip().startswith('{ "Boom Bap",'))
    retired=ROOT/'Source/Bass808/BassRetiredPresets.inc';text=retired.read_text();seen=set(text.splitlines())
    addition=[line for line in dict.fromkeys(old) if line not in seen and not re.search(r',\s*\d+\s*\},',line)]
    if addition:retired.write_text(text.rstrip()+'\n// Replaced Boom Bap factory settings (2026-12-02); saved-project recognition only.\n'+'\n'.join(addition)+'\n',encoding='utf-8')
    print('Installed 48 resource patches in their original program slots; retired settings retained for saved-project recognition.')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=['prepare','make','render','level','final','ab','align','install'])
    parser.add_argument('--work',type=Path,default=WORK)
    parser.add_argument('--source',type=Path,default=DEFAULT_SOURCE)
    parser.add_argument('--exe',type=Path,default=DEFAULT_EXE)
    args=parser.parse_args()
    WORK=args.work.resolve()
    if args.action=='prepare':prepare(args.source)
    elif args.action=='make':make(args.exe)
    elif args.action=='render':renders(args.exe)
    elif args.action=='level':level()
    elif args.action=='final':renders(args.exe,'final')
    elif args.action=='ab':renders(args.exe,'ab',True)
    elif args.action=='align':align()
    elif args.action=='install':install()
