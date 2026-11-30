from pathlib import Path
import numpy as np, wave
ROOT=Path(__file__).resolve().parents[2]/"assets/samples/development"
ROOT.mkdir(parents=True,exist_ok=True)
for i in range(16):
 rng=np.random.default_rng(404+i); t=np.arange(24000)/48000; noise=rng.normal(0,1,len(t)); kind=i//4
 if kind==0: y=np.sin(2*np.pi*(48*t+(80+i*5)*.035*(1-np.exp(-t/.035))))*np.exp(-t*(12+i))
 elif kind==1: y=(.7*noise+.3*np.sin(2*np.pi*(160+i*8)*t))*np.exp(-t*18)
 elif kind==2: y=np.diff(noise,prepend=0)*np.exp(-t*(35+i*3))
 else: y=(np.sin(2*np.pi*(55+5*(i-12))*t)+.2*np.sin(2*np.pi*(110+10*(i-12))*t))*np.exp(-t*7)
 y*=np.minimum(t/.002,1)*np.minimum((.5-t)/.01,1); y=y/max(abs(y))*.75
 q=np.round(y*8388607).astype(np.int32); b=q.astype('<i4').view(np.uint8).reshape(-1,4)[:,:3].tobytes()
 with wave.open(str(ROOT/f'plf-{i+1:02}.wav'),'wb') as w: w.setparams((1,3,48000,0,'NONE','not compressed')); w.writeframes(b)
