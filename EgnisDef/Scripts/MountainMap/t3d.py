"""Tiny writer for Blueprint graph clipboard text (T3D), so graphs can be pasted into the Blueprint editor.

Each node gets every pin the editor would create, with its exact name and type; links are written on both ends.
"""
import uuid

# Layout scale: graphs are designed on a compact grid and spread out on export so nodes never overlap.
SX, SY = 1.75, 1.45

def _gid(): return uuid.uuid4().hex.upper()

# ---------------------------------------------------------------- object paths
def cls(path): return "\"/Script/CoreUObject.Class'%s'\"" % path            # native class, e.g. /Script/Engine.Actor
def bpc(path): return "\"/Script/Engine.BlueprintGeneratedClass'%s'\"" % path  # /Game/.../BP_X.BP_X_C
def st(path): return "\"/Script/CoreUObject.ScriptStruct'%s'\"" % path
def en(path): return "\"/Script/CoreUObject.Enum'%s'\"" % path

VECTOR, ROTATOR, LINEAR = st("/Script/CoreUObject.Vector"), st("/Script/CoreUObject.Rotator"), st("/Script/CoreUObject.LinearColor")
HIT, LATENT = st("/Script/Engine.HitResult"), st("/Script/Engine.LatentActionInfo")

# Pin types: (category, subcategory, subcategory object, container)
EXEC = ("exec", "", None, None)
BOOL = ("bool", "", None, None)
INT = ("int", "", None, None)
NAME = ("name", "", None, None)
FLOAT = ("real", "float", None, None)
DOUBLE = ("real", "double", None, None)
def OBJ(o): return ("object", "", o, None)
def CLASS(o): return ("class", "", o, None)
def STRUCT(o): return ("struct", "", o, None)
def ENUM(o): return ("byte", "", o, None)
def ARRAY(t): return (t[0], t[1], t[2], "Array")
def DELEGATE(): return ("delegate", "", None, None)

class Pin:
    def __init__(self, node, name, direction, ptype, default=None, default_obj=None, hidden=False, ref=False, const=False, member_ref=None):
        self.node, self.name, self.out, self.type = node, name, direction == "out", ptype
        self.default, self.default_obj, self.hidden, self.ref, self.const = default, default_obj, hidden, ref, const
        self.member_ref = member_ref
        self.id, self.links = _gid(), []

    def text(self):
        cat, sub, obj, cont = self.type
        parts = ["PinId=%s" % self.id, 'PinName="%s"' % self.name]
        if self.out: parts.append('Direction="EGPD_Output"')
        parts += ['PinType.PinCategory="%s"' % cat, 'PinType.PinSubCategory="%s"' % sub,
                  "PinType.PinSubCategoryObject=%s" % (obj or "None")]
        parts.append("PinType.PinSubCategoryMemberReference=%s" % (self.member_ref or "()"))
        parts += ["PinType.PinValueType=()", "PinType.ContainerType=%s" % (cont or "None"),
                  "PinType.bIsReference=%s" % self.ref, "PinType.bIsConst=%s" % self.const,
                  "PinType.bIsWeakPointer=False", "PinType.bIsUObjectWrapper=False", "PinType.bSerializeAsSinglePrecisionFloat=False"]
        if self.default is not None: parts.append('DefaultValue="%s"' % self.default)
        if self.default_obj: parts.append("DefaultObject=%s" % self.default_obj)
        if self.links: parts.append("LinkedTo=(%s)" % "".join("%s %s," % (p.node.name, p.id) for p in self.links))
        parts += ["PersistentGuid=00000000000000000000000000000000", "bHidden=%s" % self.hidden, "bNotConnectable=False",
                  "bDefaultValueIsReadOnly=False", "bDefaultValueIsIgnored=False", "bAdvancedView=False", "bOrphanedPin=False"]
        return "   CustomProperties Pin (%s,)" % ",".join(parts)

class Node:
    def __init__(self, graph, cls_path, x, y, props=()):
        short = cls_path.rsplit(".", 1)[1]
        graph.count[short] = graph.count.get(short, -1) + 1
        self.name = "%s_%d" % (short, graph.count[short])
        self.cls, self.x, self.y, self.props, self.pins, self.extra = cls_path, x, y, list(props), [], []
        graph.nodes.append(self)

    def add(self, *a, **k):
        p = Pin(self, *a, **k); self.pins.append(p); return self

    def __getitem__(self, name):
        for p in self.pins:
            if p.name == name: return p
        raise KeyError("%s has no pin %s (%s)" % (self.name, name, [p.name for p in self.pins]))

    def text(self):
        lines = ['Begin Object Class=%s Name="%s"' % (self.cls, self.name)]
        lines += ["   " + p for p in self.props]
        lines += ["   NodePosX=%d" % (self.x * SX), "   NodePosY=%d" % (self.y * SY), "   NodeGuid=%s" % _gid()]
        lines += ["   " + e for e in self.extra]
        lines += [p.text() for p in self.pins]
        lines.append("End Object")
        return "\n".join(lines)

