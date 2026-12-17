// stlview: interactive 3D viewer for STL files, with mesh problems highlighted.
//
//   stlview part.stl
//   stlview part.stl --snapshot out.bmp [--yaw 30 --pitch 20]   render one frame to a file
//
// Controls:
//   drag            orbit            scroll       zoom
//   W               wireframe        E            toggle problem highlights
//   R               reset view       S            save screenshot (stlview.bmp)
//   arrows          orbit by keys    Q / Esc      quit
//
// What the colours mean:
//   blue-grey  front of a face (the outside, if winding is correct)
//   orange     back of a face: you're seeing a flipped triangle, an inside-out
//              part, or the inside of the mesh through a hole
//   red lines  open (boundary) edges: holes
//   magenta    non-manifold edges (shared by 3+ triangles)
//
// Uses legacy fixed-function OpenGL 2.1: no shaders to write, runs everywhere
// (including macOS, where it's deprecated but still supported).
#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(__APPLE__)
#include <OpenGL/gl.h>
#else
#if defined(_WIN32)
#define NOMINMAX  // otherwise windows.h turns std::min/std::max into macros
#include <windows.h>
#endif
#include <GL/gl.h>
#endif

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D  // OpenGL 1.3; Windows' gl.h stops at 1.1
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "stl/analysis.hpp"
#include "stl/quality.hpp"
#include "stl/stl_io.hpp"

using namespace stl;

namespace {

constexpr float kDefaultYaw = -35, kDefaultPitch = 25, kDefaultDist = 2.5f;

// GPU-ready copy of the mesh: flat-shaded, centered at the origin and scaled so
// its bounding-box diagonal is 2 (so the camera setup works for any part size).
struct Scene {
    std::vector<float> triPos, triNormal;  // 9 floats per triangle each
    std::vector<float> wirePos;            // every edge, 2 points
    std::vector<float> boundaryPos;        // open edges
    std::vector<float> nonManifoldPos;
    std::string title;
};

struct ViewState {
    float yaw = kDefaultYaw, pitch = kDefaultPitch, dist = kDefaultDist;
    bool wireframe = false, highlights = true;
    bool dragging = false;
    double lastX = 0, lastY = 0;
    bool wantSnapshot = false;
};

Scene buildScene(const Mesh& mesh, const QualityDetails& details, const QualityReport& q,
                 const std::string& path) {
    Scene s;
    BoundingBox box = boundingBox(mesh);
    Vec3 c = box.center();
    double scale = box.diagonal() > 0 ? 2.0 / box.diagonal() : 1.0;
    auto push = [&](std::vector<float>& out, const Vec3& p) {
        out.push_back(float((p.x - c.x) * scale));
        out.push_back(float((p.y - c.y) * scale));
        out.push_back(float((p.z - c.z) * scale));
    };

    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) {
        Vec3 n = mesh.computedNormal(i);
        for (const Vec3& p : mesh.corners(i)) {
            push(s.triPos, p);
            s.triNormal.insert(s.triNormal.end(), {float(n.x), float(n.y), float(n.z)});
        }
        auto t = mesh.corners(i);
        for (int k = 0; k < 3; ++k) {
            push(s.wirePos, t[k]);
            push(s.wirePos, t[(k + 1) % 3]);
        }
    }
    const auto& V = mesh.vertices();
    for (auto [a, b] : details.boundaryEdges) push(s.boundaryPos, V[a]), push(s.boundaryPos, V[b]);
    for (auto [a, b] : details.nonManifoldEdges) push(s.nonManifoldPos, V[a]), push(s.nonManifoldPos, V[b]);

