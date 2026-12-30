import sys; _A=sys.argv[1:]
import grip3, grip_sim as G, pen, numpy as np, json
S=grip3.solve(json.loads(_A[0])); 
for s in 'rl':
    r=S['rigs'][s]; V=G.skin_pose(r,S['bones'][s]); d=pen.inside_depth(S['fr'],V)
    os=sorted({r.vbones[k][0] for k in np.nonzero(d>0.15)[0]})
    for o in os:
        idx=[k for k in np.nonzero(d>0.15)[0] if r.vbones[k][0]==o]
        Q=np.array([np.r_[S['fr'].to2(V[k])[0],S['fr'].to2(V[k])[1],d[k]] for k in idx])
        print(s,o,len(idx),'x[%.1f,%.1f] y[%.1f,%.1f] h[%.1f,%.1f] max %.2f'%(Q[:,0].min(),Q[:,0].max(),Q[:,1].min(),Q[:,1].max(),Q[:,2].min(),Q[:,2].max(),Q[:,3].max()))
