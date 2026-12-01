// WebShim.hpp - a small SFML 3 API stand-in used only for the browser build.
//
// SFML cannot target WebAssembly, so the web build compiles the unchanged game
// sources against this header instead. It implements exactly the subset of
// SFML 3 that Tower Dash uses; the backend (SDL2 + WebGL2 + SDL_ttf +
// SDL_mixer) lives in shim.cpp. This header itself has no SDL dependency.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace sf {

// --------------------------------------------------------------------------- //
// Vectors, rects, colours, angles
// --------------------------------------------------------------------------- //
template <typename T>
struct Vector2 {
    T x{}, y{};
    constexpr Vector2() = default;
    constexpr Vector2(T X, T Y) : x(X), y(Y) {}
    template <typename U>
    constexpr explicit Vector2(Vector2<U> v) : x(static_cast<T>(v.x)), y(static_cast<T>(v.y)) {}
};
template <typename T> constexpr Vector2<T> operator-(Vector2<T> a) { return {-a.x, -a.y}; }
template <typename T> constexpr Vector2<T> operator+(Vector2<T> a, Vector2<T> b) { return {a.x + b.x, a.y + b.y}; }
template <typename T> constexpr Vector2<T> operator-(Vector2<T> a, Vector2<T> b) { return {a.x - b.x, a.y - b.y}; }
template <typename T> constexpr Vector2<T> operator*(Vector2<T> a, T s) { return {a.x * s, a.y * s}; }
template <typename T> constexpr Vector2<T> operator*(T s, Vector2<T> a) { return {a.x * s, a.y * s}; }
template <typename T> constexpr Vector2<T> operator/(Vector2<T> a, T s) { return {a.x / s, a.y / s}; }
template <typename T> constexpr Vector2<T>& operator+=(Vector2<T>& a, Vector2<T> b) { a.x += b.x; a.y += b.y; return a; }
template <typename T> constexpr Vector2<T>& operator-=(Vector2<T>& a, Vector2<T> b) { a.x -= b.x; a.y -= b.y; return a; }
template <typename T> constexpr Vector2<T>& operator*=(Vector2<T>& a, T s) { a.x *= s; a.y *= s; return a; }
template <typename T> constexpr Vector2<T>& operator/=(Vector2<T>& a, T s) { a.x /= s; a.y /= s; return a; }
template <typename T> constexpr bool operator==(Vector2<T> a, Vector2<T> b) { return a.x == b.x && a.y == b.y; }
template <typename T> constexpr bool operator!=(Vector2<T> a, Vector2<T> b) { return !(a == b); }
using Vector2f = Vector2<float>;
using Vector2i = Vector2<int>;
using Vector2u = Vector2<unsigned>;

template <typename T>
struct Rect {
    Vector2<T> position{}, size{};
    constexpr Rect() = default;
    constexpr Rect(Vector2<T> p, Vector2<T> s) : position(p), size(s) {}
    constexpr bool contains(Vector2<T> p) const {
        T x0 = std::min(position.x, static_cast<T>(position.x + size.x));
        T x1 = std::max(position.x, static_cast<T>(position.x + size.x));
        T y0 = std::min(position.y, static_cast<T>(position.y + size.y));
        T y1 = std::max(position.y, static_cast<T>(position.y + size.y));
        return p.x >= x0 && p.x < x1 && p.y >= y0 && p.y < y1;
    }
    constexpr std::optional<Rect> findIntersection(const Rect& o) const {
        T l = std::max(std::min(position.x, static_cast<T>(position.x + size.x)),
                       std::min(o.position.x, static_cast<T>(o.position.x + o.size.x)));
        T t = std::max(std::min(position.y, static_cast<T>(position.y + size.y)),
                       std::min(o.position.y, static_cast<T>(o.position.y + o.size.y)));
        T r = std::min(std::max(position.x, static_cast<T>(position.x + size.x)),
                       std::max(o.position.x, static_cast<T>(o.position.x + o.size.x)));
        T b = std::min(std::max(position.y, static_cast<T>(position.y + size.y)),
                       std::max(o.position.y, static_cast<T>(o.position.y + o.size.y)));
        if (l < r && t < b) return Rect({l, t}, {static_cast<T>(r - l), static_cast<T>(b - t)});
        return std::nullopt;
    }
};
using FloatRect = Rect<float>;
using IntRect = Rect<int>;

