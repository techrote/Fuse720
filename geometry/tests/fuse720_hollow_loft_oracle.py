# SPDX-License-Identifier: MIT
"""Independent OCP B-rep witness for explicitly matched hollow lofts.

Requires OCP (tested 7.8.1.1); does not invoke MITCAD's native facade.
All dimensions are synthetic millimetres. No production result is implied.
"""
from math import pi, isclose
from OCP.BRep import BRep_Tool
from OCP.BRepAlgoAPI import BRepAlgoAPI_Cut
from OCP.BRepBuilderAPI import BRepBuilderAPI_MakeEdge, BRepBuilderAPI_MakeWire
from OCP.BRepCheck import BRepCheck_Analyzer
from OCP.BRepClass3d import BRepClass3d_SolidClassifier
from OCP.BRepExtrema import BRepExtrema_DistShapeShape
from OCP.BRepGProp import BRepGProp
from OCP.BRepOffsetAPI import BRepOffsetAPI_ThruSections
from OCP.GProp import GProp_GProps
from OCP.gp import gp_Ax2, gp_Circ, gp_Dir, gp_Pnt
from OCP.TopAbs import TopAbs_SOLID, TopAbs_OUT, TopAbs_IN, TopAbs_FACE, TopAbs_VERTEX
from OCP.TopExp import TopExp_Explorer
from OCP.TopoDS import TopoDS

EPS = 1e-7
def explorer(shape, kind):
    it = TopExp_Explorer(shape, kind)
    while it.More():
        yield it.Current()
        it.Next()

def volume(shape):
    props = GProp_GProps()
    BRepGProp.VolumeProperties_s(shape, props)
    return props.Mass()

def valid(shape):
    assert BRepCheck_Analyzer(shape).IsValid() and len(list(explorer(shape, TopAbs_SOLID))) == 1

def build(spec, ruled):
    loft = BRepOffsetAPI_ThruSections(True, ruled, EPS)
    for z, (x, y, r) in spec:
        axis = gp_Ax2(gp_Pnt(x, y, z), gp_Dir(0, 0, 1))
        arc = BRepBuilderAPI_MakeEdge(gp_Circ(axis, r)).Edge()
        loft.AddWire(BRepBuilderAPI_MakeWire(arc).Wire())
    loft.CheckCompatibility(True)
    loft.Build()
    assert loft.IsDone()
    shape = loft.Shape()
    valid(shape)
    return shape

def clear(a,b):
    d = BRepExtrema_DistShapeShape(a,b)
    return d.IsDone() and not d.InnerSolution() and d.Value() > EPS

def is_cap(face, z):
    vertices = list(explorer(face, TopAbs_VERTEX))
    return bool(vertices) and all(abs(BRep_Tool.Pnt_s(TopoDS.Vertex_s(v)).Z()-z)<EPS for v in vertices)

def matched(sections, correspondence, ruled):
    # Each row contains one explicit, unique hole segment key per section.
    if not correspondence or len(sections)<2:
        raise ValueError("needs correspondence")
    paths = []
    seen = [set() for _ in sections]
    for row in correspondence:
        if len(row)!=len(sections):
            raise ValueError("incomplete correspondence")
        path=[]
        for i,(z,outer,holes) in enumerate(sections):
            choices = [v for k,v in holes if k==row[i]]
            if row[i] in seen[i] or len(choices)!=1:
                raise ValueError("ambiguous correspondence")
            seen[i].add(row[i])
            path.append((z,choices[0]))
        paths.append(path)
    if any(len(seen[i])!=len(section[2]) for i,section in enumerate(sections)):
        raise ValueError("unmatched opening")
    outer = build([(z,v) for z,v,_ in sections], ruled)
    cutters=[]
    for path in paths:
        hole=build(path,ruled)
        # Only the two end caps may contact the outer solid.
        for f in explorer(outer,TopAbs_FACE):
            f=TopoDS.Face_s(f)
            if not (is_cap(f,sections[0][0]) or is_cap(f,sections[-1][0])) and not clear(hole,f):
                raise ValueError("opening reaches outer wall")
        if any(not clear(hole, earlier) for earlier in cutters):
            raise ValueError("openings overlap or touch")
        cutters.append(hole)
    hollow=outer
    total=volume(outer)
    for hole in cutters:
        before=volume(hollow)
        cut=BRepAlgoAPI_Cut(hollow,hole)
        cut.Build()
        assert cut.IsDone()
        hollow=cut.Shape()
        valid(hollow)
        if abs(before-volume(hollow)-volume(hole))>max(1e-7,total*1e-8):
            raise ValueError("opening leaves outer solid")
    return hollow, outer, cutters

