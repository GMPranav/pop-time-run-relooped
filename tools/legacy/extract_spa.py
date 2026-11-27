import os
import sys
import json
import struct
import shutil
import lz4.block
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

AES_KEY = bytes.fromhex('0102030405060708070605040302010a')
AES_IV = b'\x00' * 16
VIGENERE_KEY = 'UBICOSMOS'

def decrypt_vigenere(name, key=VIGENERE_KEY):
    res = []
    k_idx = 0
    k_len = len(key)
    for c in name:
        if 'A' <= c <= 'Z':
            shift = ord(key[k_idx]) - ord('A')
            res.append(chr((ord(c) - ord('A') - shift) % 26 + ord('A')))
            k_idx = (k_idx + 1) % k_len
        elif 'a' <= c <= 'z':
            shift = ord(key[k_idx]) - ord('A')
            res.append(chr((ord(c) - ord('a') - shift) % 26 + ord('a')))
            k_idx = (k_idx + 1) % k_len
        else:
            res.append(c)
    return ''.join(res)

def decrypt_aes_cbc(data):
    cipher = Cipher(algorithms.AES(AES_KEY), modes.CBC(AES_IV))
    decryptor = cipher.decryptor()
    dec = decryptor.update(data) + decryptor.finalize()
    pad_len = dec[-1]
    if 1 <= pad_len <= 16 and all(b == pad_len for b in dec[-pad_len:]):
        return dec[:-pad_len]
    return dec

def decompress_spark(data):
    if len(data) < 8:
        return data
    uncompressed_size, comp_id = struct.unpack('<II', data[:8])
    if comp_id == 1: # LZ4
        try:
            return lz4.block.decompress(data[8:], uncompressed_size=uncompressed_size)
        except Exception as e:
            return data
    return data

def process_file_data(data, original_name):
    if original_name.endswith('.spd'):
        dec = decrypt_aes_cbc(data)
        real_name = decrypt_vigenere(original_name[:-4])
        if real_name.endswith('.compressed'):
            final_name = real_name[:-11]
            decomp = decompress_spark(dec)
            return final_name, decomp
        else:
            return real_name, dec
    else:
        # Already plaintext
        return original_name, data

def extract_spa(spa_path, output_dir):
    print(f'Extracting {spa_path} -> {output_dir}...')
    if os.path.exists(output_dir):
        shutil.rmtree(output_dir)
    os.makedirs(output_dir, exist_ok=True)
    
    with open(spa_path, 'rb') as f:
        hdr = f.read(5)
        toc_size, is_enc = struct.unpack('<IB', hdr)
        enc_toc = f.read(toc_size)
        base_offset = 5 + toc_size
        
        if is_enc:
            dec_toc = decrypt_aes_cbc(enc_toc)
        else:
            dec_toc = enc_toc
            
        json_str = dec_toc.rstrip(b'\x00').decode('utf-8', errors='ignore')
        json_str = json_str[:json_str.rfind('}') + 1]
        toc = json.loads(json_str)
        
        total_extracted = 0
        
        def extract_dir(node, current_path):
            nonlocal total_extracted
            # Extract files in this dir
            for f_entry in node.get('f', []):
                raw_n = f_entry['n']
                off = f_entry['o']
                size = f_entry['s']
                
                f.seek(base_offset + off)
                chunk = f.read(size)
                
                final_name, final_data = process_file_data(chunk, raw_n)
                out_file_path = os.path.join(current_path, final_name)
                os.makedirs(os.path.dirname(out_file_path), exist_ok=True)
                with open(out_file_path, 'wb') as out_f:
                    out_f.write(final_data)
                total_extracted += 1

            # Recurse into subdirs
            for sub_d in node.get('d', []):
                dname = sub_d.get('n', '') # Directory names are already plaintext!
                sub_path = os.path.join(current_path, dname) if dname else current_path
                extract_dir(sub_d, sub_path)

        extract_dir(toc, output_dir)
        print(f'Successfully extracted {total_extracted} files from {spa_path}!')

if __name__ == '__main__':
    app_dir = r'com.ubisoft.poprunner_2.0.5_decrypted\Payload\POPTR_UP4HotFix_PROD205_CL23498_F.app'
    extract_spa(os.path.join(app_dir, 'Spark2Engine.spa'), 'extracted_Spark2Engine')
    extract_spa(os.path.join(app_dir, r'Spark2Projects\PoPRunner.spa'), 'extracted_PoPRunner')
