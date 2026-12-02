"""Independent measurements of native HPDG808 renders; no synthesis is performed here."""
import argparse
import json
import math
from pathlib import Path
import numpy as np
import soundfile as sf
from scipy.signal import correlate, find_peaks, resample_poly

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT/'build/boombap-2026-12-02'


def load(path):
    audio, rate = sf.read(path, always_2d=True)
    assert np.isfinite(audio).all(), path
    return audio, rate


def db(value):
    return float(20*np.log10(max(float(value), 1e-12)))


def harmonics(audio, rate, hz):
    x=audio[int(.20*rate):int(.35*rate)].mean(axis=1)
    t=np.arange(len(x))/rate
    x=x*np.hanning(len(x))
    return np.array([abs(np.sum(x*np.exp(-2j*np.pi*h*hz*t))) for h in range(1,21)])


def measured_pitch(audio, rate, expected, start, end):
    # NSDF, a fresh estimate around the expected fundamental; no octave forgiveness.
    x=resample_poly(audio[int(start*rate):int(end*rate)].mean(axis=1),12000,rate)
    x-=x.mean()
    ac=correlate(x,x,mode='full',method='fft')[len(x)-1:]
    cs=np.r_[0,np.cumsum(x*x)];lags=np.arange(len(x))
    ns=2*ac/(cs[len(x)-lags]+cs[-1]-cs[lags]+1e-20)
    peaks,_=find_peaks(ns)
    peaks=peaks[(peaks>12000/(expected*1.08))&(peaks<12000/(expected*.92))]
    assert len(peaks), (expected,start,end)
    k=peaks[np.argmax(ns[peaks])]
    delta=.5*(ns[k-1]-ns[k+1])/(ns[k-1]-2*ns[k]+ns[k+1])
    hz=12000/(k+delta)
    return 1200*math.log2(hz/expected),float(ns[k])


def fidelity(rows):
    result=[]
    for row in rows:
        original,sr=load(row['source'])
        synth,rate=load(WORK/'ab'/f'{row["id"]}_synth.wav')
        sample,_=load(WORK/'ab'/f'{row["id"]}_sample.wav')
        a=harmonics(original,sr,row['rootHz'])
        b=harmonics(synth,rate,row['rootHz'])
        c=harmonics(sample,rate,row['rootHz'])
        cosine=lambda x,y:float(np.dot(x,y)/(np.linalg.norm(x)*np.linalg.norm(y)))
        cents,q=measured_pitch(synth,rate,row['rootHz'],.30,.60)
        s1=synth[int(.3*rate):int(.6*rate)].mean(axis=1)
        s2=sample[int(.3*rate):int(.6*rate)].mean(axis=1)
        correlation=float(np.dot(s1,s2)/(np.linalg.norm(s1)*np.linalg.norm(s2)))
        result.append(dict(id=row['id'],source=row['original'],cosine_synth=cosine(a,b),
                           cosine_sample=cosine(a,c),synth_cents=cents,periodicity=q,layer_correlation=correlation,
                           dominant_original=int(a.argmax()+1),dominant_synth=int(b.argmax()+1)))
    (WORK/'fidelity.json').write_text(json.dumps(result,indent=2)+'\n')
    assert min(r['cosine_synth'] for r in result)>.99
    assert all(r['dominant_original']==r['dominant_synth'] for r in result)
    assert max(abs(r['synth_cents']) for r in result)<2
    assert min(r['layer_correlation'] for r in result)>.98
    print('PASS 48 synth/source harmonic profiles:',min(r['cosine_synth'] for r in result))


def specs(rows):
    lines=[]
    for row in rows:
        for rate in (44100,48000,96000):
            for note in (24,28,36,40,48):
                lines.append(f'{row["id"]}_n{note}_r{rate}_b256|@{WORK/"patches"/(row["id"]+".hpbass")}|{note}:0:2||{rate}:256')
    for row in [rows[i] for i in (0,8,16,32,40)]:
        for block in (64,1024):
            lines.append(f'{row["id"]}_n36_r48000_b{block}|@{WORK/"patches"/(row["id"]+".hpbass")}|36:0:2||48000:{block}')
    (WORK/'matrix_spec.txt').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print(f'{len(lines)} native render specifications')


