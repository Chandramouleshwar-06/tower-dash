// shim.cpp - SDL2 / WebGL2 / SDL_ttf / SDL_mixer backend for WebShim.hpp.
// Only compiled for the browser build (see web/build.sh).
#include <SFML/WebShim.hpp>

#include <GLES3/gl3.h>
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_mixer.h>
#include <SDL_ttf.h>
#include <emscripten.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include <unordered_map>

namespace {

// --------------------------------------------------------------------------- //
// Subsystem start-up (lazy: the game loads assets before it opens the window)
// --------------------------------------------------------------------------- //
bool gSdl = false, gAudio = false, gTtf = false, gImg = false;

void ensureSdl() {
    if (gSdl) return;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0)
        std::fprintf(stderr, "[web] SDL_Init failed: %s\n", SDL_GetError());
    gSdl = true;
}

void ensureAudio() {
    if (gAudio) return;
    ensureSdl();
    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) != 0)
        std::fprintf(stderr, "[web] Mix_OpenAudio failed: %s\n", Mix_GetError());
    Mix_AllocateChannels(32);
    gAudio = true;
}

void ensureTtf() {
    if (gTtf) return;
    if (TTF_Init() != 0) std::fprintf(stderr, "[web] TTF_Init failed: %s\n", TTF_GetError());
    gTtf = true;
}

// Copy an SDL surface into a tightly packed RGBA8 buffer.
bool surfaceToRgba(SDL_Surface* src, std::vector<std::uint8_t>& out, int& w, int& h) {
    if (!src) return false;
    SDL_Surface* s = SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ABGR8888, 0);  // bytes R,G,B,A
    if (!s) return false;
    w = s->w;
    h = s->h;
    out.resize(static_cast<size_t>(w) * h * 4);
    SDL_LockSurface(s);
    for (int y = 0; y < h; ++y)
        std::memcpy(out.data() + static_cast<size_t>(y) * w * 4, static_cast<std::uint8_t*>(s->pixels) + y * s->pitch,
                    static_cast<size_t>(w) * 4);
    SDL_UnlockSurface(s);
    SDL_FreeSurface(s);
    return true;
}

GLuint uploadTexture(const std::uint8_t* rgba, int w, int h, bool smooth, bool repeat) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    GLint filter = smooth ? GL_LINEAR : GL_NEAREST;
    GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    return t;
}

// --------------------------------------------------------------------------- //
// Batched renderer: one shader, vertices pre-transformed to clip space on the CPU
// --------------------------------------------------------------------------- //
struct GVert {
    float x, y, u, v;
    std::uint8_t r, g, b, a;
};

struct Renderer {
    bool ready = false;
    GLuint prog = 0, vao = 0, vbo = 0, white = 0;
    GLuint curTex = 0;
    int vp[4] = {-1, -1, -1, -1};
    std::vector<GVert> batch;
    unsigned frame = 0;