    std::string file = path.substr(path.find_last_of("/\\") + 1);
    s.title = "stlview - " + file + " - " + std::to_string(q.triangles) + " triangles - ";
    if (q.ok()) {
        s.title += "clean";
    } else {
        std::vector<std::string> issues;
        if (q.boundaryEdges) issues.push_back(std::to_string(q.boundaryEdges) + " open edges");
        if (q.nonManifoldEdges) issues.push_back(std::to_string(q.nonManifoldEdges) + " non-manifold edges");
        if (q.flippedTriangles) issues.push_back(std::to_string(q.flippedTriangles) + " flipped");
        if (q.insideOut) issues.push_back("inside-out");
        if (q.duplicateTriangles) issues.push_back(std::to_string(q.duplicateTriangles) + " duplicates");
        if (q.degenerateTriangles) issues.push_back(std::to_string(q.degenerateTriangles) + " degenerate");
        if (q.normalMismatches) issues.push_back(std::to_string(q.normalMismatches) + " bad normals");
        for (std::size_t i = 0; i < issues.size(); ++i) s.title += (i ? ", " : "") + issues[i];
    }
    return s;
}

void drawBackground() {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glBegin(GL_QUADS);
    glColor3f(0.10f, 0.11f, 0.14f);
    glVertex2f(-1, -1);
    glVertex2f(1, -1);
    glColor3f(0.24f, 0.27f, 0.33f);
    glVertex2f(1, 1);
    glVertex2f(-1, 1);
    glEnd();
}

void setCamera(const ViewState& v, int w, int h, bool forGizmo) {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    double aspect = h > 0 ? double(w) / h : 1.0;
    double nearZ = 0.05, f = nearZ * std::tan(30.0 * 3.14159265358979 / 180.0);  // 60° vertical FOV
    glFrustum(-f * aspect, f * aspect, -f, f, nearZ, 100.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0, 0, forGizmo ? -3.0f : -v.dist);
    glRotatef(v.pitch, 1, 0, 0);
    glRotatef(-90, 1, 0, 0);  // CAD files are Z-up; OpenGL's camera is Y-up
    glRotatef(v.yaw, 0, 0, 1);
}

void drawLines(const std::vector<float>& pts, float r, float g, float b, float width) {
    if (pts.empty()) return;
    glColor3f(r, g, b);
    glLineWidth(width);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, pts.data());
    glDrawArrays(GL_LINES, 0, GLsizei(pts.size() / 3));
    glDisableClientState(GL_VERTEX_ARRAY);
}

void drawScene(const Scene& s, const ViewState& v, int w, int h) {
    glViewport(0, 0, w, h);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawBackground();

    // Lights are positioned before the camera transform, so they move with the
    // viewer (a "headlight") rather than staying fixed on the part.
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    const GLfloat key[] = {0.4f, 0.6f, 1.0f, 0.0f}, fill[] = {-0.6f, -0.2f, 0.5f, 0.0f};
    const GLfloat keyCol[] = {0.85f, 0.85f, 0.85f, 1}, fillCol[] = {0.30f, 0.30f, 0.35f, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, key);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, keyCol);
    glLightfv(GL_LIGHT0, GL_SPECULAR, keyCol);
    glLightfv(GL_LIGHT1, GL_POSITION, fill);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, fillCol);

    setCamera(v, w, h, false);
    glEnable(GL_DEPTH_TEST);

    if (!s.triPos.empty()) {
        // Two-sided lighting: back faces get their own (orange) material and are
        // lit with the normal reversed. That's what makes flipped faces visible.
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_LIGHT1);
        glEnable(GL_NORMALIZE);
        glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);
        const GLfloat ambient[] = {0.25f, 0.25f, 0.25f, 1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
        const GLfloat front[] = {0.62f, 0.70f, 0.80f, 1}, back[] = {0.95f, 0.45f, 0.10f, 1};
        const GLfloat spec[] = {0.25f, 0.25f, 0.25f, 1};
        glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, front);
        glMaterialfv(GL_BACK, GL_AMBIENT_AND_DIFFUSE, back);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
        glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 40);

        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, s.triPos.data());
        glNormalPointer(GL_FLOAT, 0, s.triNormal.data());
        GLsizei count = GLsizei(s.triPos.size() / 3);

        // Two passes: back faces pushed further away than front faces. Where a
        // front and back face meet at a silhouette edge they'd otherwise tie on
        // depth and leave an orange fringe. Both passes are offset so the lines
        // drawn afterwards sit on top without z-fighting.
        glEnable(GL_CULL_FACE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glCullFace(GL_FRONT);
        glPolygonOffset(2, 4);
        glDrawArrays(GL_TRIANGLES, 0, count);
        glCullFace(GL_BACK);
        glPolygonOffset(1, 1);
        glDrawArrays(GL_TRIANGLES, 0, count);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glDisable(GL_CULL_FACE);

        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisable(GL_LIGHTING);
    }

    if (v.wireframe) drawLines(s.wirePos, 0.08f, 0.10f, 0.14f, 1.0f);
    if (v.highlights) {
        drawLines(s.boundaryPos, 1.0f, 0.15f, 0.15f, 3.0f);
        drawLines(s.nonManifoldPos, 1.0f, 0.2f, 1.0f, 3.0f);
    }

    // Axis gizmo in the bottom-left corner: X red, Y green, Z blue.
    int g = std::max(60, std::min(w, h) / 7);
    glViewport(0, 0, g, g);
    glClear(GL_DEPTH_BUFFER_BIT);
    setCamera(v, 1, 1, true);
    glLineWidth(2.5f);
    glBegin(GL_LINES);
    glColor3f(0.95f, 0.30f, 0.30f); glVertex3f(0, 0, 0); glVertex3f(1, 0, 0);
    glColor3f(0.35f, 0.85f, 0.35f); glVertex3f(0, 0, 0); glVertex3f(0, 1, 0);
    glColor3f(0.35f, 0.55f, 1.00f); glVertex3f(0, 0, 0); glVertex3f(0, 0, 1);
    glEnd();
}

