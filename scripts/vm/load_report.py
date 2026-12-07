import json, sys
d = json.load(open(sys.argv[1]))
def find(o):
    if isinstance(o, dict):
        for k, v in o.items():
            if isinstance(v, str) and len(v) > 500: return v
            r = find(v)
            if r: return r
    return None
log = find(d) or json.dumps(d)
print(log[-3000:])