    static GLuint compile(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::fprintf(stderr, "[web] shader error: %s\n", log);
        }
        return s;
    }

    void init() {
        const char* vs =
            "#version 300 es\n"
            "layout(location=0) in vec2 aPos;\n"
            "layout(location=1) in vec2 aUV;\n"
            "layout(location=2) in vec4 aCol;\n"
            "out vec2 vUV; out vec4 vCol;\n"
            "void main(){ vUV=aUV; vCol=aCol; gl_Position=vec4(aPos,0.0,1.0); }\n";
        const char* fs =
            "#version 300 es\n"
            "precision mediump float;\n"
            "in vec2 vUV; in vec4 vCol;\n"
            "uniform sampler2D uTex;\n"
            "out vec4 o;\n"
            "void main(){ o = texture(uTex, vUV) * vCol; }\n";
        prog = glCreateProgram();
        glAttachShader(prog, compile(GL_VERTEX_SHADER, vs));
        glAttachShader(prog, compile(GL_FRAGMENT_SHADER, fs));
        glLinkProgram(prog);
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "uTex"), 0);

        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(GVert), reinterpret_cast<void*>(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GVert), reinterpret_cast<void*>(8));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GVert), reinterpret_cast<void*>(16));

        const std::uint8_t px[4] = {255, 255, 255, 255};
        white = uploadTexture(px, 1, 1, false, false);

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glActiveTexture(GL_TEXTURE0);
        ready = true;
    }

    void flush() {
        if (batch.empty()) return;
        glUseProgram(prog);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBindTexture(GL_TEXTURE_2D, curTex);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch.size() * sizeof(GVert)), batch.data(),
                     GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(batch.size()));
        batch.clear();
    }

    // Submit triangles. texW/texH normalise pixel texCoords.
    void submit(const sf::RenderTarget& target, const sf::Vertex* v, std::size_t n, GLuint tex, float texW,
                float texH, const sf::Transform& t) {
        if (!ready || n == 0) return;
        const sf::View& view = target.getView();
        sf::Vector2u ws = target.getSize();
        const sf::FloatRect& r = view.getViewport();
        int x = static_cast<int>(std::lround(r.position.x * ws.x));
        int w = static_cast<int>(std::lround(r.size.x * ws.x));
        int h = static_cast<int>(std::lround(r.size.y * ws.y));
        int y = static_cast<int>(ws.y) - static_cast<int>(std::lround(r.position.y * ws.y)) - h;
        if (x != vp[0] || y != vp[1] || w != vp[2] || h != vp[3]) {
            flush();
            glViewport(x, y, w, h);
            vp[0] = x, vp[1] = y, vp[2] = w, vp[3] = h;
        }
        if (tex != curTex) {
            flush();
            curTex = tex;
        }
        sf::Vector2f c = view.getCenter(), s = view.getSize();
        float sx = 2.f / s.x, sy = -2.f / s.y;
        float iu = texW > 0.f ? 1.f / texW : 0.f, iv = texH > 0.f ? 1.f / texH : 0.f;
        batch.reserve(batch.size() + n);
        for (std::size_t i = 0; i < n; ++i) {
            sf::Vector2f p = t.transformPoint(v[i].position);
            batch.push_back({(p.x - c.x) * sx, (p.y - c.y) * sy, v[i].texCoords.x * iu, v[i].texCoords.y * iv,
                             v[i].color.r, v[i].color.g, v[i].color.b, v[i].color.a});
        }
    }
} gR;

// helper: append a quad (two triangles) to a small vertex list
void quad(std::vector<sf::Vertex>& out, sf::Vector2f p0, sf::Vector2f p1, sf::Color col, sf::Vector2f t0 = {},
          sf::Vector2f t1 = {}) {
    sf::Vertex a{p0, col, t0}, b{{p1.x, p0.y}, col, {t1.x, t0.y}}, c{p1, col, t1}, d{{p0.x, p1.y}, col, {t0.x, t1.y}};
    out.push_back(a);
    out.push_back(b);
    out.push_back(c);
    out.push_back(a);
    out.push_back(c);
    out.push_back(d);
}

// --------------------------------------------------------------------------- //
// Text: each distinct (string, size, outline) is rasterised once with SDL_ttf
// and cached as a GL texture; entries unused for a while are evicted.
// --------------------------------------------------------------------------- //
struct TextEntry {
    GLuint fill = 0, outline = 0;
    int fw = 0, fh = 0, ow = 0, oh = 0;
    float y0 = 0.f;              // local y of the fill bitmap's top
    sf::FloatRect ink;           // tight bounds of the fill glyphs (local space)
    unsigned lastFrame = 0;
};
std::unordered_map<std::string, TextEntry> gTextCache;
std::map<std::tuple<std::string, unsigned, int>, TTF_Font*> gFonts;

TTF_Font* fontFor(const std::string& path, unsigned size, int outline) {
    auto key = std::make_tuple(path, size, outline);
    auto it = gFonts.find(key);
    if (it != gFonts.end()) return it->second;
    ensureTtf();
    TTF_Font* f = TTF_OpenFont(path.c_str(), static_cast<int>(size));
    if (!f) std::fprintf(stderr, "[web] TTF_OpenFont(%s) failed: %s\n", path.c_str(), TTF_GetError());
    else if (outline > 0) TTF_SetFontOutline(f, outline);
    gFonts[key] = f;
    return f;
}

int outlinePx(float t) { return t <= 0.f ? 0 : std::max(1, static_cast<int>(std::lround(t))); }