bool saveBmp(const std::string& path, int w, int h) {
    std::vector<unsigned char> px(std::size_t(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());

    int rowSize = (w * 3 + 3) & ~3;  // BMP rows are padded to 4 bytes
    std::uint32_t dataSize = std::uint32_t(rowSize) * h, fileSize = 54 + dataSize;
    unsigned char hdr[54] = {'B', 'M'};
    auto put32 = [&](int off, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) hdr[off + i] = (v >> (8 * i)) & 0xFF;
    };
    put32(2, fileSize);
    put32(10, 54);
    put32(14, 40);
    put32(18, std::uint32_t(w));
    put32(22, std::uint32_t(h));  // positive height = bottom-up, same as glReadPixels
    hdr[26] = 1;
    hdr[28] = 24;
    put32(34, dataSize);

    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<char*>(hdr), 54);
    std::vector<unsigned char> row(rowSize, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {  // RGB -> BGR
            const unsigned char* p = &px[(std::size_t(y) * w + x) * 3];
            row[x * 3] = p[2];
            row[x * 3 + 1] = p[1];
            row[x * 3 + 2] = p[0];
        }
        f.write(reinterpret_cast<char*>(row.data()), rowSize);
    }
    return bool(f);
}

ViewState& state(GLFWwindow* w) { return *static_cast<ViewState*>(glfwGetWindowUserPointer(w)); }

void onMouseButton(GLFWwindow* w, int button, int action, int) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;
    ViewState& v = state(w);
    v.dragging = action == GLFW_PRESS;
    glfwGetCursorPos(w, &v.lastX, &v.lastY);
}

void onCursor(GLFWwindow* w, double x, double y) {
    ViewState& v = state(w);
    if (!v.dragging) return;
    v.yaw += float(x - v.lastX) * 0.4f;
    v.pitch = std::clamp(v.pitch + float(y - v.lastY) * 0.4f, -89.0f, 89.0f);
    v.lastX = x;
    v.lastY = y;
}

void onScroll(GLFWwindow* w, double, double dy) {
    ViewState& v = state(w);
    v.dist = std::clamp(v.dist * float(std::pow(0.9, dy)), 0.3f, 30.0f);
}

