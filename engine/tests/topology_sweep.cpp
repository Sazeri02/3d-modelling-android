#include <stdexcept>
#include "thumbmesh/io.hpp"
#include "thumbmesh/surface.hpp"
#include <iostream>
#include <map>
#include <numeric>
#include <iomanip>
#include <sstream>
using namespace std;
using namespace tmesh;
static const char *names[] = {"cube",  "plane", "sphere",  "cylinder", "cone", "torus",
                              "prism", "ico",   "capsule", "pyramid",  "tube"};
struct Metrics {
    int open = 0, over = 0, same = 0, zero = 0, badLink = 0;
    MeshDiagnostics d;
    explicit Metrics(const Mesh &m) {
        d = m.diagnose();
        // Independent checks on the triangulation delivered to the GPU and STL.
        map<pair<unsigned, unsigned>, pair<int, int>> e;
        vector<vector<pair<unsigned, unsigned>>> fans(m.vertices.size());
        for (auto t : m.triangulate()) {
            unsigned a[] = {t.v0, t.v1, t.v2};
            Vec3 p = m.vertices[t.v0].pos, q = m.vertices[t.v1].pos, r = m.vertices[t.v2].pos;
            if ((q - p).cross(r - p).length() < 1e-10f)
                ++zero;
            for (int i = 0; i < 3; ++i) {
                auto u = a[i], v = a[(i + 1) % 3];
                auto &x = e[minmax(u, v)];
                ++x.first;
                x.second += u < v ? 1 : -1;
                fans[u].emplace_back(v, a[(i + 2) % 3]);
            }
        }
        for (auto [key, x] : e) {
            if (x.first == 1)
                ++open;
            if (x.first > 2)
                ++over;
            if (x.first == 2 && x.second != 0)
                ++same;
        }
        for (auto &pairs : fans) {
            if (pairs.empty())
                continue;
            vector<unsigned> connected{pairs.front().first};
            auto has = [&](unsigned u) {
                return find(connected.begin(), connected.end(), u) != connected.end();
            };
            size_t old = 0;
            while (old != connected.size()) {
                old = connected.size();
                for (auto [a, b] : pairs) {
                    if (has(a) && !has(b))
                        connected.push_back(b);
                    if (has(b) && !has(a))
                        connected.push_back(a);
                }
            }
            for (auto [a, b] : pairs)
                if (!has(a) || !has(b)) {
                    ++badLink;
                    break;
                }
        }
    }
    bool issue() const { return open || over || same || zero || badLink || !d.watertight; }
    string str() const {
        ostringstream s;
        s << " V=" << d.vertexCount << " F=" << d.faceCount << " watertight=" << d.watertight
          << " boundary=" << d.boundaryEdgeCount << " triOpen=" << open << " triOver=" << over
          << " sameDir=" << same << " flatTri=" << zero << " splitFan=" << badLink
          << " Euler=" << d.eulerCharacteristic << " vol=" << setprecision(8) << d.signedVolume;
        return s.str();
    }
};
struct Group {
    int n = 0, rejected = 0, bad = 0, nonwatertight = 0, same = 0, zero = 0, link = 0, wrongVol = 0;
    string example;
    void add(const Mesh &m, bool ok, string id, float expected = -1) {
        n++;
        if (!ok) {
            ++rejected;
            return;
        }
        Metrics t(m);
        bool vol = expected >= 0 && abs(expected - t.d.signedVolume) > 1e-4f;
        if (t.issue() || vol) {
            ++bad;
            if (example.empty())
                example = id + t.str();
        }
        nonwatertight += !t.d.watertight;
        same += t.same > 0;
        zero += t.zero > 0;
        link += t.badLink > 0;
        wrongVol += vol;
    }
    void print(string label) {
        cout << label << " cases=" << n << " rejected=" << rejected << " flagged=" << bad
             << " notClosedByEngine=" << nonwatertight << " sameDir=" << same << " flatTri=" << zero
             << " splitFan=" << link << " volMismatch=" << wrongVol << '\n';
        if (bad || (rejected == n && !label.starts_with("loopcut ")))
            throw std::runtime_error(label + example);
    }
};

