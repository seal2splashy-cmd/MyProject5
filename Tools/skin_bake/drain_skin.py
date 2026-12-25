"""drain_skin.py - the husks' skin with the blood gone out of it, for the woman who was cut in half (Tools/build_teke_blender.py).
    python Tools/skin_bake/drain_skin.py <folder with T_Husk_BC_AH.png and T_HuskHead_BC_AH.png> <out folder>
Same marks, veins and sores; paler, and nearly no colour in it. Made from MetaHuman maps, so none of it goes in the repo."""
import cv2,numpy as np,sys
S,D=sys.argv[1:3]
for n,o in (("T_Husk_BC_AH","T_Teke_BC_AH"),("T_HuskHead_BC_AH","T_TekeHead_BC_AH")):
    a=cv2.imread(S+'/'+n+'.png').astype(np.float32)/255; l=np.where(a<.04045,a/12.92,((a+.055)/1.055)**2.4); y=(l@np.float32([.0722,.7152,.2126]))[...,None]
    pale=y**.72*.62; tint=np.float32([1.10,1.02,.93]); chroma=l/np.maximum(y,1e-4); c=pale*tint*(chroma**.42); c=np.clip(c,0,1)
    out=np.where(c<.0031308,c*12.92,1.055*c**(1/2.4)-.055); cv2.imwrite(D+'/'+o+'.png',(out*255+.5).astype(np.uint8)); print(o,y.mean(),c.reshape(-1,3).mean(0)[::-1])