class Comment:
    def __init__(self, graph, text, x, y, w, h, color=(0.15, 0.25, 0.4)):
        self.text_, self.x, self.y, self.w, self.h, self.color = text, x, y, w, h, color
        graph.count["EdGraphNode_Comment"] = graph.count.get("EdGraphNode_Comment", -1) + 1
        self.name = "EdGraphNode_Comment_%d" % graph.count["EdGraphNode_Comment"]
        graph.comments.append(self)

    def text(self):
        r, g, b = self.color
        return "\n".join(['Begin Object Class=/Script/UnrealEd.EdGraphNode_Comment Name="%s"' % self.name,
                          "   CommentColor=(R=%f,G=%f,B=%f,A=1.000000)" % (r, g, b),
                          "   NodePosX=%d" % (self.x * SX), "   NodePosY=%d" % (self.y * SY),
                          "   NodeWidth=%d" % (self.w * SX), "   NodeHeight=%d" % (self.h * SY),
                          '   NodeComment="%s"' % self.text_, "   NodeGuid=%s" % _gid(), "End Object"])

# ---------------------------------------------------------------- graph with node helpers
LIB = {"math": "/Script/Engine.KismetMathLibrary", "sys": "/Script/Engine.KismetSystemLibrary",
       "stat": "/Script/Engine.GameplayStatics", "array": "/Script/Engine.KismetArrayLibrary"}