def frustum_volume(path):
    return sum(pi*(z2-z1)/3*(r1*r1+r1*r2+r2*r2) for (z1,(_,_,r1)),(z2,(_,_,r2)) in zip(path,path[1:]))

def state(shape,x,y,z):
    return BRepClass3d_SolidClassifier(shape,gp_Pnt(x,y,z),EPS).State()

def main():
    sections=[
      (0,(0,0,22),[("a0",(-8,0,3)),("b0",(8,0,2))]),
      (15,(0,0,19),[("b1",(7,0,2.5)),("a1",(-7,0,4))]),
      (40,(0,0,24),[("a2",(-9,0,3.5)),("b2",(9,0,3))]),
    ]
    rows=[["a0","a1","a2"],["b0","b1","b2"]]
    # Independent native control of the old two-ring frustum family; this
    # does not qualify the existing production legacy path.
    legacy=[(0,(0,0,20),[("a0",(0,0,15))]),(30,(0,0,12),[("a1",(0,0,10))])]
    old,_,_=matched(legacy,[["a0","a1"]],True)
    expected_legacy=pi*10*((400+240+144)-(225+150+100))
    assert isclose(volume(old),expected_legacy,rel_tol=0,abs_tol=1e-5)
    print("two-section independent ruled control",volume(old),"abs error",abs(volume(old)-expected_legacy))
    for ruled in (True,False):
        hollow,outer,holes=matched(sections,rows,ruled)
        conservation_error=abs(volume(hollow)-(volume(outer)-sum(map(volume,holes))))
        assert conservation_error<1e-5
        if ruled:
            expected=frustum_volume([(z,o) for z,o,_ in sections])-sum(frustum_volume([(z,dict(h)[row[i]]) for i,(z,_,h) in enumerate(sections)]) for row in rows)
            assert isclose(volume(hollow),expected,abs_tol=1e-5)
        for z in (0.01,5,14.99,15,15.01,25,39.99):
            assert state(hollow,-8,0,z)==TopAbs_OUT
            assert state(hollow,8,0,z)==TopAbs_OUT
            assert state(hollow,0,0,z)==TopAbs_IN
        reversed_order,_,_=matched(sections,list(reversed(rows)),ruled)
        assert isclose(volume(hollow),volume(reversed_order),abs_tol=1e-5)
        single=[(z,o,[h[0] if h[0][0].startswith("a") else h[1]]) for z,o,h in sections]
        one,_,_=matched(single,[rows[0]],ruled)
        assert state(one,-8,0,5)==TopAbs_OUT and state(one,8,0,5)==TopAbs_IN
        # Section ordering alone would make the passages switch at the middle.
        def reject(s,r,expected):
            try:
                matched(s,r,ruled)
            except ValueError as exc:
                assert expected in str(exc), str(exc)
            else:
                raise AssertionError("accepted negative: "+expected)
        reject(sections,[rows[0]],"unmatched")
        reject(sections,[rows[0],rows[0]],"ambiguous")
        reject(sections,[["a0","a1"],rows[1]],"incomplete")
        reject(sections,[["a0","b1","a2"],["b0","a1","b2"]],"overlap")
        tangent=[(z,o,[("a"+str(i),(-2,0,2)),("b"+str(i),(2,0,2))]) for i,(z,o,_) in enumerate(sections)]
        reject(tangent,rows,"overlap")
        near_wall=[(z,o,[("a"+str(i),(o[2]-3,0,3)),("b"+str(i),(-8,0,2))]) for i,(z,o,_) in enumerate(sections)]
        reject(near_wall,rows,"outer wall")
        print(("ruled" if ruled else "smooth"),"multi",volume(hollow),"single",volume(one),"cutters",*[volume(h) for h in holes],"conservation error",conservation_error,"six negative controls refused")
    print("native OCP independent checks passed")
if __name__=="__main__":
    main()