def audio_check(rows):
    result=[]
    for row in rows:
        for rate in (44100,48000,96000):
            for note in (24,28,36,40,48):
                name=f'{row["id"]}_n{note}_r{rate}_b256'
                audio,sr=load(WORK/'matrix'/(name+'.wav'));assert sr==rate
                expected=440*2**((note-69)/12)
                c1,q1=measured_pitch(audio,rate,expected,.25,.50)
                c2,q2=measured_pitch(audio,rate,expected,.60,.85)
                active=audio[int(.10*rate):int(.65*rate)]
                body=audio[int(.35*rate):int(.90*rate)]
                mid=body.mean(axis=1);side=.5*(body[:,0]-body[:,1]);window=np.hanning(len(body))
                spectrum=np.abs(np.fft.rfft(mid*window))**2
                side_spectrum=np.abs(np.fft.rfft(side*window))**2
                hz=np.fft.rfftfreq(len(mid),1/rate)
                high=float(spectrum[hz>2000].sum()/max(spectrum.sum(),1e-20))
                low_side=db(np.sqrt(side_spectrum[hz<120].sum()/max(spectrum[hz<120].sum(),1e-20)))
                # Integer number of played periods keeps waveform phase from biasing DC.
                length=round(math.floor(.45*expected)*rate/expected)
                dc_window=audio[int(.35*rate):int(.35*rate)+length]
                dc=db(abs(dc_window.mean())/np.sqrt(np.mean(dc_window*dc_window)))
                truepeak=db(np.max(np.abs(resample_poly(audio,4,1,axis=0))))
                r=dict(id=row['id'],rate=rate,note=note,rms_db=db(np.sqrt(np.mean(active*active))),
                       true_peak_db=truepeak,cents_early=c1,cents_held=c2,periodicity=min(q1,q2),
                       high_2k_share=high,low_side_db=low_side,dc_to_rms_db=dc,
                       max_body_step_db=db(np.max(np.abs(np.diff(body,axis=0)))),
                       released_peak_db=db(np.max(np.abs(audio[int(1.40*rate):]))))
                result.append(r)
    blocks=[]
    for row in [rows[i] for i in (0,8,16,32,40)]:
        base,_=load(WORK/'matrix'/f'{row["id"]}_n36_r48000_b256.wav')
        for block in (64,1024):
            other,_=load(WORK/'matrix'/f'{row["id"]}_n36_r48000_b{block}.wav')
            blocks.append(dict(id=row['id'],block=block,max_error=float(np.max(np.abs(base-other)))))
    failures=[]
    for r in result:
        if max(abs(r['cents_early']),abs(r['cents_held']))>3 or r['periodicity']<.98:failures.append((r,'pitch'))
        if r['true_peak_db']> -1 or r['high_2k_share']>.001 or r['max_body_step_db']> -20:failures.append((r,'level/high/step'))
        if r['released_peak_db']> -100 or r['dc_to_rms_db']> -35:failures.append((r,'release/DC'))
        if r['note']==36 and not -16.3<r['rms_db']< -15.7:failures.append((r,'C2 leveling'))
    if max(r['max_error'] for r in blocks)>1e-6:failures.append(('buffer','variance'))
    output=dict(renders=len(result)+len(blocks),failures=failures,measurements=result,buffers=blocks,
                summary=dict(max_cents=max(max(abs(r['cents_early']),abs(r['cents_held'])) for r in result),
                             max_true_peak_db=max(r['true_peak_db'] for r in result),
                             max_high_share=max(r['high_2k_share'] for r in result),
                             c2_rms_range=[min(r['rms_db'] for r in result if r['note']==36),max(r['rms_db'] for r in result if r['note']==36)]))
    (WORK/'audio_qa.json').write_text(json.dumps(output,indent=2)+'\n')
    print(json.dumps({k:v for k,v in output.items() if k not in ('measurements','buffers')},indent=2))
    assert not failures


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=['specs','audio','fidelity'])
    parser.add_argument('--work',type=Path,default=WORK)
    args=parser.parse_args();WORK=args.work.resolve()
    rows=json.loads((WORK/'manifest.json').read_text(encoding='utf-8'))
    if args.action=='specs':specs(rows)
    elif args.action=='audio':audio_check(rows)
    else:fidelity(rows)