struct Color {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
    constexpr Color() = default;
    constexpr Color(std::uint8_t R, std::uint8_t G, std::uint8_t B, std::uint8_t A = 255) : r(R), g(G), b(B), a(A) {}
    static const Color Black, White, Red, Green, Blue, Transparent;
};
inline constexpr Color Color::Black{0, 0, 0};
inline constexpr Color Color::White{255, 255, 255};
inline constexpr Color Color::Red{255, 0, 0};
inline constexpr Color Color::Green{0, 255, 0};
inline constexpr Color Color::Blue{0, 0, 255};
inline constexpr Color Color::Transparent{0, 0, 0, 0};
constexpr bool operator==(Color a, Color b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }
constexpr bool operator!=(Color a, Color b) { return !(a == b); }

struct Angle {
    float deg = 0.f;
    float asDegrees() const { return deg; }
    float asRadians() const { return deg * 3.14159265f / 180.f; }
};
inline Angle degrees(float d) { return Angle{d}; }
inline Angle radians(float r) { return Angle{r * 180.f / 3.14159265f}; }

// --------------------------------------------------------------------------- //
// Time
// --------------------------------------------------------------------------- //
struct Time {
    float s = 0.f;
    float asSeconds() const { return s; }
};
class Clock {
public:
    Clock();
    Time restart();
    Time getElapsedTime() const;

private:
    double start_;
};

// --------------------------------------------------------------------------- //
// Transforms
// --------------------------------------------------------------------------- //
struct Transform {
    // | a c tx |
    // | b d ty |
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    Vector2f transformPoint(Vector2f p) const { return {a * p.x + c * p.y + tx, b * p.x + d * p.y + ty}; }
    Transform operator*(const Transform& o) const {
        Transform r;
        r.a = a * o.a + c * o.b;
        r.b = b * o.a + d * o.b;
        r.c = a * o.c + c * o.d;
        r.d = b * o.c + d * o.d;
        r.tx = a * o.tx + c * o.ty + tx;
        r.ty = b * o.tx + d * o.ty + ty;
        return r;
    }
};

class Transformable {
public:
    void setPosition(Vector2f p) { pos_ = p; }
    void setOrigin(Vector2f o) { origin_ = o; }
    void setScale(Vector2f s) { scale_ = s; }
    void setRotation(Angle a) { rot_ = a; }
    void move(Vector2f d) { pos_ += d; }
    Vector2f getPosition() const { return pos_; }
    Vector2f getOrigin() const { return origin_; }
    Vector2f getScale() const { return scale_; }
    Angle getRotation() const { return rot_; }
    Transform getTransform() const {
        float r = rot_.asRadians(), cs = std::cos(r), sn = std::sin(r);
        Transform t;
        t.a = scale_.x * cs;
        t.b = scale_.x * sn;
        t.c = -scale_.y * sn;
        t.d = scale_.y * cs;
        t.tx = -origin_.x * t.a - origin_.y * t.c + pos_.x;
        t.ty = -origin_.x * t.b - origin_.y * t.d + pos_.y;
        return t;
    }

protected:
    static FloatRect boundsOf(const Transform& t, FloatRect local) {
        Vector2f p[4] = {t.transformPoint(local.position),
                         t.transformPoint({local.position.x + local.size.x, local.position.y}),
                         t.transformPoint(local.position + local.size),
                         t.transformPoint({local.position.x, local.position.y + local.size.y})};
        float l = p[0].x, r = p[0].x, top = p[0].y, bot = p[0].y;
        for (auto& q : p) {
            l = std::min(l, q.x);
            r = std::max(r, q.x);
            top = std::min(top, q.y);
            bot = std::max(bot, q.y);
        }
        return {{l, top}, {r - l, bot - top}};
    }

private:
    Vector2f pos_{0, 0}, origin_{0, 0}, scale_{1, 1};
    Angle rot_{};
};

