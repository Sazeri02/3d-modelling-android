#include "thumbmesh/surface.hpp"
#include "thumbmesh/io.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace tmesh;
using Result = SurfaceStatus;
static int checked=0;
static SurfaceReport check(const Mesh& m, Result expected, int shells=0) {
    auto result=inspectSurface(m);
    if (result.status!=expected || result.shells!=uint32_t(shells)) {
        std::cerr << "Case " << checked << " expected " << int(expected) << " got "
                  << int(result.status) << " at " << result.first << "," << result.second << '\n';
        throw std::runtime_error("Surface diagnosis mismatch");
    }
    if ((expected==Result::Contact || expected==Result::BadEdge) && (!result.first || !result.second))
        throw std::runtime_error("No face pair");
    ++checked;
    return result;
}
static Mesh inverted(Mesh m) {
    for (auto& f:m.faces) f.reverseWinding();
    m.markTopologyDirty();
    return m;
}
int main() {
    check({},Result::Incomplete);
    check(makePlane(),Result::Open);
    for (int kind=0;kind<=10;++kind) {
        if (kind==1) continue;
        check(makePrimitive(PrimitiveType(kind)),Result::Clear,1);
    }
    for (float s:{.0001f,.02f,1.f,1000.f}) {
        auto block=makeCube(s);
        check(block,Result::Clear,1);
        auto flipped=block;
        flipped.faces.front().reverseWinding();
        flipped.markTopologyDirty();
        check(flipped,Result::BadEdge);
        check(inverted(block),Result::Winding);
        auto cavity=block;
        cavity.append(makeCube(.7f*s),Mat4::identity(),0);
        check(cavity,Result::Winding);
        if (!ops::recalculateNormalsOutside(cavity).ok) return 1;
        check(cavity,Result::Clear,2);
        auto again=ops::recalculateNormalsOutside(cavity);
        if (!again.ok || again.affectedCount!=0) return 1;
        cavity.append(makeCube(.2f*s),Mat4::identity(),0);
        check(cavity,Result::Clear,3);
        for (auto shift:{Vec3{},Vec3{.5f,0,0},Vec3{.2f,.51f,.321f},Vec3{1,0,0},Vec3{1,1,0},Vec3{1,1,1}}) {
            auto m=block;
            m.append(block,Mat4::translate(shift*s),0);
            check(m,Result::Contact);
        }
        auto apart=block;
        apart.append(block,Mat4::translate({1.0001f*s,0,0}),0);
        check(apart,Result::Clear,2);
    }
    for (int x=-3;x<=3;++x) for (int y=-3;y<=3;++y) for (int z=-3;z<=3;++z) {
        auto m=makeCube();
        m.append(makeCube(),Mat4::translate({x*.5f,y*.5f,z*.5f}),0);
        bool hit=std::max({std::abs(x),std::abs(y),std::abs(z)})<=2;
        check(m,hit?Result::Contact:Result::Clear,hit?0:2);
    }
    auto overlap=makeCube();
    overlap.append(makeCube(),Mat4::translate({.5f,.25f,0}),0);
    overlap.faces[0].reverseWinding();
    const auto saved=overlap.faces;
    if (ops::recalculateNormalsOutside(overlap).ok) return 1;
    for (size_t i=0;i<saved.size();++i) if (saved[i].verts!=overlap.faces[i].verts) return 1;
    auto corner=makeCube();
    corner.append(makeCube(),Mat4::translate({1,1,1}),0);
    for (auto& f:corner.faces) for (auto& index:f.verts) {
        for (uint32_t j=0;j<8;++j) if ((corner.vertices[index].pos-corner.vertices[j].pos).lengthSq()==0)
            index=j;
    }
    corner.compact();
    check(corner,Result::SplitFan);
    auto folded=makeCube();
    folded.vertices[0].pos={.25f,.25f,-.9f};
    folded.markGeometryDirty();
    check(folded,Result::Contact);
    auto collapsed=makeCube();
    collapsed.vertices[0].pos=collapsed.vertices[1].pos;
    check(collapsed,Result::Degenerate);
    auto broken=makeCube();
    broken.faces[1].verts[0]=9999;
    check(broken,Result::Incomplete);
    auto failed=makeCube();
    failed.evaluationFailed=true;
    check(failed,Result::Incomplete);
    Mesh many;
    for (int i=0;i<513;++i) many.append(makeCube(),Mat4::translate({2.f*i,0,0}),0);
    check(many,Result::Limit);
    Mesh oversized;
    oversized.vertices.resize(65537);
    check(oversized,Result::Limit);
    auto torus=makeTorus(.6f,.18f,96,48);
    auto begin=std::chrono::steady_clock::now();
    check(torus,Result::Clear,1);
    auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin);
    std::cout<<checked<<" surface checks passed. 9216 triangle torus in "<<elapsed.count()<<" ms\n";
}
