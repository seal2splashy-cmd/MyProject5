"""the pictures out of a Meshy .glb: tex.py in.glb outdir name"""
import json,struct,sys,io
from PIL import Image
b=open(sys.argv[1],'rb').read(); n=struct.unpack('<I',b[12:16])[0]; J=json.loads(b[20:20+n]); B=b[28+n:]
m=J['materials'][0]; p=m.get('pbrMetallicRoughness',{}); print(sys.argv[3],m.get('name'),{k:v for k,v in p.items() if 'Factor' in k})
for k,t in (('bc',p.get('baseColorTexture')),('orm',p.get('metallicRoughnessTexture')),('n',m.get('normalTexture'))):
    if not t: print('  no',k); continue
    i=J['images'][J['textures'][t['index']]['source']]; v=J['bufferViews'][i['bufferView']]; o=v.get('byteOffset',0); d=B[o:o+v['byteLength']]; im=Image.open(io.BytesIO(d)); e='png' if im.format=='PNG' else 'jpg'; f='%s/T_%s_%s.%s'%(sys.argv[2],sys.argv[3],k,e); open(f,'wb').write(d); print('  ',f,im.size,len(d)//1024)