static void testBevelEndpoints() {
    // The torus strip used to fold back into a neighboring face at its
    // endpoint. Polygon incidence and triangle areas both looked valid.
    for (auto [shape,seed] : {pair{PrimitiveType::Torus,7u}, pair{PrimitiveType::Torus,9u},
                              pair{PrimitiveType::Sphere,43u}, pair{PrimitiveType::IcoSphere,0u},
                              pair{PrimitiveType::Capsule,0u}}) {
        const auto base = makePrimitive(shape);
        auto e = base.edges().at(seed);
        for (int segments=1; segments<=6; ++segments) {
            auto m=base;
            m.setEdgeSelected(e.v0,e.v1,true);
            if (!ops::bevelEdges(m,.025f,segments,.5f).ok ||
                inspectSurface(m).status != SurfaceStatus::Clear)
                throw runtime_error("Invalid bevel endpoint on "+to_string(seed));
        }
    }
    cout << "30 curved bevels passed independent surface checks" << endl;
}

static void testSmallBevels() {
    for (float width : {0.0001f, 0.0003f, 0.001f}) {
        for (int kind : {0, 1, 2}) {
            auto m = makeCube(.020f);
            m.vertices[0].selected = true;
            m.faces[0].selected = true;
            auto e = m.edges()[0];
            m.setEdgeSelected(e.v0, e.v1, true);
            auto result = kind == 0 ? ops::bevelEdges(m, width) :
                          kind == 1 ? ops::bevelFaces(m, width) : ops::bevelVertices(m, width);
            if (!result.ok || !m.diagnose().watertight) throw runtime_error("Small bevel failed");
            bool measured = false;
            for (const auto& v : m.vertices) {
                for (float coordinate : {v.pos.x, v.pos.y, v.pos.z}) {
                    float inset = 0.010f - abs(coordinate);
                    if (abs(inset) < 1e-7f) continue;
                    if (abs(inset-width) > 1e-7f) throw runtime_error("Bevel changed the requested width");
                    measured = true;
                }
            }
            if (!measured) throw runtime_error("No beveled corner");
        }
    }
    for (float bad : {0.f, -1.f, 0.46f, std::numeric_limits<float>::quiet_NaN(), 1e-15f}) {
        auto m = makeCube(.020f);
        m.vertices[0].selected = true;
        m.faces[0].selected = true;
        auto before = m.selectedEdges;
        if (ops::bevelFaces(m,bad).ok || ops::bevelVertices(m,bad).ok ||
            m.selectedEdges != before || m.vertices.size() != 8 || m.faces.size() != 6)
            throw runtime_error("Invalid bevel mutated input");
    }
    cout << "Submillimetre edge, face and vertex bevels and refused widths passed" << endl;
}

