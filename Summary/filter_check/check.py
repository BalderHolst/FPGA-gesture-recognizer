"""Fixed-point check of the PL filters (IMU_vivado/IIR.vhd and the FIR core) in xsim.

Run from the repository root: `check.py w` writes x.txt; simulate tb.v with IIR.vhd and
the simulation netlist of the FIR core (replace FIRMOD with its module name), which writes
iir.txt and fir.txt; `check.py c` compares them with the floating-point filters.
"""
import sys,glob,json,pathlib,numpy as np
from scipy import signal
S=str(pathlib.Path(__file__).resolve().parent)+'/'
def stim():
    X=[]
    for g in('circle','square','triangle','stroke','idle'):
        for p in sorted(glob.glob(f'Data_augment/data_split/val/{g}/*.csv'))[:3]:
            a=np.loadtxt(p,delimiter=',',skiprows=1); X.append(a[:,1]); X.append(a[:,5])
    rng=np.random.default_rng(0); fs=np.r_[np.full(150,32767),np.full(150,-32768),np.tile(np.r_[np.full(7,32767),np.full(7,-32768)],20),rng.integers(-32768,32768,1000)]
    return np.concatenate(X+[fs]).round().astype(int),sum(map(len,X))
if sys.argv[1]=='w':
    x,n=stim(); np.savetxt(S+'x.txt',x,'%d'); print(len(x),n,x.min(),x.max())
else:
    x,n=stim(); y={k:np.loadtxt(S+k+'.txt').astype(np.int64) for k in('iir','fir')}
    b=signal.firwin(31,8,fs=104); sb,sa=signal.butter(2,8,fs=104)
    bq=np.rint(b*32768).astype(int); B=[2825,5650,2825]; A=[-87353,33118]
    e=[];x1=x2=y1=y2=0
    for v in x:
        x0=int(v)<<15; y0=max(-2**31,min(2**31-1,(B[0]*x0+B[1]*x1+B[2]*x2-A[0]*y1-A[1]*y2)>>16)); e.append(y0); x2,x1,y2,y1=x1,x0,y1,y0
    em={'iir':np.array(e),'fir':np.convolve(x,bq)[:len(x)]}
    ref={'iir':signal.lfilter(sb,sa,x.astype(float)),'fir':signal.lfilter(b,1,x.astype(float))}; out={}
    for k in y:
        d=len(y[k]); err=y[k]/32768-ref[k][:d]
        out[k]=dict(samples=int(d),expected_samples=len(x),matches_integer_model=bool(np.array_equal(y[k],em[k][:d])),recordings_max_error_counts=float(abs(err[:n]).max()),recordings_rms_error_counts=float(np.sqrt((err[:n]**2).mean())),full_scale_max_error_counts=float(abs(err[n:]).max()),peak_output_counts=float(abs(y[k]).max()/32768),overflow_limit_counts=65536)
        print(k,out[k])
    json.dump(out,open(S+'result.json','w'),indent=1)
