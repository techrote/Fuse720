"""Independent OCCT/CadQuery oracle; not a Fuse720 facade qualification.

Run: python geometry/tests/fuse720_enclosure_oracle.py
Requires CadQuery 2.7 (OCCT 7.8.1). Original synthetic geometry; mm.
"""
import json
import math
from dataclasses import asdict, dataclass, replace

import cadquery as cq
import OCP
from OCP.BRep import BRep_Tool

@dataclass(frozen=True)
class Params:
    w: float = 100
    h: float = 70
    r: float = 5
    wall: float = 8
    floor: float = 3
    base_h: float = 16
    lid_h: float = 5
    inner_r: float = 2
    notch_w: float = 14
    notch_h: float = 4
    blind_depth: float = 7
    pilot_r: float = 1.65
    through_r: float = 1.8
    seat_r: float = 3.5
    seat_depth: float = 0.4
    taper_depth: float = 1.6
    key_depth: float = 2
    key_clearance: float = 0.4


def area(w, h, r):
    return w * h - (4 - math.pi) * r * r


def box(w, h, d, x=0, y=0, z=0):
    return cq.Workplane("XY").box(w, h, d, centered=(False, False, False)).translate((x, y, z)).val()


def rounded(w, h, d, r, x=0, y=0, z=0):
    return (cq.Workplane("XY").box(w, h, d, centered=(False, False, False))
            .edges("|Z").fillet(r).translate((x, y, z)).val())


def cyl(r, h, x, y, z):
    return cq.Solid.makeCylinder(r, h, cq.Vector(x, y, z))


def verify(p):
    if not (0 < p.r < min(p.w, p.h)/2 and
            0 < p.inner_r < min(p.w-2*p.wall, p.h-2*p.wall)/2 and
            0 < p.floor < p.base_h and
            0 < p.blind_depth < p.base_h-p.floor and
            0 < p.notch_h < p.base_h-p.floor and
            0 < p.key_depth < p.base_h-p.floor and
            0 < p.seat_depth+p.taper_depth < p.lid_h and
            0 < p.pilot_r < p.through_r < p.seat_r < p.wall/2 and
            0 < p.key_clearance < 1 and p.h > 40):
        raise ValueError("invalid enclosure parameters")
    outer = area(p.w,p.h,p.r)
    inner = area(p.w-2*p.wall,p.h-2*p.wall,p.inner_r)
    base = rounded(p.w,p.h,p.base_h,p.r)
    base = base.cut(rounded(p.w-2*p.wall,p.h-2*p.wall,p.base_h-p.floor+1,p.inner_r,p.wall,p.wall,p.floor))
    # Rectangular port notch crosses the straight side wall only.
    base = base.cut(box(p.wall+1,p.notch_w,p.notch_h+1,-.5,(p.h-p.notch_w)/2,p.base_h-p.notch_h).fuse(
        box(1,p.notch_w,p.notch_h+1,p.wall-.5,(p.h-p.notch_w)/2,p.base_h-p.notch_h)))
    lid = rounded(p.w,p.h,p.lid_h,p.r,0,0,p.base_h)
    for x in (p.wall/2,p.w-p.wall/2):
        for y in (14,p.h-14):
            base = base.cut(cyl(p.pilot_r,p.blind_depth+1,x,y,p.base_h-p.blind_depth))
            top = p.base_h + p.lid_h
            lid = lid.cut(cyl(p.through_r,p.lid_h+1,x,y,p.base_h))
            lid = lid.cut(cq.Solid.makeCone(p.through_r,p.seat_r,p.taper_depth,
                                           cq.Vector(x,y,top-p.seat_depth-p.taper_depth)))
            lid = lid.cut(cyl(p.seat_r,p.seat_depth+1,x,y,top-p.seat_depth))
    # Integral locating tabs are inside the cavity, offset from its straight side walls.
    for x in (p.wall+p.key_clearance, p.w-p.wall-p.key_clearance-3):
        for y in (20,p.h-26):
            lid = lid.fuse(box(3,6,p.key_depth+.1,x,y,p.base_h-p.key_depth))
    base=base.clean()
    lid=lid.clean()
    exp_base=outer*p.base_h-inner*(p.base_h-p.floor)-p.wall*p.notch_w*p.notch_h-4*math.pi*p.pilot_r**2*p.blind_depth
    taper_vol=math.pi*p.taper_depth/3*(p.through_r**2+p.through_r*p.seat_r+p.seat_r**2)
    hole_vol=math.pi*(p.lid_h-p.seat_depth-p.taper_depth)*p.through_r**2+taper_vol+math.pi*p.seat_depth*p.seat_r**2
    exp_lid=outer*p.lid_h-4*hole_vol+4*3*6*p.key_depth
    for label,body,expected in (("base",base,exp_base),("lid",lid,exp_lid)):
        assert body.isValid(), label
        assert len(body.Solids())==1,label
        assert abs(body.Volume()-expected)<1e-5,(label,body.Volume(),expected)
        assert len(body.Faces())>=20,label
        assert measure(body,expected)["max_topological_tolerance_mm"] <= 1e-5,label
    common=base.intersect(lid).Volume()
    assert abs(common)<1e-7,common
    result={"parameters":asdict(p),"base":measure(base,exp_base),"lid":measure(lid,exp_lid),
            "assembly_intersection_mm3":common}
    assert [f.geomType() for f in lid.Faces()].count("CONE")==4
    assert [f.geomType() for f in base.Faces()].count("CYLINDER")>=8
    return result


def measure(shape, expected):
    return {"volume_mm3":shape.Volume(),"analytic_volume_mm3":expected,
            "absolute_error_mm3":abs(shape.Volume()-expected),
            "max_topological_tolerance_mm":max(BRep_Tool.Tolerance_s(s.wrapped) for s in (*shape.Faces(), *shape.Edges(), *shape.Vertices())),
            "solids":len(shape.Solids()),"faces":len(shape.Faces()),"edges":len(shape.Edges()),
            "vertices":len(shape.Vertices()),"valid":shape.isValid()}


def main():
    base=Params()
    edited=replace(base,w=112,h=76,r=7,base_h=19,floor=4)
    refined=replace(edited,lid_h=6,seat_depth=.6,key_depth=3,key_clearance=.5)
    results=[verify(p) for p in (base,edited,refined)]
    try:
        verify(replace(refined,lid_h=1))
    except ValueError as e:
        rejected=str(e)
    else:
        raise AssertionError("invalid candidate accepted")
    try:
        rounded(10,10,5,6)
    except Exception as e:
        native_rejection=type(e).__name__
    else:
        raise AssertionError("oversized native vertical-edge fillet accepted")
    # Rebuild last valid parameters after failure; no claim of editor rollback.
    assert verify(refined)==results[-1]
    print(json.dumps({"engine":"CadQuery "+cq.__version__+", OCP "+OCP.__version__,
                      "variants":results,"negative":rejected,"native_fillet_negative":native_rejection,"last_valid_rebuild_equal":True},indent=2))

if __name__=="__main__":
    main()
