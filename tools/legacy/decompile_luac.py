import os
import glob
import subprocess

def decompile_all_luac(base_dir):
    luac_files = glob.glob(os.path.join(base_dir, '**', '*.luac32'), recursive=True)
    print(f'Found {len(luac_files)} luac32 files to decompile.')
    
    success = 0
    errors = 0
    for luac_path in luac_files:
        # Destination .lua file (e.g. compiled1.luac32 -> compiled1.lua)
        lua_path = os.path.splitext(luac_path)[0] + '.lua'
        cmd = ['java', '-jar', 'tools/unluac.jar', luac_path]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode == 0:
            with open(lua_path, 'w', encoding='utf-8') as f:
                f.write(res.stdout)
            success += 1
        else:
            print(f'Error decompiling {luac_path}: {res.stderr}')
            errors += 1
            
    print(f'Decompilation completed! Success: {success}, Errors: {errors}')

if __name__ == '__main__':
    decompile_all_luac('extracted_PoPRunner')
