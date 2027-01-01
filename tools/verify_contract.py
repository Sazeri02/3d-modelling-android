"""Fail on JNI signature, string format or shared enum drift, without loading Android."""
from pathlib import Path
import re
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
kotlin = root / 'app/src/main/java/com/sazeri/thumbmesh/core'
cpp = root / 'app/src/main/cpp'
native = (cpp / 'native_bridge.cpp').read_text()
api = (kotlin / 'NativeEngine.kt').read_text()
models = (kotlin / 'Models.kt').read_text()
headers = '\n'.join(path.read_text() for path in (root / 'engine/include/thumbmesh').glob('*.hpp'))
headers += (cpp / 'renderer.hpp').read_text()
types = dict(Int='jint', Float='jfloat', Boolean='jboolean', Long='jlong', String='jstring',
             FloatArray='jfloatArray', IntArray='jintArray', Unit='void')

expected = {}
for name, args, result in re.findall(r'external fun (\w+)\(([^)]*)\)(?:\s*:\s*(\w+))?', api):
    expected[name] = (types[result or 'Unit'], [types[t] for t in re.findall(r':\s*(\w+)', args)])
actual = {}
for result, name, args in re.findall(r'JNIEXPORT (\w+) JNICALL\s+Java_com_sazeri_thumbmesh_core_NativeEngine_(\w+)\s*\(([^)]*)\)', native):
    actual[name] = (result, [p.strip().split()[0] for p in args.split(',')[2:]])
assert expected and expected == actual, [(n, expected.get(n), actual.get(n))
    for n in expected.keys() | actual.keys() if expected.get(n) != actual.get(n)]
count = 0
for name, body in re.findall(r'enum class (\w+)\([^{]+\)\s*\{([^}]+)', models):
    java = dict(re.findall(r'^\s*(\w+)\((\d+),', body, re.M))
    if name == 'ToolMode':
        assert java == dict(Select='0',Move='1',Rotate='2',Scale='3',BoxSelect='8',Extrude='4',Inset='5',Bevel='6',LoopCut='7')
    else:
        key = 'ModalOpType' if name == 'ModalOpKind' else name
        match = re.search(r'enum class '+key+r'\s*[^{]*\{([^}]+)', headers)
        assert match, name
        mapping = dict(re.findall(r'(\w+)\s*=\s*(\d+)', match[1]))
        assert java and all(mapping.get(k)==v for k,v in java.items()), (name,java,mapping)
    count += 1
assert count >= 10
print(len(expected), 'JNI signatures and', count, 'shared enum contracts checked')

# A translated formatter must accept exactly the arguments used at its call site.
def message_contract(directory):
    messages = {}
    for item in ET.parse(root / 'app/src/main/res' / directory / 'strings.xml').getroot():
        if item.tag != 'string':
            continue
        key = item.attrib['name']
        text = ''.join(item.itertext()).replace('%%', '')
        assert key not in messages and text.strip(), (directory, key)
        args = re.findall(r'%\d+\$[.\d]*[a-zA-Z]', text)
        assert len(args) == text.count('%'), (directory, key, text)
        messages[key] = sorted(args)
    return messages


default = message_contract('values')
arabic = message_contract('values-ar')
assert default and default == arabic, [(key, default.get(key), arabic.get(key))
    for key in default.keys() | arabic.keys() if default.get(key) != arabic.get(key)]
print(len(default), 'English and Arabic messages with matching formatting arguments')
