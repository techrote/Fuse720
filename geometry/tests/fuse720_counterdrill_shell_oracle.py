"""Independent native OCP shell + counterdrill reference, NOT facade qualification.

Original synthetic enclosure coupons; mm. Run with CadQuery 2.7/OCP 7.8.1.
The shell uses the actual unpatched OCCT offset operation with a distinct
floor offset; the counterdrill profile uses independent analytic CSG.
"""
import json
import math
from dataclasses import asdict, dataclass, replace

import cadquery as cq
import OCP
from OCP.BRep import BRep_Tool
from OCP.BRepOffset import BRepOffset_MakeOffset, BRepOffset_Skin
from OCP.GeomAbs import GeomAbs_Intersection


@dataclass(frozen=True)
class Dimensions:
    width: float = 100
    length: float = 70
    wall: float = 8
    floor: float = 3
    base_h: float = 16
    lid_h: float = 5
    blind_depth: float = 7
    pilot_r: float = 1.65
    through_r: float = 1.8
    seat_r: float = 3.5
    seat_depth: float = 0.4
    cone_depth: float = 1.6


def block(w, l, h, z=0):
    return (cq.Workplane("XY").box(w, l, h, centered=(False, False, False))
            .translate((0, 0, z)).val())


def shell_blank(p):
    blank = block(p.width, p.length, p.base_h)
    faces = blank.Faces()
    top = max(faces, key=lambda f: f.Center().z)
    base = min(faces, key=lambda f: f.Center().z)
    offset = BRepOffset_MakeOffset()
    offset.Initialize(blank.wrapped, -p.wall, 1e-7, BRepOffset_Skin,
                      False, False, GeomAbs_Intersection, True, False)
    offset.AddFace(top.wrapped)
    offset.SetOffsetOnFace(base.wrapped, -p.floor)
    offset.MakeThickSolid()
    assert offset.IsDone(), str(offset.Error())
    return cq.Shape.cast(offset.Shape())


def checked(p):
    vals = asdict(p).values()
    if not all(math.isfinite(x) and x > 0 for x in vals):
        raise ValueError("finite positive dimensions required")
    if not (2*p.wall < min(p.width,p.length)
            and p.blind_depth < p.base_h-p.floor
            and 0 < p.pilot_r < p.through_r < p.seat_r < p.wall/2
            and p.seat_depth+p.cone_depth < p.lid_h and p.length > 40):
        raise ValueError("invalid shell/counterdrill geometry")
    shell = shell_blank(p)
    shell_vol = p.width*p.length*p.base_h - (
        (p.width-2*p.wall)*(p.length-2*p.wall)*(p.base_h-p.floor))
    assert shell.isValid() and len(shell.Solids()) == 1
    assert abs(shell.Volume()-shell_vol) < 1e-6
    base, lid = shell, block(p.width,p.length,p.lid_h,p.base_h)
    top = p.base_h+p.lid_h
    for x in (p.wall/2,p.width-p.wall/2):
        for y in (14,p.length-14):
            base = base.cut(cq.Solid.makeCylinder(p.pilot_r,p.blind_depth,
                cq.Vector(x,y,p.base_h),cq.Vector(0,0,-1)))
            # Full seat, conical floor, and shank are one joined cutter.
            seat = cq.Solid.makeCylinder(p.seat_r,p.seat_depth,
                cq.Vector(x,y,top),cq.Vector(0,0,-1))
            cone = cq.Solid.makeCone(p.seat_r,p.through_r,p.cone_depth,
                cq.Vector(x,y,top-p.seat_depth),cq.Vector(0,0,-1))
            shank = cq.Solid.makeCylinder(p.through_r,
                p.lid_h-p.seat_depth-p.cone_depth+1,
                cq.Vector(x,y,top-p.seat_depth-p.cone_depth),cq.Vector(0,0,-1))
            lid = lid.cut(seat.fuse(cone).fuse(shank))
    base, lid = base.clean(), lid.clean()
    hole_vol = math.pi*(p.seat_r**2*p.seat_depth
        + p.cone_depth*(p.seat_r**2+p.through_r*p.seat_r+p.through_r**2)/3
        + p.through_r**2*(p.lid_h-p.seat_depth-p.cone_depth))
    expected_base = shell_vol - 4*math.pi*p.pilot_r**2*p.blind_depth
    expected_lid = p.width*p.length*p.lid_h - 4*hole_vol
    records = {}
    for name,shape,exp in (("base",base,expected_base),("lid",lid,expected_lid)):
        assert shape.isValid() and len(shape.Solids()) == 1, name
        error = abs(shape.Volume()-exp)
        tolerance = max(BRep_Tool.Tolerance_s(s.wrapped)
            for s in (*shape.Faces(),*shape.Edges(),*shape.Vertices()))
        assert error < 1e-6 and tolerance < 1e-5, (name,error,tolerance)
        records[name] = dict(volume=shape.Volume(),analytic=exp,
            absolute_error=error,max_topological_tolerance=tolerance,
            faces=len(shape.Faces()),solids=len(shape.Solids()))
    assert sum(f.geomType()=="CONE" for f in lid.Faces()) == 4
    assert sum(f.geomType()=="CYLINDER" for f in lid.Faces()) == 8
    assert sum(f.geomType()=="CYLINDER" for f in base.Faces()) == 4
    overlap = base.intersect(lid).Volume()
    assert abs(overlap) < 1e-7
    # Native shape inputs survived the booleans; independent rebuild follows.
    assert abs(shell.Volume()-shell_vol) < 1e-6
    return dict(parameters=asdict(p),shell_volume=shell.Volume(),
        shell_analytic_volume=shell_vol,base=records["base"],lid=records["lid"],
        assembly_intersection=overlap,
        included_cone_angle_degrees=math.degrees(
            2*math.atan((p.seat_r-p.through_r)/p.cone_depth)))


def main():
    p = Dimensions()
    edited = replace(p,width=112,length=76,base_h=19,floor=4)
    refined = replace(edited,lid_h=6,seat_depth=.6)
    cases = [checked(v) for v in (p,edited,refined)]
    negatives = []
    for bad in (replace(refined,lid_h=1), replace(refined,seat_r=1.5),
                replace(refined,floor=18), replace(refined,cone_depth=float("nan"))):
        try:
            checked(bad)
        except ValueError as e:
            negatives.append(str(e))
        else:
            raise AssertionError("invalid profile was accepted")
    assert checked(refined) == cases[-1]
    print(json.dumps(dict(engine=f"CadQuery {cq.__version__}, OCP {OCP.__version__}",
        cases=cases,fixture_validation_negatives=negatives,last_valid_rebuild_equal=True),indent=2))


if __name__=="__main__":
    main()