// --------------------------------------------------------------------------- //
// Resources
// --------------------------------------------------------------------------- //
class Image {
public:
    bool saveToFile(const std::string&) const { return false; }
};

class RenderWindow;

class Texture {
public:
    Texture() = default;
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    bool loadFromFile(const std::string& path);
    void setSmooth(bool s) { smooth_ = s; }
    void setRepeated(bool r) { repeated_ = r; }
    Vector2u getSize() const { return size_; }
    // screenshot support is native-only
    bool resize(Vector2u) { return false; }
    void update(const RenderWindow&) {}
    Image copyToImage() const { return {}; }

    unsigned glHandle() const;  // uploads lazily once a GL context exists

private:
    std::vector<std::uint8_t> pixels_;  // RGBA8
    Vector2u size_{0, 0};
    bool smooth_ = false, repeated_ = false;
    mutable unsigned gl_ = 0;
};

class Font {
public:
    bool openFromFile(const std::string& path);
    void setSmooth(bool) {}
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

// --------------------------------------------------------------------------- //
// Drawing
// --------------------------------------------------------------------------- //
enum class PrimitiveType { Triangles };

struct Vertex {
    Vector2f position{};
    Color color = Color::White;
    Vector2f texCoords{};
};

struct RenderStates {
    const Texture* texture = nullptr;
    Transform transform{};
    static const RenderStates Default;
};
inline const RenderStates RenderStates::Default{};

class RenderTarget;

class Drawable {
public:
    virtual ~Drawable() = default;

protected:
    friend class RenderTarget;
    virtual void draw(RenderTarget& target, RenderStates states) const = 0;
};

class VertexArray : public Drawable {
public:
    VertexArray() = default;
    explicit VertexArray(PrimitiveType t, std::size_t n = 0) : type_(t), v_(n) {}
    void setPrimitiveType(PrimitiveType t) { type_ = t; }
    void append(const Vertex& v) { v_.push_back(v); }
    void clear() { v_.clear(); }
    void resize(std::size_t n) { v_.resize(n); }
    std::size_t getVertexCount() const { return v_.size(); }
    Vertex& operator[](std::size_t i) { return v_[i]; }
    const Vertex& operator[](std::size_t i) const { return v_[i]; }

protected:
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    PrimitiveType type_ = PrimitiveType::Triangles;
    std::vector<Vertex> v_;
};

class Sprite : public Drawable, public Transformable {
public:
    explicit Sprite(const Texture& t) : tex_(&t), rect_({0, 0}, Vector2i(t.getSize())) {}
    void setTexture(const Texture& t, bool resetRect = false) {
        tex_ = &t;
        if (resetRect) rect_ = IntRect({0, 0}, Vector2i(t.getSize()));
    }
    void setTextureRect(const IntRect& r) { rect_ = r; }
    void setColor(Color c) { color_ = c; }
    const Texture& getTexture() const { return *tex_; }
    const IntRect& getTextureRect() const { return rect_; }
    Color getColor() const { return color_; }
    FloatRect getLocalBounds() const {
        return {{0.f, 0.f}, {std::abs(static_cast<float>(rect_.size.x)), std::abs(static_cast<float>(rect_.size.y))}};
    }
    FloatRect getGlobalBounds() const { return boundsOf(getTransform(), getLocalBounds()); }

protected:
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    const Texture* tex_;
    IntRect rect_;
    Color color_ = Color::White;
};

class Shape : public Drawable, public Transformable {
public:
    void setFillColor(Color c) { fill_ = c; }
    void setOutlineColor(Color c) { outline_ = c; }
    void setOutlineThickness(float t) { thickness_ = t; }
    Color getFillColor() const { return fill_; }
    Color getOutlineColor() const { return outline_; }
    float getOutlineThickness() const { return thickness_; }

protected:
    Color fill_ = Color::White, outline_ = Color::White;
    float thickness_ = 0.f;
};

class RectangleShape : public Shape {
public:
    explicit RectangleShape(Vector2f size = {0.f, 0.f}) : size_(size) {}
    void setSize(Vector2f s) { size_ = s; }
    Vector2f getSize() const { return size_; }
    FloatRect getLocalBounds() const {
        return {{-thickness_, -thickness_}, {size_.x + 2 * thickness_, size_.y + 2 * thickness_}};
    }
    FloatRect getGlobalBounds() const { return boundsOf(getTransform(), getLocalBounds()); }

protected:
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    Vector2f size_;
};

class CircleShape : public Shape {
public:
    explicit CircleShape(float radius = 0.f, std::size_t points = 30) : radius_(radius), points_(points) {}
    void setRadius(float r) { radius_ = r; }
    float getRadius() const { return radius_; }

protected:
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    float radius_;
    std::size_t points_;
};

class Text : public Drawable, public Transformable {
public:
    Text(const Font& font, std::string str = "", unsigned size = 30) : font_(&font), str_(std::move(str)), size_(size) {}
    void setString(const std::string& s) { str_ = s; }
    void setCharacterSize(unsigned s) { size_ = s; }
    void setFillColor(Color c) { fill_ = c; }
    void setOutlineColor(Color c) { outline_ = c; }
    void setOutlineThickness(float t) { thickness_ = t; }
    FloatRect getLocalBounds() const;
    FloatRect getGlobalBounds() const { return boundsOf(getTransform(), getLocalBounds()); }

protected:
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    const Font* font_;
    std::string str_;
    unsigned size_;
    Color fill_ = Color::White, outline_ = Color::Black;
    float thickness_ = 0.f;
};

class View {
public:
    View() = default;
    View(Vector2f center, Vector2f size) : center_(center), size_(size) {}
    void setCenter(Vector2f c) { center_ = c; }
    void setSize(Vector2f s) { size_ = s; }
    void setViewport(const FloatRect& v) { viewport_ = v; }
    Vector2f getCenter() const { return center_; }
    Vector2f getSize() const { return size_; }
    const FloatRect& getViewport() const { return viewport_; }

private:
    Vector2f center_{500.f, 500.f}, size_{1000.f, 1000.f};
    FloatRect viewport_{{0.f, 0.f}, {1.f, 1.f}};
};

class RenderTarget {
public:
    virtual ~RenderTarget() = default;
    void clear(Color c = Color::Black);
    void setView(const View& v) { view_ = v; }
    const View& getView() const { return view_; }
    void draw(const Drawable& d, const RenderStates& states = RenderStates::Default) { d.draw(*this, states); }
    virtual Vector2u getSize() const = 0;

