def quat_to_gl_matrix(qx, qy, qz, qw):
    # Returns column-major 4x4 matrix
    return [
        1.0 - 2.0 * (qy * qy + qz * qz), 2.0 * (qx * qy + qz * qw), 2.0 * (qx * qz - qy * qw), 0.0,
        2.0 * (qx * qy - qz * qw), 1.0 - 2.0 * (qx * qx + qz * qz), 2.0 * (qy * qz + qx * qw), 0.0,
        2.0 * (qx * qz + qy * qw), 2.0 * (qy * qz - qx * qw), 1.0 - 2.0 * (qx * qx + qy * qy), 0.0,
        0.0, 0.0, 0.0, 1.0
    ]

def mat4_mul(a, b): # column-major
    c = [0.0]*16
    for col in range(4):
        for row in range(4):
            val = 0.0
            for k in range(4):
                val += a[k*4 + row] * b[col*4 + k]
            c[col*4 + row] = val
    return c

import math

def get_camera_view_matrix(px, py, pz, qx, qy, qz, qw):
    # 1. R_x(-90)
    # [ 1,  0,  0, 0 ]
    # [ 0,  0,  1, 0 ]
    # [ 0, -1,  0, 0 ]
    # [ 0,  0,  0, 1 ]
    # column-major:
    rx90 = [
        1.0, 0.0,  0.0, 0.0,
        0.0, 0.0, -1.0, 0.0,
        0.0, 1.0,  0.0, 0.0,
        0.0, 0.0,  0.0, 1.0
    ]
    # 2. View rot with -qx, -qy, -qz, qw
    vrot = quat_to_gl_matrix(-qx, -qy, -qz, qw)
    
    # 3. Translation -px, -py, -pz
    trans = [
        1.0, 0.0, 0.0, 0.0,
        0.0, 1.0, 0.0, 0.0,
        0.0, 0.0, 1.0, 0.0,
        -px, -py, -pz, 1.0
    ]
    
    # M = rx90 * vrot * trans
    return mat4_mul(mat4_mul(rx90, vrot), trans)

def get_camera_proj_matrix(fov_y, aspect, near_c, far_c):
    ymax = near_c * math.tan(fov_y * 0.5)
    xmax = ymax * aspect
    # glFrustum column-major:
    return [
        near_c / xmax, 0.0, 0.0, 0.0,
        0.0, near_c / ymax, 0.0, 0.0,
        0.0, 0.0, -(far_c + near_c)/(far_c - near_c), -1.0,
        0.0, 0.0, -(2.0 * far_c * near_c)/(far_c - near_c), 0.0
    ]

# Camera
pitch = -math.pi / 7.0
sp = math.sin(pitch * 0.5); cp = math.cos(pitch * 0.5)
V = get_camera_view_matrix(1.7, 113.28, 4.5, sp, 0.0, 0.0, cp)
P = get_camera_proj_matrix(1.26796, 640.0/1136.0, 0.1, 3500.0)
VP = mat4_mul(P, V)

def project_point(vp, x, y, z):
    # col-major vp * [x, y, z, 1]
    px = vp[0]*x + vp[4]*y + vp[8]*z + vp[12]
    py = vp[1]*x + vp[5]*y + vp[9]*z + vp[13]
    pz = vp[2]*x + vp[6]*y + vp[10]*z + vp[14]
    pw = vp[3]*x + vp[7]*y + vp[11]*z + vp[15]
    return px/pw, py/pw, pz/pw

ndc_x, ndc_y, ndc_z = project_point(VP, 2.925, 118.08, 0.2)
print(f"Node 1 via exact OpenGL matrix: NDC=({ndc_x:.3f}, {ndc_y:.3f})")
print(f"Screen pos: ({(ndc_x+1)/2:.3f}, {(1-ndc_y)/2:.3f})")