class Graph:
    def __init__(self): self.nodes, self.comments, self.count = [], [], {}

    def link(self, a, b):
        """a, b: output pin then input pin."""
        assert a.out and not b.out, (a.node.name, a.name, b.node.name, b.name)
        a.links.append(b); b.links.append(a)

    def chain(self, *pins):
        """Exec chain: chain(n1['then'], n2['execute'], ...) pairs consecutive (out, in)."""
        for i in range(0, len(pins), 2): self.link(pins[i], pins[i + 1])

    def text(self):
        return "\n".join([c.text() for c in self.comments] + [n.text() for n in self.nodes]) + "\n"

    # events
    def event(self, x, y, parent_cls, member, outputs=()):
        n = Node(self, "/Script/BlueprintGraph.K2Node_Event", x, y,
                 ['EventReference=(MemberParent=%s,MemberName="%s")' % (parent_cls, member), "bOverrideFunction=True"])
        n.add("OutputDelegate", "out", DELEGATE(), member_ref='(MemberParent=%s,MemberName="%s")' % (parent_cls, member))
        n.add("then", "out", EXEC)
        for name, t in outputs: n.add(name, "out", t)
        return n

    def custom_event(self, x, y, name, params=()):
        n = Node(self, "/Script/BlueprintGraph.K2Node_CustomEvent", x, y, ['CustomFunctionName="%s"' % name, "bIsEditable=True"])
        n.add("OutputDelegate", "out", DELEGATE(), member_ref='(MemberName="%s")' % name)
        n.add("then", "out", EXEC)
        for pname, t in params:
            cat, sub, obj, cont = t
            n.extra.append('CustomProperties UserDefinedPin (PinName="%s",PinType=(PinCategory="%s",PinSubCategory="%s",PinSubCategoryObject=%s),DesiredPinDirection=EGPD_Output)'
                           % (pname, cat, sub, obj or "None"))
            n.add(pname, "out", t)
        return n

    # functions
    def call(self, x, y, owner, func, inputs=(), outputs=(), pure=False, self_type=None, node_cls="K2Node_CallFunction", static=None):
        """owner: class path string (quoted) for MemberParent, or None for a self function.
        static: library key -> adds the hidden self pin with the library default object."""
        ref = ('FunctionReference=(MemberParent=%s,MemberName="%s")' % (owner, func)) if owner else ('FunctionReference=(MemberName="%s",bSelfContext=True)' % func)
        n = Node(self, "/Script/BlueprintGraph." + node_cls, x, y, [ref])
        if not pure: n.add("execute", "in", EXEC).add("then", "out", EXEC)
        if static:
            lib = LIB[static]; short = lib.rsplit(".", 1)[1]
            n.add("self", "in", OBJ(cls(lib)), default_obj='"/Script/Engine.Default__%s"' % short, hidden=True)
        elif self_type:
            n.add("self", "in", self_type)
        for spec in inputs:
            name, t = spec[0], spec[1]; kw = spec[2] if len(spec) > 2 else {}
            n.add(name, "in", t, **kw)
        for spec in outputs:
            name, t = spec[0], spec[1]; kw = spec[2] if len(spec) > 2 else {}
            n.add(name, "out", t, **kw)
        return n

    def math(self, x, y, func, inputs, out_type):
        return self.call(x, y, cls(LIB["math"]), func, inputs, [("ReturnValue", out_type)], pure=True, static="math")

    # variables
    def get(self, x, y, var, t, owner_type=None, owner_cls=None):
        if owner_type:
            n = Node(self, "/Script/BlueprintGraph.K2Node_VariableGet", x, y, ['VariableReference=(MemberParent=%s,MemberName="%s")' % (owner_cls, var)])
            n.add(var, "out", t).add("self", "in", owner_type)
        else:
            n = Node(self, "/Script/BlueprintGraph.K2Node_VariableGet", x, y, ['VariableReference=(MemberName="%s",bSelfContext=True)' % var])
            n.add(var, "out", t)
        return n

    def set(self, x, y, var, t, default=None):
        n = Node(self, "/Script/BlueprintGraph.K2Node_VariableSet", x, y, ['VariableReference=(MemberName="%s",bSelfContext=True)' % var])
        n.add("execute", "in", EXEC).add("then", "out", EXEC).add(var, "in", t, default=default).add("Output_Get", "out", t)
        return n

    # flow control
    def branch(self, x, y):
        n = Node(self, "/Script/BlueprintGraph.K2Node_IfThenElse", x, y)
        return n.add("execute", "in", EXEC).add("Condition", "in", BOOL, default="true").add("then", "out", EXEC).add("else", "out", EXEC)

    def sequence(self, x, y, outs=2):
        n = Node(self, "/Script/BlueprintGraph.K2Node_ExecutionSequence", x, y).add("execute", "in", EXEC)
        for i in range(outs): n.add("then_%d" % i, "out", EXEC)
        return n

    def macro(self, x, y, name, guid, resolved=None):
        props = ['MacroGraphReference=(MacroGraph="/Script/Engine.EdGraph\'/Engine/EditorBlueprintResources/StandardMacros.StandardMacros:%s\'",'
                 'GraphBlueprint="/Script/Engine.Blueprint\'/Engine/EditorBlueprintResources/StandardMacros.StandardMacros\'",GraphGuid=%s)' % (name, guid)]
        if resolved:
            props.append('ResolvedWildcardType=(PinCategory="%s",PinSubCategory="%s",PinSubCategoryObject=%s)' % (resolved[0], resolved[1], resolved[2] or "None"))
        return Node(self, "/Script/BlueprintGraph.K2Node_MacroInstance", x, y, props)

    def for_each(self, x, y, elem_type):
        n = self.macro(x, y, "ForEachLoop", "99DBFD5540A796041F72A5A9DA655026", elem_type)
        n.add("Exec", "in", EXEC).add("Array", "in", ARRAY(elem_type)).add("LoopBody", "out", EXEC)
        n.add("Array Element", "out", elem_type).add("Array Index", "out", INT).add("Completed", "out", EXEC)
        return n

    def while_loop(self, x, y):
        n = self.macro(x, y, "WhileLoop", "41B8D8B8495E5FA42C3CB5B4F6B2DF94")
        return n.add("execute", "in", EXEC).add("Condition", "in", BOOL).add("LoopBody", "out", EXEC).add("Completed", "out", EXEC)

    def switch_enum(self, x, y, enum_path, entries):
        n = Node(self, "/Script/BlueprintGraph.K2Node_SwitchEnum", x, y,
                 ["Enum=%s" % en(enum_path), "EnumEntries=(%s)" % ",".join('"%s"' % e for e in entries)])
        n.add("execute", "in", EXEC).add("Selection", "in", ENUM(en(enum_path)), default=entries[0])
        for e in entries: n.add(e, "out", EXEC)
        return n

    def enum_eq(self, x, y, enum_path, b_default):
        n = Node(self, "/Script/BlueprintGraph.K2Node_EnumEquality", x, y)
        t = ENUM(en(enum_path))
        return n.add("A", "in", t, default=b_default).add("B", "in", t, default=b_default).add("ReturnValue", "out", BOOL)

    def subsystem(self, x, y, cls_path):
        n = Node(self, "/Script/BlueprintGraph.K2Node_GetSubsystem", x, y, ["CustomClass=%s" % cls(cls_path)])
        return n.add("ReturnValue", "out", OBJ(cls(cls_path)))

    def array_item(self, x, y, elem_type):
        n = Node(self, "/Script/BlueprintGraph.K2Node_GetArrayItem", x, y, ["bReturnByRefDesired=False"])
        return n.add("Array", "in", ARRAY(elem_type)).add("Dimension 1", "in", INT, default="0").add("Output", "out", elem_type)

    def array_fn(self, x, y, func, elem_type, item_pin=None, ret=None, pure=False):
        ins = [("TargetArray", ARRAY(elem_type), {"ref": True})]
        if item_pin: ins.append((item_pin, elem_type, {"ref": True, "const": True}))
        outs = [("ReturnValue", ret)] if ret else []
        return self.call(x, y, cls(LIB["array"]), func, ins, outs, pure=pure, static="array", node_cls="K2Node_CallArrayFunction")

    def comment(self, text, x, y, w, h, color=(0.15, 0.25, 0.4)):
        return Comment(self, text, x, y, w, h, color)