    // backend entry point used by every Drawable: triangles in local space,
    // texCoords in texture pixels (ignored when tex is null)
    void drawTriangles(const Vertex* v, std::size_t n, const Texture* tex, const Transform& t);

protected:
    View view_;
};

// --------------------------------------------------------------------------- //
// Window + events + input
// --------------------------------------------------------------------------- //
struct VideoMode {
    Vector2u size{0, 0};
    unsigned bitsPerPixel = 32;
    VideoMode() = default;
    explicit VideoMode(Vector2u s, unsigned bpp = 32) : size(s), bitsPerPixel(bpp) {}
    static VideoMode getDesktopMode() { return VideoMode({1280, 720}); }
};
namespace Style {
constexpr std::uint32_t None = 0, Titlebar = 1, Resize = 2, Close = 4, Default = 7;
}
enum class State { Windowed, Fullscreen };

namespace Keyboard {
enum class Key {
    Unknown = -1,
    A = 0, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Escape, LControl, LShift, LAlt, RControl, RShift, RAlt, Space, Enter, Backspace, Tab,
    Left, Right, Up, Down,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    KeyCount
};
bool isKeyPressed(Key k);
}  // namespace Keyboard

namespace Mouse {
enum class Button { Left, Right, Middle, Extra1, Extra2 };
}

class Event {
public:
    struct Closed {};
    struct Resized { Vector2u size; };
    struct FocusLost {};
    struct FocusGained {};
    struct KeyPressed {
        Keyboard::Key code = Keyboard::Key::Unknown;
        bool alt = false, control = false, shift = false, system = false;
    };
    struct KeyReleased {
        Keyboard::Key code = Keyboard::Key::Unknown;
        bool alt = false, control = false, shift = false, system = false;
    };
    struct MouseButtonPressed { Mouse::Button button; Vector2i position; };
    struct MouseButtonReleased { Mouse::Button button; Vector2i position; };
    struct MouseMoved { Vector2i position; };