int main() {
    testSmallBevels();
    testBevelEndpoints();
    cout << unitbuf;
    for (int i = 0; i <= 10; ++i) {
        auto m = makePrimitive(PrimitiveType(i));
        cout << "base " << names[i] << Metrics(m).str() << '\n';
    }
    string labels[] = {"Union", "Subtract", "Intersect"};
    for (int o = 0; o < 3; ++o) {
        Group group;
        for (int a = -4; a <= 4; ++a)
            for (int b = -4; b <= 4; ++b)
                for (int c = -4; c <= 4; ++c) {
                    if (a == 0 && b == 0 && c == 0)
                        continue;
                    Vec3 delta{a * .2f, b * .2f, c * .2f};
                    auto other = makeCube();
                    for (auto &v : other.vertices)
                        v.pos += delta;
                    auto out = computeBooleanCSG(makeCube(), other, BooleanOp(o));
                    float common = (1 - abs(delta.x)) * (1 - abs(delta.y)) * (1 - abs(delta.z));
                    group.add(out, true, to_string(a) + "," + to_string(b) + "," + to_string(c),
                              o == 0   ? 2 - common
                              : o == 1 ? 1 - common
                                       : common);
                }
        group.print("CSG " + labels[o] + " grid x .2");
    }
    for (int i = 0; i <= 10; ++i) {
        if (i == 1)
            continue;
        auto base = makePrimitive(PrimitiveType(i));
        for (int cuts : {1, 3, 8}) {
            Group g;
            for (unsigned e = 0; e < base.edges().size(); ++e) {
                auto m = base;
                auto edge = base.edges()[e];
                bool quad = false;
                for (auto f : edge.faces) quad |= base.faces[f].verts.size() == 4;
                m.setEdgeSharp(edge.v0,edge.v1,true);
                m.setEdgeCrease(edge.v0,edge.v1,.625f);
                auto r = ops::loopCut(m, e, cuts==1 ? .2f : cuts==3 ? .85f : .05f, cuts);
                if (r.ok != quad) throw runtime_error("Quad strip support changed");
                if (!quad) {
                    if (m.vertices.size()!=base.vertices.size() || m.faces.size()!=base.faces.size() ||
                        m.edgeCrease(edge.v0,edge.v1)!=.625f || !m.isEdgeSharp(edge.v0,edge.v1))
                        throw runtime_error("Refusal changed geometry or edge tags");
                    for (size_t f=0; f<m.faces.size(); ++f)
                        if (m.faces[f].verts != base.faces[f].verts) throw runtime_error("Refusal changed face");
                } else {
                    int count = 0;
                    for (auto [key,weight] : m.edgeCreases) if (weight==.625f) {
                        ++count;
                        if (!m.isEdgeSharp(key.a,key.b) || m.findEdgeIndex(key.a,key.b)<0)
                            throw runtime_error("Missing child edge or tag");
                    }
                    if (count!=cuts+1 || m.findEdgeIndex(edge.v0,edge.v1)>=0)
                        throw runtime_error("Cut left unmatched edge");
                }
                g.add(m, r.ok, "edge=" + to_string(e));
            }
            g.print(string("loopcut ") + names[i] + " cuts=" + to_string(cuts));
        }
    }
    for (int segments : {1, 2, 3, 6}) {
        Group g;
        for (int mask = 1; mask <= 4095; ++mask) {
            auto m = makeCube();
            for (unsigned j = 0; j < 12; ++j)
                if ((mask >> j) & 1) {
                    auto e = m.edges()[j];
                    m.setEdgeSelected(e.v0, e.v1, true);
                }
            auto r = ops::bevelEdges(m, .08f, segments, .5f);
            g.add(m, r.ok, "mask=" + to_string(mask));
        }
        if (g.rejected) return 1;
        g.print("cube bevel segs=" + to_string(segments));
    }
    for (int i = 0; i <= 10; ++i) {
        if (i == 1)
            continue;
        auto base = makePrimitive(PrimitiveType(i));
        Group bv, be;
        for (unsigned e = 0; e < base.edges().size(); ++e) {
            auto m = base;
            auto edge = m.edges()[e];
            m.setEdgeSelected(edge.v0, edge.v1, true);
            auto r = ops::bevelEdges(m, .025f, 2, .5f);
            be.add(m, r.ok, "edge=" + to_string(e));
        }
        for (unsigned j = 0; j < base.vertices.size(); ++j) {
            auto m = base;
            m.vertices[j].selected = true;
            auto r = ops::bevelVertices(m, .025f);
            bv.add(m, r.ok, "v=" + to_string(j));
        }
        if (be.rejected || bv.rejected) return 1;
        be.print(string("edge bevel ") + names[i]);
        bv.print(string("vertex bevel ") + names[i]);
    }
    for (int op = 0; op < 5; ++op) {
        Group g;
        for (int mask = 1; mask < 64; ++mask) {
            auto m = makeCube();
            for (int i = 0; i < 6; ++i)
                m.faces[i].selected = (mask >> i) & 1;
            auto initial = m;
            auto r = op < 3 ? ops::extrudeFaces(m, .2f, AxisLock::Free, ops::ExtrudeMode(op))
                            : ops::insetFaces(m, .2f, 0, op == 4);
            if (!r.ok && op==0) {
                if (initial.vertices.size()!=m.vertices.size() || initial.faces.size()!=m.faces.size())
                    throw runtime_error("Region refusal changed mesh size");
                for (size_t j=0; j<m.vertices.size(); ++j)
                    if ((initial.vertices[j].pos-m.vertices[j].pos).lengthSq()!=0)
                        throw runtime_error("Region refusal moved a vertex");
                for (size_t j=0; j<m.faces.size(); ++j)
                    if (initial.faces[j].verts!=m.faces[j].verts || initial.faces[j].selected!=m.faces[j].selected)
                        throw runtime_error("Region refusal changed topology or selection");
            }
            g.add(m, r.ok, "mask=" + to_string(mask));
        }
        if (g.rejected > (op == 0 ? 16 : 0)) return 1;
        g.print("cube face op=" + to_string(op));
    }
    for (int i : {0, 2, 3, 4, 5, 6, 7, 8, 9, 10}) {
        auto base = makePrimitive(PrimitiveType(i));
        auto cut = base;
        auto r = ops::bisectMesh(cut, {0, 0, 0}, {0, 1, 0}, false, true, true);
        if (!r.ok || Metrics(cut).issue())
            return 1;
        if ((i == 5 || i == 10) && cut.diagnose().eulerCharacteristic != 0)
            return 1;
        cout << "cap " << names[i] << " ok=" << r.ok << " expectHalf=" << base.signedVolume() * .5f
             << Metrics(cut).str() << '\n';
        auto mir = applyMirrorModifier(base, true, false, false, true, .01f, true);
        if (Metrics(mir).issue())
            return 1;
        cout << "mirror " << names[i] << Metrics(mir).str() << '\n';
    }
    Group filled, filtered, joined, deleted;
    for (int prim = 0; prim < 11; prim++)
        if (prim != 1) {
            Mesh orig = makePrimitive(PrimitiveType(prim));
            orig.clearSelection();
            for (size_t i = 0; i < orig.faces.size(); i++) {
                auto m = orig;
                m.faces[i].selected = true;
                ops::deleteSelection(m, SelectMode::Face);
                ops::selectBoundaryEdges(m);
                auto r = ops::fillSelection(m, SelectMode::Edge);
                filled.add(m, r.ok, names[prim] + to_string(i), orig.signedVolume());
                if (!prim)
                    cout << "remove face " << i << " refill via select boundary" << Metrics(m).str()
                         << "\n";
            }
            for (int ax = 0; ax < 3; ax++) {
                auto m = orig;
                auto r = ops::symmetrizeMesh(m, ax, true);
                filtered.add(m, r.ok, string(names[prim]) + to_string(ax));
            }
        }
    filled.print("delete one face then boundary fill (all ten closed stock primitives)");
    filtered.print("symmetrize XYZ (closed primitives)");
    for (int ax = 0; ax < 3; ax++)
        for (int dir : {1, -1})
            for (int seg : {1, 2, 3})
                for (bool rev : {false, true}) {
                    Mesh m = makeCube();
                    Vec3 d{};
                    d[ax] = dir * 2;
                    m.append(makeCube(), Mat4::translate(d), 0);
                    vector<vector<uint32_t>> rings;
                    for (unsigned fi = 0; fi < m.faces.size(); fi++)
                        if (abs(m.computeFaceCenter(fi)[ax] * dir - (fi < 6 ? .5f : 1.5f)) < .001f) {
                            rings.push_back(m.faces[fi].verts);
                            m.faces[fi].selected = true;
                        }
                    if (rings.size() != 2)
                        return 1;
                    ops::deleteSelection(m, SelectMode::Face);
                    auto edges = m.edges();
                    if (rev)
                        reverse(edges.begin(), edges.end());
                    for (auto &e : edges)
                        if (e.faces.size() == 1)
                            m.setEdgeSelected(e.v0, e.v1, true);
                    if (m.selectedEdges.size() != 8)
                        return 2;
                    auto r = ops::bridgeSelectedEdges(m, seg);
                    joined.add(m, r.ok,
                               to_string(ax) + "-" + to_string(dir) + "-" + to_string(seg) + "-" +
                                   to_string(rev),
                               3);
                }
    joined.print("bridge two open boxes, 3 axes, 2 signs, 3 segments, two edge insertion orders");
    return filled.rejected || joined.rejected || filtered.rejected;
}