TextEntry& textEntry(const std::string& fontPath, const std::string& str, unsigned size, int outline) {
    std::string key = fontPath + '\x01' + std::to_string(size) + '\x01' + std::to_string(outline) + '\x01' + str;
    auto it = gTextCache.find(key);
    if (it != gTextCache.end()) {
        it->second.lastFrame = gR.frame;
        return it->second;
    }
    TextEntry e;
    e.lastFrame = gR.frame;
    TTF_Font* f = fontFor(fontPath, size, 0);
    if (f && !str.empty()) {
        // SFML puts the baseline at y = characterSize; SDL_ttf at y = ascent
        e.y0 = static_cast<float>(size) - static_cast<float>(TTF_FontAscent(f));
        SDL_Color white{255, 255, 255, 255};
        std::vector<std::uint8_t> px;
        if (SDL_Surface* s = TTF_RenderUTF8_Blended(f, str.c_str(), white)) {
            if (surfaceToRgba(s, px, e.fw, e.fh)) {
                int minX = e.fw, minY = e.fh, maxX = -1, maxY = -1;
                for (int y = 0; y < e.fh; ++y)
                    for (int x = 0; x < e.fw; ++x)
                        if (px[(static_cast<size_t>(y) * e.fw + x) * 4 + 3] > 0) {
                            minX = std::min(minX, x);
                            maxX = std::max(maxX, x);
                            minY = std::min(minY, y);
                            maxY = std::max(maxY, y);
                        }
                if (maxX >= 0)
                    e.ink = {{static_cast<float>(minX), e.y0 + minY},
                             {static_cast<float>(maxX - minX + 1), static_cast<float>(maxY - minY + 1)}};
                if (gR.ready) e.fill = uploadTexture(px.data(), e.fw, e.fh, false, false);
            }
            SDL_FreeSurface(s);
        }
        if (outline > 0) {
            if (TTF_Font* fo = fontFor(fontPath, size, outline)) {
                if (SDL_Surface* s = TTF_RenderUTF8_Blended(fo, str.c_str(), white)) {
                    if (surfaceToRgba(s, px, e.ow, e.oh) && gR.ready)
                        e.outline = uploadTexture(px.data(), e.ow, e.oh, false, false);
                    SDL_FreeSurface(s);
                }
            }
        }
    }
    // don't cache bitmaps made before the GL context existed
    if (!gR.ready) {
        static TextEntry scratch;
        scratch = e;
        return scratch;
    }
    return gTextCache.emplace(key, e).first->second;
}

void evictText() {
    for (auto it = gTextCache.begin(); it != gTextCache.end();) {
        if (gR.frame - it->second.lastFrame > 90) {
            if (it->second.fill) glDeleteTextures(1, &it->second.fill);
            if (it->second.outline) glDeleteTextures(1, &it->second.outline);
            it = gTextCache.erase(it);
        } else {
            ++it;
        }
    }
}

// --------------------------------------------------------------------------- //
// Keyboard mapping
// --------------------------------------------------------------------------- //
SDL_Scancode toScancode(sf::Keyboard::Key k) {
    using K = sf::Keyboard::Key;
    int i = static_cast<int>(k);
    if (k >= K::A && k <= K::Z) return static_cast<SDL_Scancode>(SDL_SCANCODE_A + (i - static_cast<int>(K::A)));
    if (k == K::Num0) return SDL_SCANCODE_0;
    if (k >= K::Num1 && k <= K::Num9)
        return static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (i - static_cast<int>(K::Num1)));
    if (k >= K::F1 && k <= K::F12) return static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + (i - static_cast<int>(K::F1)));
    switch (k) {
        case K::Escape: return SDL_SCANCODE_ESCAPE;
        case K::LControl: return SDL_SCANCODE_LCTRL;
        case K::LShift: return SDL_SCANCODE_LSHIFT;
        case K::LAlt: return SDL_SCANCODE_LALT;
        case K::RControl: return SDL_SCANCODE_RCTRL;
        case K::RShift: return SDL_SCANCODE_RSHIFT;
        case K::RAlt: return SDL_SCANCODE_RALT;
        case K::Space: return SDL_SCANCODE_SPACE;
        case K::Enter: return SDL_SCANCODE_RETURN;
        case K::Backspace: return SDL_SCANCODE_BACKSPACE;
        case K::Tab: return SDL_SCANCODE_TAB;
        case K::Left: return SDL_SCANCODE_LEFT;
        case K::Right: return SDL_SCANCODE_RIGHT;
        case K::Up: return SDL_SCANCODE_UP;
        case K::Down: return SDL_SCANCODE_DOWN;
        default: return SDL_SCANCODE_UNKNOWN;
    }
}

sf::Keyboard::Key fromScancode(SDL_Scancode sc) {
    if (sc == SDL_SCANCODE_KP_ENTER) return sf::Keyboard::Key::Enter;
    for (int i = 0; i < static_cast<int>(sf::Keyboard::Key::KeyCount); ++i)
        if (toScancode(static_cast<sf::Keyboard::Key>(i)) == sc) return static_cast<sf::Keyboard::Key>(i);
    return sf::Keyboard::Key::Unknown;
}