void onKey(GLFWwindow* w, int key, int, int action, int) {
    if (action == GLFW_RELEASE) return;
    ViewState& v = state(w);
    switch (key) {
        case GLFW_KEY_ESCAPE:
        case GLFW_KEY_Q: glfwSetWindowShouldClose(w, GLFW_TRUE); break;
        case GLFW_KEY_W: v.wireframe = !v.wireframe; break;
        case GLFW_KEY_E: v.highlights = !v.highlights; break;
        case GLFW_KEY_S: v.wantSnapshot = true; break;
        case GLFW_KEY_R: v = ViewState{}; break;
        case GLFW_KEY_LEFT: v.yaw -= 5; break;
        case GLFW_KEY_RIGHT: v.yaw += 5; break;
        case GLFW_KEY_UP: v.pitch = std::min(v.pitch + 5, 89.0f); break;
        case GLFW_KEY_DOWN: v.pitch = std::max(v.pitch - 5, -89.0f); break;
        default: break;
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string path, snapshot;
    ViewState view;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        bool hasNext = i + 1 < argc;
        if (a == "--snapshot" && hasNext) snapshot = argv[++i];
        else if (a == "--yaw" && hasNext) view.yaw = std::stof(argv[++i]);
        else if (a == "--pitch" && hasNext) view.pitch = std::stof(argv[++i]);
        else if (a == "--zoom" && hasNext) view.dist = kDefaultDist / std::stof(argv[++i]);
        else if (a == "--wire") view.wireframe = true;
        else path = a;
    }
    if (path.empty()) {
        std::cerr << "usage: stlview <file.stl> [--snapshot out.bmp] [--yaw deg] [--pitch deg] "
                     "[--zoom x] [--wire]\n";
        return 1;
    }

    Mesh mesh;
    try {
        mesh = readStl(path);
    } catch (const std::exception& e) {
        std::cerr << "stlview: " << e.what() << '\n';
        return 1;
    }
    QualityDetails details;
    QualityReport q = checkQuality(mesh, &details);
    Scene scene = buildScene(mesh, details, q, path);
    std::cout << scene.title << '\n';

    if (!glfwInit()) {
        std::cerr << "stlview: could not initialise GLFW (no display?)\n";
        return 1;
    }
    glfwWindowHint(GLFW_SAMPLES, 4);  // antialiasing
    if (!snapshot.empty()) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* win = glfwCreateWindow(1100, 800, scene.title.c_str(), nullptr, nullptr);
    if (!win) {
        std::cerr << "stlview: could not create an OpenGL window\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);
    glfwSetWindowUserPointer(win, &view);
    glfwSetMouseButtonCallback(win, onMouseButton);
    glfwSetCursorPosCallback(win, onCursor);
    glfwSetScrollCallback(win, onScroll);
    glfwSetKeyCallback(win, onKey);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_LINE_SMOOTH);

    int rc = 0;
    if (!snapshot.empty()) {
        int w, h;
        glfwGetFramebufferSize(win, &w, &h);
        drawScene(scene, view, w, h);
        glFinish();
        if (saveBmp(snapshot, w, h)) std::cout << "saved " << snapshot << '\n';
        else std::cerr << "stlview: could not write " << snapshot << '\n', rc = 1;
    } else {
        std::cout << "drag: orbit   scroll: zoom   W: wireframe   E: highlights   R: reset   "
                     "S: screenshot   Q: quit\n";
        while (!glfwWindowShouldClose(win)) {
            int w, h;
            glfwGetFramebufferSize(win, &w, &h);  // pixels, not points (Retina)
            drawScene(scene, view, w, h);
            if (view.wantSnapshot) {
                view.wantSnapshot = false;
                if (saveBmp("stlview.bmp", w, h)) std::cout << "saved stlview.bmp\n";
            }
            glfwSwapBuffers(win);
            glfwWaitEventsTimeout(0.1);
        }
    }
    glfwDestroyWindow(win);
    glfwTerminate();
    return rc;
}
