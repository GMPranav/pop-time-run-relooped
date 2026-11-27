import os
import glob
import re

def main():
    def_files = (
        glob.glob('extracted_PoPRunner/**/*.def', recursive=True) +
        glob.glob('extracted_Spark2Projects_loose/**/*.def', recursive=True) +
        glob.glob('extracted_Spark2Engine/**/*.def', recursive=True)
    )
    
    all_bindings = set()
    module_bindings = {}
    
    for path in def_files:
        with open(path, 'r', errors='ignore') as f:
            text = f.read()
            m = re.search(r'Bindings\s*=\s*\{([^}]+)\}', text, re.S)
            if m:
                found = re.findall(r'"([^"]+)"', m.group(1))
                if found:
                    mod_name = os.path.basename(path)
                    module_bindings[mod_name] = found
                    for b in found:
                        all_bindings.add(b)
                        
    print(f'Total distinct Bindings found: {len(all_bindings)}')
    for b in sorted(all_bindings):
        print(f'  - {b}')

    native_classes = set()
    lua_files = (
        glob.glob('extracted_Spark2Engine/**/*.lua', recursive=True) +
        glob.glob('extracted_PoPRunner/**/*.lua', recursive=True) +
        glob.glob('extracted_Spark2Projects_loose/**/*.lua', recursive=True)
    )
    for path in lua_files:
        with open(path, 'r', errors='ignore') as f:
            text = f.read()
            for m in re.findall(r'"(Native[A-Za-z0-9_]+)"', text):
                native_classes.add(m)

    print(f'\nTotal Native classes referenced in Lua ({len(native_classes)}):')
    for c in sorted(native_classes):
        print(f'  - {c}')

if __name__ == '__main__':
    main()