Mix_Music* gCurrentMusicHandle = nullptr;
const sf::Music* gCurrentMusic = nullptr;

}  // namespace

namespace sf {

// --------------------------------------------------------------------------- //
// Clock
// --------------------------------------------------------------------------- //
Clock::Clock() : start_(emscripten_get_now()) {}
Time Clock::restart() {
    double now = emscripten_get_now();
    Time t{static_cast<float>((now - start_) / 1000.0)};
    start_ = now;
    return t;
}
Time Clock::getElapsedTime() const { return Time{static_cast<float>((emscripten_get_now() - start_) / 1000.0)}; }

// --------------------------------------------------------------------------- //
// Texture / Font
// --------------------------------------------------------------------------- //
Texture::~Texture() {
    if (gl_) glDeleteTextures(1, &gl_);
}

bool Texture::loadFromFile(const std::string& path) {
    if (!gImg) {
        IMG_Init(IMG_INIT_PNG);
        gImg = true;
    }
    SDL_Surface* s = IMG_Load(path.c_str());
    if (!s) return false;
    int w = 0, h = 0;
    bool ok = surfaceToRgba(s, pixels_, w, h);
    SDL_FreeSurface(s);
    if (!ok) return false;
    size_ = {static_cast<unsigned>(w), static_cast<unsigned>(h)};
    return true;
}

unsigned Texture::glHandle() const {
    if (!gl_ && gR.ready && !pixels_.empty())
        gl_ = uploadTexture(pixels_.data(), static_cast<int>(size_.x), static_cast<int>(size_.y), smooth_, repeated_);
    return gl_;
}

bool Font::openFromFile(const std::string& path) {
    SDL_RWops* rw = SDL_RWFromFile(path.c_str(), "rb");
    if (!rw) return false;
    SDL_RWclose(rw);
    path_ = path;
    return true;
}

// --------------------------------------------------------------------------- //
// Drawables
// --------------------------------------------------------------------------- //
void RenderTarget::drawTriangles(const Vertex* v, std::size_t n, const Texture* tex, const Transform& t) {
    GLuint h = tex ? tex->glHandle() : 0;
    if (!h) {
        h = gR.white;
        tex = nullptr;
    }
    gR.submit(*this, v, n, h, tex ? static_cast<float>(tex->getSize().x) : 1.f,
              tex ? static_cast<float>(tex->getSize().y) : 1.f, t);
}

void RenderTarget::clear(Color c) {
    if (!gR.ready) return;
    gR.flush();
    glClearColor(c.r / 255.f, c.g / 255.f, c.b / 255.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void VertexArray::draw(RenderTarget& target, RenderStates states) const {
    target.drawTriangles(v_.data(), v_.size(), states.texture, states.transform);
}

void Sprite::draw(RenderTarget& target, RenderStates states) const {
    float w = std::abs(static_cast<float>(rect_.size.x)), h = std::abs(static_cast<float>(rect_.size.y));
    float u0 = static_cast<float>(rect_.position.x), v0 = static_cast<float>(rect_.position.y);
    float u1 = u0 + rect_.size.x, v1 = v0 + rect_.size.y;
    std::vector<Vertex> v;
    v.reserve(6);
    quad(v, {0.f, 0.f}, {w, h}, color_, {u0, v0}, {u1, v1});
    target.drawTriangles(v.data(), v.size(), tex_, states.transform * getTransform());
}

void RectangleShape::draw(RenderTarget& target, RenderStates states) const {
    std::vector<Vertex> v;
    v.reserve(30);
    if (fill_.a > 0) quad(v, {0.f, 0.f}, size_, fill_);
    if (thickness_ != 0.f && outline_.a > 0) {
        float t = thickness_, w = size_.x, h = size_.y;
        quad(v, {-t, -t}, {w + t, 0.f}, outline_);   // top
        quad(v, {-t, h}, {w + t, h + t}, outline_);  // bottom
        quad(v, {-t, 0.f}, {0.f, h}, outline_);      // left
        quad(v, {w, 0.f}, {w + t, h}, outline_);     // right
    }
    target.drawTriangles(v.data(), v.size(), nullptr, states.transform * getTransform());
}

void CircleShape::draw(RenderTarget& target, RenderStates states) const {
    std::vector<Vertex> v;
    std::size_t n = std::max<std::size_t>(points_, 3);
    v.reserve(n * 3);
    Vector2f c{radius_, radius_};
    for (std::size_t i = 0; i < n; ++i) {
        float a0 = 6.2831853f * i / n - 1.5707963f, a1 = 6.2831853f * (i + 1) / n - 1.5707963f;
        v.push_back({c, fill_, {}});
        v.push_back({{c.x + std::cos(a0) * radius_, c.y + std::sin(a0) * radius_}, fill_, {}});
        v.push_back({{c.x + std::cos(a1) * radius_, c.y + std::sin(a1) * radius_}, fill_, {}});
    }
    target.drawTriangles(v.data(), v.size(), nullptr, states.transform * getTransform());
}

FloatRect Text::getLocalBounds() const {
    const TextEntry& e = textEntry(font_->path(), str_, size_, outlinePx(thickness_));
    FloatRect b = e.ink;
    if (b.size.x > 0.f && thickness_ > 0.f) {
        b.position -= Vector2f(thickness_, thickness_);
        b.size += Vector2f(2 * thickness_, 2 * thickness_);
    }
    return b;
}

void Text::draw(RenderTarget& target, RenderStates states) const {
    int o = outlinePx(thickness_);
    const TextEntry& e = textEntry(font_->path(), str_, size_, o);
    Transform t = states.transform * getTransform();
    std::vector<Vertex> v;
    v.reserve(6);
    if (o > 0 && e.outline) {
        float x0 = static_cast<float>(-o), y0 = e.y0 - o;
        quad(v, {x0, y0}, {x0 + e.ow, y0 + e.oh}, outline_, {0.f, 0.f},
             {static_cast<float>(e.ow), static_cast<float>(e.oh)});
        gR.submit(target, v.data(), v.size(), e.outline, static_cast<float>(e.ow), static_cast<float>(e.oh), t);
        v.clear();
    }
    if (e.fill) {
        quad(v, {0.f, e.y0}, {static_cast<float>(e.fw), e.y0 + e.fh}, fill_, {0.f, 0.f},
             {static_cast<float>(e.fw), static_cast<float>(e.fh)});
        gR.submit(target, v.data(), v.size(), e.fill, static_cast<float>(e.fw), static_cast<float>(e.fh), t);
    }
}

// --------------------------------------------------------------------------- //
// Window
// --------------------------------------------------------------------------- //
RenderWindow::~RenderWindow() = default;

void RenderWindow::create(VideoMode mode, const std::string& title, std::uint32_t) {
    if (sdlWindow_) {
        // already open: in the browser this is the "leave fullscreen" request
        EM_ASM({
            if (document.fullscreenElement && document.exitFullscreen) document.exitFullscreen().catch(function(){});
        });
        return;
    }
    ensureSdl();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    size_ = mode.size;
    SDL_Window* w = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                     static_cast<int>(size_.x), static_cast<int>(size_.y), SDL_WINDOW_OPENGL);
    if (!w) {
        std::fprintf(stderr, "[web] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return;
    }
    sdlWindow_ = w;
    glContext_ = SDL_GL_CreateContext(w);
    if (!glContext_) {
        std::fprintf(stderr, "[web] WebGL2 context failed: %s\n", SDL_GetError());
        return;
    }
    gR.init();
    open_ = true;
}

void RenderWindow::create(VideoMode mode, const std::string& title, State state) {
    if (!sdlWindow_) create(VideoMode({1280, 720}), title, Style::Default);
    (void)mode;
    if (state == State::Fullscreen) {
        // allowed because a click / key press just happened (transient user activation)
        EM_ASM({
            var el = document.documentElement;  // the page keeps the 16:9 box centred
            if (!document.fullscreenElement && el.requestFullscreen) el.requestFullscreen().catch(function(){});
        });
    }
}

std::optional<Event> RenderWindow::pollEvent() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
            case SDL_QUIT: return Event(Event::Closed{});
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    focus_ = false;
                    return Event(Event::FocusLost{});
                }
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                    focus_ = true;
                    return Event(Event::FocusGained{});
                }
                break;
            case SDL_KEYDOWN: {
                if (e.key.repeat && !keyRepeat_) break;
                Event::KeyPressed k;
                k.code = fromScancode(e.key.keysym.scancode);
                k.shift = (e.key.keysym.mod & KMOD_SHIFT) != 0;
                k.control = (e.key.keysym.mod & KMOD_CTRL) != 0;
                k.alt = (e.key.keysym.mod & KMOD_ALT) != 0;
                return Event(k);
            }
            case SDL_KEYUP: {
                Event::KeyReleased k;
                k.code = fromScancode(e.key.keysym.scancode);
                return Event(k);
            }
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP: {
                Mouse::Button b = e.button.button == SDL_BUTTON_RIGHT    ? Mouse::Button::Right
                                  : e.button.button == SDL_BUTTON_MIDDLE ? Mouse::Button::Middle
                                                                         : Mouse::Button::Left;
                Vector2i p{e.button.x, e.button.y};
                if (e.type == SDL_MOUSEBUTTONDOWN) return Event(Event::MouseButtonPressed{b, p});
                return Event(Event::MouseButtonReleased{b, p});
            }
            case SDL_MOUSEMOTION: return Event(Event::MouseMoved{{e.motion.x, e.motion.y}});
            default: break;
        }
    }
    return std::nullopt;
}

