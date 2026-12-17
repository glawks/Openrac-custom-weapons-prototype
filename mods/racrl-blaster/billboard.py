# SPDX-License-Identifier: GPL-3.0-or-later
"""One original, non-game soft disc shared by world effects. Uses the stock GLB loader."""
import zlib,struct,json,math

def stage(folder,owned):
    def write(name,data):
        path=folder/name
        with path.open('xb') as f:
            owned.append(path)
            f.write(data)
    def chunk(tag,data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    raw=bytearray()
    for y in range(64):
        raw.append(0)
        for x in range(64):
            r=math.hypot(x-31.5,y-31.5)/32
            raw.extend((255,255,255,round(255*max(0,1-r)**2)))
    write('falloff.png',b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',64,64,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b''))
    vertices=[-.5,-.5,0,.5,-.5,0,.5,.5,0,-.5,.5,0]
    data=struct.pack('<32f6H',*vertices,*([0,0,1]*4),0,0,1,0,1,1,0,1,0,1,2,0,2,3)
    scene=dict(asset={'version':'2.0'},scene=0,scenes=[dict(nodes=[0])],nodes=[dict(mesh=0)],
        buffers=[dict(byteLength=len(data))],
        bufferViews=[dict(buffer=0,byteOffset=o,byteLength=n) for o,n in [(0,48),(48,48),(96,32),(128,12)]],
        accessors=[dict(bufferView=i,componentType=5126 if i<3 else 5123,count=4 if i<3 else 6,type=t)
                   for i,t in enumerate(['VEC3','VEC3','VEC2','SCALAR'])],
        images=[dict(uri='falloff.png')],textures=[dict(source=0)],
        materials=[dict(doubleSided=True,alphaMode='BLEND',pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0.))],
        meshes=[dict(primitives=[dict(attributes=dict(POSITION=0,NORMAL=1,TEXCOORD_0=2),indices=3,material=0)])])
    scene['accessors'][0].update(min=[-.5,-.5,0],max=[.5,.5,0])
    j=json.dumps(scene).encode()
    j+=b' '*(-len(j)%4)
    write('falloff.glb',struct.pack('<4sIII4s',b'glTF',2,28+len(j)+len(data),len(j),b'JSON')+j+struct.pack('<I4s',len(data),b'BIN\0')+data)
