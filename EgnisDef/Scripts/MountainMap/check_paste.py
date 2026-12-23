"""Compares a graph copied back from the Blueprint editor with the generated .t3d: reports links that did not survive the paste.

  python -I check_paste.py Graphs/BP_MapTrail.t3d copied.t3d
Links are compared by (node title key, pin name), using each node's class + member reference as its key.
"""
import re, sys
from collections import Counter

def parse(path):
    text = open(path, encoding="utf-8-sig", errors="replace").read()
    nodes = {}
    for m in re.finditer(r'Begin Object Class=(\S+) Name="([^"]+)"(.*?)\nEnd Object', text, re.S):
        cls, name, body = m.groups()
        ref = re.search(r'(?:FunctionReference|VariableReference|EventReference|MacroGraphReference)=\(([^)]*)\)', body)
        key = cls.rsplit(".", 1)[1] + ":" + (re.sub(r'MemberParent=[^,]*,|MemberGuid=[^,)]*,?|,$|bSelfContext=True|GraphBlueprint=[^,]*,|GraphGuid=\w+', "", ref.group(1)) if ref else "")
        cname = re.search(r'CustomFunctionName="([^"]+)"', body)
        if cname: key += cname.group(1)
        pins = {}
        for p in re.finditer(r'CustomProperties Pin \((.*)\)\s*$', body, re.M):
            s = p.group(1)
            pid = re.search(r'PinId=(\w+)', s).group(1); pname = re.search(r'PinName="([^"]*)"', s).group(1)
            links = re.findall(r'(\w+) (\w{32}),', (re.search(r'LinkedTo=\(([^)]*)\)', s) or re.match("", "")).group(1) if "LinkedTo=(" in s else "")
            pins[pid] = (pname, links)
        nodes[name] = (key, pins)
    return nodes

def edges(nodes):
    out = Counter()
    pin_owner = {pid: (n, nodes[n][1][pid][0]) for n in nodes for pid in nodes[n][1]}
    for n, (key, pins) in nodes.items():
        for pid, (pname, links) in pins.items():
            for ln, lpid in links:
                if lpid in pin_owner:
                    other, opin = pin_owner[lpid]
                    out[tuple(sorted([(key, pname), (nodes[other][0], opin)]))] += 1
    return out

a, b = parse(sys.argv[1]), parse(sys.argv[2])
ka, kb = Counter(v[0] for v in a.values()), Counter(v[0] for v in b.values())
print("nodes generated", len(a), "pasted", len(b))
for k in (ka - kb): print("  MISSING NODE", k)
ea, eb = edges(a), edges(b)
for e in (ea - eb): print("  MISSING LINK", e)
for e in (eb - ea): print("  EXTRA LINK", e)
print("links generated", sum(ea.values()) // 2, "pasted", sum(eb.values()) // 2)