    template <typename T>
    Event(const T& e) : data_(e) {}
    template <typename T>
    bool is() const { return std::holds_alternative<T>(data_); }
    template <typename T>
    const T* getIf() const { return std::get_if<T>(&data_); }

private:
    std::variant<Closed, Resized, FocusLost, FocusGained, KeyPressed, KeyReleased, MouseButtonPressed,
                 MouseButtonReleased, MouseMoved>
        data_;
};

class RenderWindow : public RenderTarget {
public:
    RenderWindow() = default;
    ~RenderWindow() override;
    void create(VideoMode mode, const std::string& title, std::uint32_t style = Style::Default);
    void create(VideoMode mode, const std::string& title, State state);
    bool isOpen() const { return open_; }
    void close() { open_ = false; }
    std::optional<Event> pollEvent();
    Vector2u getSize() const override { return size_; }
    void setVerticalSyncEnabled(bool) {}
    void setFramerateLimit(unsigned) {}
    void setKeyRepeatEnabled(bool e) { keyRepeat_ = e; }
    bool hasFocus() const { return focus_; }
    void display();
    Vector2f mapPixelToCoords(Vector2i px, const View& v) const;

private:
    bool open_ = false, focus_ = true, keyRepeat_ = true;
    Vector2u size_{0, 0};
    void* sdlWindow_ = nullptr;
    void* glContext_ = nullptr;
};

// --------------------------------------------------------------------------- //
// Audio
// --------------------------------------------------------------------------- //
enum class SoundStatus { Stopped, Paused, Playing };

class SoundBuffer {
public:
    SoundBuffer() = default;
    ~SoundBuffer();
    SoundBuffer(const SoundBuffer&) = delete;
    SoundBuffer& operator=(const SoundBuffer&) = delete;
    bool loadFromFile(const std::string& path);
    void* chunk() const { return chunk_; }

private:
    void* chunk_ = nullptr;
};

class Sound {
public:
    using Status = SoundStatus;
    explicit Sound(const SoundBuffer& b) : buf_(&b) {}
    void setBuffer(const SoundBuffer& b) { buf_ = &b; }
    void setVolume(float v) { volume_ = v; }
    void setPitch(float) {}  // SDL_mixer has no per-channel pitch
    void play();
    void stop();
    Status getStatus() const;

private:
    const SoundBuffer* buf_;
    float volume_ = 100.f;
    int channel_ = -1;
};

class Music {
public:
    using Status = SoundStatus;
    Music() = default;
    ~Music();
    Music(const Music&) = delete;
    Music& operator=(const Music&) = delete;
    bool openFromFile(const std::string& path);
    void setLooping(bool l) { loop_ = l; }
    void setVolume(float v);
    void play();
    void stop();
    Status getStatus() const;

private:
    void* music_ = nullptr;
    bool loop_ = false;
    float volume_ = 100.f;
};

}  // namespace sf
