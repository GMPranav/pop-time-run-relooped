import struct, numpy as np
def quat_mat(q):
    x,y,z,w=q; n=np.sqrt(x*x+y*y+z*z+w*w); x,y,z,w=x/n,y/n,z/n,w/n
    return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
def read_skel(path):
    b=open(path,'rb').read()
    n,=struct.unpack_from('<I',b,0x10)
    off,=struct.unpack_from('<I',b,0x18); base=0x18+off
    nh,=struct.unpack_from('<I',b,0x3c)
    par=[-1]*n
    for i in range(nh):
        j,p=struct.unpack_from('<HH',b,0x40+4*i)
        par[j]= -1 if p==0x7fff else p
    M=[]
    for j in range(n):
        f=struct.unpack_from('<12f',b,base+48*j)
        R=quat_mat(f[0:4]); t=np.array(f[4:7]); s=np.array(f[8:11])
        L=np.eye(4); L[:3,:3]=R*s; L[:3,3]=t
        W=L if par[j]<0 else M[par[j]]@L
        M.append(W)
    return n,par,np.array(M)
if __name__=='__main__':
    import sys
    n,par,M=read_skel(sys.argv[1])
    for j in range(n): print(j,par[j],np.round(M[j][:3,3],1))
