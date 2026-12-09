# Lance les 28 simulations des tables (triangle, scie, carré de 27,5 Hz à 7 040 Hz, impulsion à 110 Hz)
# et écrit tables.npy pour tablesvco.py.
#
# Usage : python simvco_tables.py <ngspice_con.exe> <dossier de sortie>
import sys, os, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import simvco as S
from concurrent.futures import ThreadPoolExecutor
FORMES={'tri':-5.0,'saw':-1.7,'sq':1.93,'nar':4.0}
FREQS=[27.5*2**i for i in range(9)]
def cas(nom,w,f):
    T=1/f; tstop=max(0.15,0.06+12*T); step=f"{min(1e-6,T/2000):.3g}"
    name=f"{nom}_{f:g}"; data=os.path.join(S.OUT,name+'.dat')
    if not os.path.exists(data):
        S.run(name,S.netlist(w,S.C63*4.75*f,tstop,step,data,"v(out151) v(a)"))
    x=np.loadtxt(data); t=x[:,0]; y=x[:,1]; a=x[:,3]
    m=t>t[-1]-10*T; tt,yy,aa=t[m],y[m],a[m]
    dd=np.diff(aa); j=np.where(dd>0.3*dd.max())[0]; j=j[np.r_[True,np.diff(j)>5]]
    fm=(len(j)-1)/(tt[j[-1]]-tt[j[0]])
    pers=[np.interp(np.linspace(tt[j[k]],tt[j[k+1]],4096,endpoint=False),tt,yy) for k in range(8)]
    return nom,f,fm,np.mean(pers,0)
jobs=[(n,w,f) for n,w in FORMES.items() for f in FREQS if n!='nar' or f==110]
with ThreadPoolExecutor(6) as ex: res=list(ex.map(lambda a:cas(*a),jobs))
np.save(os.path.join(S.OUT,'tables.npy'),np.array([(r[0],r[1],r[2],r[3]) for r in res],dtype=object),allow_pickle=True)
for r in res: print(r[0],r[1],round(r[2],2),round(r[3].max()-r[3].min(),3))
