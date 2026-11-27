import os
import sys
import glob

sys.path.insert(0, os.path.dirname(__file__))
from extract_spa import process_file_data

def decrypt_all_loose_spds(base_dir, out_dir):
    print(f'Scanning for loose .spd files in {base_dir}...')
    spd_files = glob.glob(os.path.join(base_dir, '**', '*.spd'), recursive=True)
    print(f'Found {len(spd_files)} loose .spd files.')
    
    success = 0
    for spd_path in spd_files:
        rel_path = os.path.relpath(spd_path, base_dir)
        rel_dir = os.path.dirname(rel_path)
        filename = os.path.basename(spd_path)
        
        with open(spd_path, 'rb') as f:
            data = f.read()
            
        real_name, content = process_file_data(data, filename)
        
        out_target_dir = os.path.join(out_dir, rel_dir)
        os.makedirs(out_target_dir, exist_ok=True)
        out_target_file = os.path.join(out_target_dir, real_name)
        
        with open(out_target_file, 'wb') as f:
            f.write(content)
            
        success += 1
        
    print(f'Successfully decrypted and decompressed {success} files to {out_dir}!')

if __name__ == '__main__':
    app_dir = r'com.ubisoft.poprunner_2.0.5_decrypted\Payload\POPTR_UP4HotFix_PROD205_CL23498_F.app'
    decrypt_all_loose_spds(os.path.join(app_dir, 'Spark2Projects'), 'extracted_Spark2Projects_loose')