void RenderWindow::display() {
    gR.flush();
    if (sdlWindow_) SDL_GL_SwapWindow(static_cast<SDL_Window*>(sdlWindow_));
    ++gR.frame;
    if (gR.frame % 30 == 0) evictText();
}

Vector2f RenderWindow::mapPixelToCoords(Vector2i px, const View& v) const {
    const FloatRect& r = v.getViewport();
    float fx = (px.x - r.position.x * size_.x) / (r.size.x * size_.x);
    float fy = (px.y - r.position.y * size_.y) / (r.size.y * size_.y);
    Vector2f c = v.getCenter(), s = v.getSize();
    return {c.x - s.x / 2.f + fx * s.x, c.y - s.y / 2.f + fy * s.y};
}

bool Keyboard::isKeyPressed(Key k) {
    if (!gSdl) return false;
    SDL_Scancode sc = toScancode(k);
    if (sc == SDL_SCANCODE_UNKNOWN) return false;
    const Uint8* state = SDL_GetKeyboardState(nullptr);
    return state && state[sc];
}

// --------------------------------------------------------------------------- //
// Audio
// --------------------------------------------------------------------------- //
SoundBuffer::~SoundBuffer() {
    if (chunk_) Mix_FreeChunk(static_cast<Mix_Chunk*>(chunk_));
}

