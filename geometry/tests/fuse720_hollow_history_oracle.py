# SPDX-License-Identifier: MIT
"""Independent OCP history probe for rectangular two-opening lofts.
Not the production Fuse720 OCCT8 FaceNamer or Hermite skin.
"""
from OCP.BRepBuilderAPI import BRepBuilderAPI_MakePolygon
from OCP.BRepOffsetAPI import BRepOffsetAPI_ThruSections
from OCP.BRepAlgoAPI import BRepAlgoAPI_Cut
from OCP.BRepCheck import BRepCheck_Analyzer
from OCP.BRepGProp import BRepGProp
from OCP.GProp import GProp_GProps
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_EDGE, TopAbs_FACE, TopAbs_WIRE
from OCP.gp import gp_Pnt

ROWS = [
    [(0, 0, 0, 50, 34), (14, 1, 2, 38, 31), (39, -2, 1, 54, 36)],
    [(0, -11, 0, 6, 11), (14, -9, 1, 8, 6), (39, -12, 3, 10, 6)],
    [(0, 10, -1, 9, 5), (14, 10, 2, 7, 9), (39, 9, 2, 5, 11)],
]
CHECKS = 0

def require(value):
    global CHECKS
    assert value
    CHECKS += 1

def members(shape, kind):
    exp = TopExp_Explorer(shape, kind)
    out = []
    while exp.More():
        out.append(exp.Current())
        exp.Next()
    return out

def loft(rows, ruled, prefix):
    algo = BRepOffsetAPI_ThruSections(True, ruled, 1e-7)
    wires = []
    for z, x, y, w, h in rows:
        poly = BRepBuilderAPI_MakePolygon()
        for xx, yy in [(x-w/2,y-h/2),(x+w/2,y-h/2),
                       (x+w/2,y+h/2),(x-w/2,y+h/2)]:
            poly.Add(gp_Pnt(xx, yy, z))
        poly.Close()
        wires.append(poly.Wire())
        algo.AddWire(wires[-1])
    algo.CheckCompatibility(False)
    algo.Build()
    require(algo.IsDone())
    shape = algo.Shape()
    require(BRepCheck_Analyzer(shape).IsValid())
    groups = {}
    for idx, edge in enumerate(members(wires[0], TopAbs_EDGE)):
        groups[f"{prefix}.side{idx}"] = list(algo.Generated(edge))
        require(len(groups[f"{prefix}.side{idx}"]) == (2 if ruled else 1))
    groups[f"{prefix}.start"] = [algo.FirstShape()]
    groups[f"{prefix}.end"] = [algo.LastShape()]
    check_ownership(shape, groups)
    return shape, groups

def check_ownership(shape, groups):
    faces = members(shape, TopAbs_FACE)
    for owned in groups.values():
        for image in owned:
            require(sum(f.IsSame(image) for f in faces) == 1)
    for face in faces:
        require(sum(face.IsSame(image) for owned in groups.values()
                    for image in owned) == 1)

def carry(cut, groups):
    faces = members(cut.Shape(), TopAbs_FACE)
    result = {}
    for key, sources in groups.items():
        images = []
        for source in sources:
            modified = list(cut.Modified(source))
            for image in modified or ([] if cut.IsDeleted(source) else [source]):
                if any(image.IsSame(face) for face in faces):
                    if not any(image.IsSame(other) for other in images):
                        images.append(image)
        result[key] = images
    return result

def face_signature(face):
    props = GProp_GProps()
    BRepGProp.SurfaceProperties_s(face, props)
    p = props.CentreOfMass()
    return (p.Z(), p.X(), p.Y(), props.Mass())

def witness(ruled, order, rows):
    outer, groups = loft(rows[0], ruled, "outer")
    for index in order:
        prefix = ["outer", "left", "right"][index]
        cutter, tools = loft(rows[index], ruled, prefix)
        cut = BRepAlgoAPI_Cut(outer, cutter)
        cut.Build()
        require(cut.IsDone())
        groups = carry(cut, groups)
        tools = carry(cut, tools)
        # End caps of a cutter are extinguished. Only material-side
        # surfaces survive; no duplicate cap labels can leak.
        for suffix in ("start", "end"):
            require(not tools.pop(f"{prefix}.{suffix}"))
        groups.update(tools)
        outer = cut.Shape()
        require(BRepCheck_Analyzer(outer).IsValid())
        check_ownership(outer, groups)
    require(len(groups) == 14)
    for suffix in ("start", "end"):
        cap = groups[f"outer.{suffix}"]
        require(len(cap) == 1)
        require(len(members(cap[0], TopAbs_WIRE)) == 3)
    require(abs(face_signature(groups["outer.start"][0])[3] - 1589) < 1e-7)
    require(abs(face_signature(groups["outer.end"][0])[3] - 1829) < 1e-7)
    for key, faces in groups.items():
        if ".side" in key:
            require(len(faces) == (2 if ruled else 1))
    require(len(members(outer, TopAbs_FACE)) == (26 if ruled else 14))
    return {key: sorted(map(face_signature, faces)) for key, faces in groups.items()}

if __name__ == "__main__":
    for ruled in (True, False):
        first = witness(ruled, (1, 2), ROWS)
        second = witness(ruled, (2, 1), ROWS)
        require(first.keys() == second.keys())
        for key in first:
            require(len(first[key]) == len(second[key]))
            for a, b in zip(first[key], second[key]):
                require(max(abs(x-y) for x, y in zip(a, b)) < 1e-6)
        # Edit one middle opening, retain segment identity; first/end cap
        # shape and names are unchanged but side properties must change.
        edit = [row.copy() for row in ROWS]
        edit[1][1] = (14, -8, 1, 9, 6)
        edited = witness(ruled, (1, 2), edit)
        require(first.keys() == edited.keys())
        require(any(abs(a-b) > 1e-3
                    for key in first if key.startswith("left.side")
                    for old, new in zip(first[key], edited[key])
                    for a,b in zip(old,new)))
        print(f"{'ruled' if ruled else 'smooth'}: 12 named side groups, "
              f"{sum(len(v) for k,v in first.items() if '.side' in k)} side faces, "
              "2 caps; reversed cuts and middle edit preserve ownership")
    print(f"{CHECKS} independent OCCT history checks passed")
