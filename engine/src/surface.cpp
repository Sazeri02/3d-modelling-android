#include "thumbmesh/surface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace tmesh {
namespace {
using Status = SurfaceStatus;
using Point = std::array<double,3>;
using Triangle = std::array<Point,3>;
Point operator-(const Point& a, const Point& b) {
    return {a[0]-b[0], a[1]-b[1], a[2]-b[2]};
}
double dot(const Point& a, const Point& b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
Point cross(const Point& a, const Point& b) {
    return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
double norm(const Point& a) { return std::sqrt(dot(a,a)); }
Point normal(const Triangle& t) { return cross(t[1]-t[0],t[2]-t[0]); }

struct Box {
    Point low, high;
    explicit Box(const Point& p) : low(p), high(p) {}
    void include(const Point& p) {
        for (int k=0;k<3;++k) {
            low[k]=std::min(low[k],p[k]);
            high[k]=std::max(high[k],p[k]);
        }
    }
    bool overlaps(const Box& b) const {
        for (int k=0;k<3;++k)
            if (low[k]>b.high[k] || high[k]<b.low[k]) return false;
        return true;
    }
};

// Separating axes for triangles, including in-plane axes for coplanar
// contact. A segment can be represented by repeating one endpoint.
bool contact(const Triangle& a, const Triangle& b) {
    const Point na=normal(a), nb=normal(b);
    const auto separated = [&](const Point& axis) {
        const auto projection = [&](const Point& p) { return dot(p-a[0],axis); };
        const auto sa=std::minmax({0.,projection(a[1]),projection(a[2])});
        const auto sb=std::minmax({projection(b[0]),projection(b[1]),projection(b[2])});
        const double tol=1e-12*std::max({std::abs(sa.first),std::abs(sa.second),
                                         std::abs(sb.first),std::abs(sb.second)});
        return sa.first>sb.second+tol || sb.first>sa.second+tol;
    };
    if (separated(na) || separated(nb)) return false;
    for (int i=0;i<3;++i) {
        Point ea=a[(i+1)%3]-a[i], eb=b[(i+1)%3]-b[i];
        if (separated(cross(na,ea)) || separated(cross(nb,eb)) ||
            separated(cross(na,eb)) || separated(cross(nb,ea))) return false;
        for (int j=0;j<3;++j)
            if (separated(cross(ea,b[(j+1)%3]-b[j]))) return false;
    }
    return true;
}

struct Facet {
    std::array<uint32_t,3> index;
    Triangle p;
    Box box;
    uint32_t face;
    Facet(const RenderTriangle& t,const std::vector<Point>& v)
        : index{t.v0,t.v1,t.v2}, p{v[t.v0],v[t.v1],v[t.v2]}, box(p[0]), face(t.faceIndex) {
        box.include(p[1]);
        box.include(p[2]);
    }
};

bool unexpectedContact(const Facet& a, const Facet& b) {
    int shared=0, ia=-1, ib=-1;
    for (int i=0;i<3;++i) for (int j=0;j<3;++j) {
        if (a.index[i]==b.index[j]) { ++shared; ia=i; ib=j; }
    }
    if (!shared) return contact(a.p,b.p);
    if (shared==3) return true;
    if (shared==2) {
        // Opposed half-edges were verified first. Only coplanar triangles
        // folded onto the same side of the edge overlap away from the edge.
        auto x=normal(a.p), y=normal(b.p);
        return dot(x,y)<0 && norm(cross(x,y)) <= 1e-12*norm(x)*norm(y);
    }
    // If the triangles meet beyond the shared corner, their common ray
    // must reach the opposite edge of at least one of the two triangles.
    auto opposite=[](const Triangle& p,int i) -> Triangle {
        return {p[(i+1)%3],p[(i+2)%3],p[(i+2)%3]};
    };
    return contact(opposite(a.p,ia),b.p) || contact(a.p,opposite(b.p,ib));
}

// A median-split bounding volume hierarchy limits work on ordinary meshes.
// A separate budget bounds adversarial piles of coincident bounding boxes.
struct Search {
    struct Node {
        Box box;
        size_t begin, end, left=0, right=0;
    };
    const std::vector<Facet>& facets;
    std::vector<size_t> order;
    std::vector<Node> nodes;
    size_t visits=8000000, pairs=1500000;

    explicit Search(const std::vector<Facet>& input):facets(input),order(input.size()) {
        std::iota(order.begin(),order.end(),0);
        build(0,order.size());
    }
    size_t build(size_t begin,size_t end) {
        Box box=facets[order[begin]].box;
        for (size_t i=begin+1;i<end;++i) {
            const auto& b=facets[order[i]].box;
            box.include(b.low);
            box.include(b.high);
        }
        size_t index=nodes.size();
        nodes.push_back({box,begin,end});
        if (end-begin>8) {
            auto extent=box.high-box.low;
            auto k=std::max_element(extent.begin(),extent.end())-extent.begin();
            size_t mid=(begin+end)/2;
            auto center=[&](size_t i) {return facets[i].box.low[k]+facets[i].box.high[k];};
            std::nth_element(order.begin()+begin,order.begin()+mid,order.begin()+end,
                             [&](size_t a,size_t b) {return center(a)<center(b);});
            size_t left=build(begin,mid), right=build(mid,end);
            nodes[index].left=left;
            nodes[index].right=right;
        }
        return index;
    }
    SurfaceReport query(size_t i,size_t index=0) {
        if (!visits) return {Status::Limit};
        --visits;
        const Node& node=nodes[index];
        const auto& a=facets[i];
        if (!a.box.overlaps(node.box)) return {Status::Clear};
        if (node.left) {
            auto result=query(i,node.left);
            if (result.status!=Status::Clear) return result;
            return query(i,node.right);
        }
        for (size_t n=node.begin;n<node.end;++n) {
            size_t j=order[n];
            if (j<=i || !a.box.overlaps(facets[j].box)) continue;
            if (!pairs) return {Status::Limit};
            --pairs;
            if (unexpectedContact(a,facets[j])) return {Status::Contact,a.face+1,facets[j].face+1};
        }
        return {Status::Clear};
    }
};

struct Shell {
    Point sample;
    Box bounds;
    std::vector<size_t> members;
    double volume6=0;
    explicit Shell(Point seed):sample(seed),bounds(seed) {}
};

SurfaceReport checkShells(const std::vector<Facet>& facets, size_t vertexCount, std::vector<bool>* flip) {
    // With a single fan at each vertex, sharing a vertex implies same shell.
    std::vector<uint32_t> parent(vertexCount);
    std::iota(parent.begin(),parent.end(),0);
    const auto root=[&](uint32_t i) {
        while (parent[i]!=i) {parent[i]=parent[parent[i]]; i=parent[i];}
        return i;
    };
    for (const auto& t:facets)
        for (int i=1;i<3;++i) parent[root(t.index[i])]=root(t.index[0]);
    std::vector<Shell> shells;
    std::vector<int> group(vertexCount,-1);
    for (size_t i=0;i<facets.size();++i) {
        const auto& t=facets[i];
        int& id=group[root(t.index[0])];
        if (id==-1) {
            if (shells.size()>=512) return {Status::Limit};
            id=int(shells.size());
            shells.emplace_back(t.p[0]);
        }
        Shell& s=shells[id];
        s.members.push_back(i);
        for (auto p:t.p) s.bounds.include(p);
        s.volume6+=dot(t.p[0]-s.sample,normal(t.p));
    }
    size_t remaining=2000000;
    for (const auto& s:shells) {
        bool cavity=false;
        for (const auto& other:shells) {
            if (&other==&s || !other.bounds.overlaps(Box(s.sample))) continue;
            if (other.members.size()>remaining) return {Status::Limit};
            remaining-=other.members.size();
            // Sum signed solid angles. This avoids ray parity errors at a
            // triangulation seam and does not depend on the shell's winding.
            double angle=0;
            for (size_t i:other.members) {
                const auto& p=facets[i].p;
                Point a=p[0]-s.sample,b=p[1]-s.sample,c=p[2]-s.sample;
                double x=norm(a), y=norm(b), z=norm(c);
                angle+=2*std::atan2(dot(a,cross(b,c)),x*y*z+dot(a,b)*z+dot(b,c)*x+dot(c,a)*y);
            }
            if (!std::isfinite(angle)) return {Status::Incomplete};
            if (std::abs(angle)<1e-5) continue;
            if (std::abs(std::abs(angle)-4*std::acos(-1.))>1e-5) return {Status::Incomplete};
            cavity=!cavity;
        }
        const uint32_t face=facets[s.members.front()].face+1;
        double size=norm(s.bounds.high-s.bounds.low);
        if (std::abs(s.volume6)<=1e-12*size*size*size) return {Status::Degenerate,face};
        if ((s.volume6<0)!=cavity) {
            if (!flip) return {Status::Winding,face};
            for (size_t i:s.members) (*flip)[facets[i].face]=true;
        }
    }
    return {Status::Clear,0,0,uint32_t(shells.size())};
}
} // namespace

bool withinSurfaceLimits(const Mesh& m) {
    if (m.vertices.size()>65536 || m.faces.size()>65536) return false;
    size_t triangles=0, projectionWork=0;
    for (const auto& f:m.faces) {
        size_t n=f.verts.size();
        if (n>512) return false;
        if (n>=3) triangles+=n-2;
        if (n>4) projectionWork+=n*n;
        if (triangles>65536 || projectionWork>4000000) return false;
    }
    return true;
}

static SurfaceReport inspect(const Mesh& m, std::vector<bool>* flip) {
    if (!withinSurfaceLimits(m)) return {Status::Limit};
    if (m.evaluationFailed || m.faces.empty() || !m.isValid()) return {Status::Incomplete};
    size_t expected=0, fanWork=0;
    for (const auto& f:m.faces) expected+=f.verts.size()-2;
    for (uint32_t i=0;i<m.vertices.size();++i) {
        size_t count=m.vertexEdges(i).size();
        fanWork+=count*count;
        if (fanWork>8000000) return {Status::Limit};
        if (!count) return {Status::Incomplete};
    }
    const auto d=m.diagnose();
    if (d.nonManifoldEdgeCount || d.boundaryEdgeCount) {
        for (auto& e:m.edges()) {
            if (e.faces.size()==1) return {Status::Open,e.faces[0]+1};
            if (e.faces.size()<2) return {Status::Incomplete};
            auto forward=[&](uint32_t id) {
                const auto& v=m.faces[id].verts;
                auto i=std::find(v.begin(),v.end(),e.v0)-v.begin();
                return v[(i+1)%v.size()]==e.v1;
            };
            if (e.faces.size()>2 || forward(e.faces[0])==forward(e.faces[1]))
                return {Status::BadEdge,e.faces[0]+1,e.faces[1]+1};
        }
        return {Status::Incomplete};
    }
    if (d.nonManifoldVertexCount) return {Status::SplitFan};
    auto triangles=m.triangulate();
    if (triangles.size()!=expected) return {Status::Incomplete};
    std::vector<Point> vertices;
    vertices.reserve(m.vertices.size());
    for (auto& v:m.vertices) vertices.push_back({v.pos.x,v.pos.y,v.pos.z});
    std::vector<Facet> facets;
    facets.reserve(expected);
    for (auto& t:triangles) {
        const auto& f=facets.emplace_back(t,vertices);
        double scale=std::max({norm(f.p[1]-f.p[0]),norm(f.p[2]-f.p[1]),norm(f.p[0]-f.p[2])});
        if (norm(normal(f.p))<=scale*scale*1e-12) return {Status::Degenerate,t.faceIndex+1};
    }
    if (!d.watertight || facets.empty()) return {Status::Incomplete};
    Search search(facets);
    for (size_t i=0;i<facets.size();++i) {
        auto result=search.query(i);
        if (result.status!=Status::Clear) return result;
    }
    return checkShells(facets,vertices.size(),flip);
}

SurfaceReport inspectSurface(const Mesh& mesh) { return inspect(mesh,nullptr); }

bool orientClosedShells(Mesh& mesh, uint32_t& flippedCount) {
    std::vector<bool> flip(mesh.faces.size());
    if (inspect(mesh,&flip).status!=Status::Clear) return false;
    for (size_t i=0;i<flip.size();++i) {
        if (!flip[i]) continue;
        mesh.faces[i].reverseWinding();
        ++flippedCount;
    }
    mesh.markTopologyDirty();
    return true;
}

} // namespace tmesh