bool SoundBuffer::loadFromFile(const std::string& path) {
    ensureAudio();
    chunk_ = Mix_LoadWAV(path.c_str());
    return chunk_ != nullptr;
}

static int mixVolume(float v) { return static_cast<int>(std::clamp(v, 0.f, 100.f) * MIX_MAX_VOLUME / 100.f); }

void Sound::play() {
    if (!buf_ || !buf_->chunk()) return;
    channel_ = Mix_PlayChannel(-1, static_cast<Mix_Chunk*>(buf_->chunk()), 0);
    if (channel_ >= 0) Mix_Volume(channel_, mixVolume(volume_));
}

void Sound::stop() {
    if (getStatus() == Status::Playing) Mix_HaltChannel(channel_);
}

Sound::Status Sound::getStatus() const {
    if (channel_ < 0 || !buf_) return Status::Stopped;
    return Mix_Playing(channel_) && Mix_GetChunk(channel_) == buf_->chunk() ? Status::Playing : Status::Stopped;
}

Music::~Music() {
    stop();
    if (music_) Mix_FreeMusic(static_cast<Mix_Music*>(music_));
}

bool Music::openFromFile(const std::string& path) {
    ensureAudio();
    stop();
    if (music_) Mix_FreeMusic(static_cast<Mix_Music*>(music_));
    music_ = Mix_LoadMUS(path.c_str());
    return music_ != nullptr;
}

void Music::setVolume(float v) {
    volume_ = v;
    if (gCurrentMusic == this) Mix_VolumeMusic(mixVolume(volume_));
}

void Music::play() {
    if (!music_) return;
    Mix_VolumeMusic(mixVolume(volume_));
    Mix_PlayMusic(static_cast<Mix_Music*>(music_), loop_ ? -1 : 1);
    gCurrentMusic = this;
    gCurrentMusicHandle = static_cast<Mix_Music*>(music_);
}

void Music::stop() {
    if (gCurrentMusic == this) {
        Mix_HaltMusic();
        gCurrentMusic = nullptr;
        gCurrentMusicHandle = nullptr;
    }
}

Music::Status Music::getStatus() const {
    return gCurrentMusic == this && Mix_PlayingMusic() ? Status::Playing : Status::Stopped;
}

}  // namespace sf
